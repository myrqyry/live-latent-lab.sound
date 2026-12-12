#pragma once
// Fixed-delay, stereo, single-producer/single-consumer bridge for the opt-in
// HTDemucs sidecar. OBS audio callbacks never allocate, wait or use sockets.
#include "../runtime/planar-spsc.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#include <stdexcept>
#include <limits>

namespace stts {
class StereoSpscQueue {
    starter::runtime::PlanarSpsc<float> queue_;
public:
    explicit StereoSpscQueue(size_t max_frames):queue_(max_frames,2){}
    size_t available()const{return queue_.available();}
    bool push(const float* l,const float* r,size_t frames){
        const float* planes[]={l,r};
        return queue_.push(planes,frames);
    }
    size_t discard_available(){return queue_.discard_available();}
    bool pop(float* l,float* r,size_t frames){
        float* planes[]={l,r};
        return queue_.pop(planes,frames);
    }
};

using StemGains = std::array<float,4>;
// Stable public output IDs: legacy drums/bass/other/vocals = 0/1/2/3;
// residual instrumental = 4. Never reinterpret a saved child as another stem.
inline int stem_output_index(bool melband,int id){
    if(melband)return id==3?0:id==4?1:-1;
    return id>=0&&id<4?id:-1;
}
inline StemGains resolve_melband_gains(int mode,int selected,StemGains gains,unsigned muted,unsigned solo){
    if(mode==3)return {};
    if(mode==1)return {0,1,0,0};
    if(mode==2){
        for(size_t i=0;i<2;++i)
            if((muted&(1u<<i))||((solo&3u)&&!(solo&(1u<<i))))gains[i]=0;
        gains[2]=gains[3]=0;return gains;
    }
    return selected==4?StemGains{0,1,0,0}:StemGains{1,0,0,0};
}

// Mode 0 is the original single-stem selection; 1 is instrumental;
// 2 is a custom linear mix. Explicit mute always overrides solo.
inline StemGains resolve_stem_gains(int mode,int selected,StemGains gains,unsigned muted,unsigned solo){
    if(mode==2){
        for(size_t i=0;i<4;++i)
            if((muted&(1u<<i))||((solo&15u)&&!(solo&(1u<<i))))gains[i]=0.f;
        return gains;
    }
    if(mode==1)return {1,1,1,0};
    if(mode==3)return {}; // independent OBS outputs; mute parent
    StemGains result{};
    result[selected>=0&&selected<4?selected:3]=1.f;
    return result;
}
// A single atomic word publishes the complete mix (Q12, 0..2 gain).
// No torn mute/solo/gain snapshot and no mutex on the audio thread.
inline uint64_t pack_stem_gains(const StemGains& gains){
    uint64_t bits=0;
    for(size_t i=0;i<gains.size();++i){
        float gain=std::isfinite(gains[i])?std::clamp(gains[i],0.f,2.f):0.f;
        bits|=uint64_t(std::lround(gain*4096.f))<<(16*i);
    }
    return bits;
}
inline StemGains unpack_stem_gains(uint64_t bits){
    StemGains gains{};
    for(size_t i=0;i<gains.size();++i)gains[i]=float((bits>>(16*i))&0xffff)/4096.f;
    return gains;
}

// Four stereo stems occupy one batch ring with a common publication and
// consumption cursor. A failed batch cannot skew stems relative to each other.
// The input layout is [stem][channel][frame], matching LLSTEM01.
class StemBatchQueue {
    static size_t checked_count(size_t stems){
        if(stems!=2&&stems!=4)throw std::invalid_argument("unsupported stem count");
        return stems;
    }
    const size_t stem_count_;
    starter::runtime::PlanarSpsc<float> queue_;
public:
    explicit StemBatchQueue(size_t capacity,size_t stems=4)
        :stem_count_(checked_count(stems)),queue_(capacity,2*stem_count_){}
    bool push_batch(const float* batch,size_t count,size_t frames){
        if(!batch||!frames||frames>queue_.capacity()||count!=2*stem_count_*frames)return false;
        const float* planes[8]{};
        for(size_t ch=0;ch<2*stem_count_;++ch)planes[ch]=batch+ch*frames;
        return queue_.push(planes,frames);
    }
    size_t discard_available(){return queue_.discard_available();}
    bool pop_mix(float* l,float* r,size_t frames,const StemGains& gains,float* const* raw=nullptr){
        if(!l||!r||!frames||frames>queue_.capacity())return false;
        if(raw)for(size_t ch=0;ch<2*stem_count_;++ch)if(!raw[ch])return false;
        return queue_.consume(frames,[&](const float* base,size_t stride,size_t offset,size_t first)noexcept{
            std::fill_n(l,frames,0.f);std::fill_n(r,frames,0.f);
            if(raw)for(size_t ch=0;ch<2*stem_count_;++ch){
                const auto* src=base+ch*stride;
                std::memcpy(raw[ch],src+offset,first*sizeof(float));
                if(first<frames)std::memcpy(raw[ch]+first,src,(frames-first)*sizeof(float));
            }
            // Keep the original stem-major contiguous mixing and mute policy.
            for(size_t stem=0;stem<stem_count_;++stem){
                const float gain=gains[stem];
                if(gain==0.f)continue;
                const auto* sl=base+stem*2*stride;
                const auto* sr=sl+stride;
                for(size_t i=0;i<first;++i){l[i]+=sl[offset+i]*gain;r[i]+=sr[offset+i]*gain;}
                for(size_t i=first;i<frames;++i){l[i]+=sl[i-first]*gain;r[i]+=sr[i-first]*gain;}
            }
        });
    }
};

template<class OutputQueue>
class BasicLiveStemPipeline {
public:
    explicit BasicLiveStemPipeline(uint32_t sample_rate)
        : rate_(sample_rate),window_(size_t(sample_rate)*8),delay_(size_t(sample_rate)*12),
          inputs_(size_t(sample_rate)*32),outputs_(size_t(sample_rate)*24),
          state_(sample_rate==44100||sample_rate==48000?3:0),
          input_needed_(size_t(sample_rate)*8) {}
    // Immutable geometry for new named layouts; existing constructor and
    // v1 defaults remain byte/timeline compatible.
    BasicLiveStemPipeline(uint32_t rate,size_t window,size_t delay,size_t stems)
        : rate_(rate),window_(window),delay_(delay),inputs_(size_t(rate)*8),
          outputs_(size_t(rate)*6,stems),
          state_((rate==44100||rate==48000)&&window&&window<=size_t(rate)*8&&delay&&delay<=size_t(rate)*6?3:0),
          input_needed_(window) {}
    uint64_t epoch()const{return state_.load(std::memory_order_acquire);}
    bool current(uint64_t e)const{return (e&1)&&epoch()==e;}
    bool ok()const{return epoch()&1;}
    void fault(uint64_t e){
        if(e&1)state_.compare_exchange_strong(e,e+1,std::memory_order_acq_rel,
            std::memory_order_acquire);
    }
    void invalidate(){fault(epoch());}
    // Worker only, serialized with control revisions by the caller.
    bool restart(){
        auto e=epoch();
        return e&&!(e&1)&&state_.compare_exchange_strong(e,e+1,
            std::memory_order_acq_rel,std::memory_order_acquire);
    }
    size_t window_frames()const{return window_;}
    size_t delay_frames()const{return delay_;}
    bool input_ready()const{
        auto e=epoch();
        return (e&1)&&audio_ack_.load(std::memory_order_acquire)==e&&
            (worker_ack_.load(std::memory_order_acquire)!=e||
             inputs_.available()>=input_needed_.load(std::memory_order_relaxed));
    }
    // Worker must stop publishing old output before acknowledging new
    // capture. Each consumer alone advances its own queue read cursor.
    bool worker_prepare(){
        auto e=epoch();
        if(!(e&1)||audio_ack_.load(std::memory_order_acquire)!=e)return false;
        if(worker_epoch_!=e){
            inputs_.discard_available();
            worker_epoch_=e;worker_ack_.store(e,std::memory_order_release);
        }
        return current(e);
    }
    bool push_input(const float* l,const float* r,size_t frames){
        auto e=epoch();
        if(!current(e)||worker_ack_.load(std::memory_order_acquire)!=e)return false;
        if(!inputs_.push(l,r,frames)){fault(e);return false;}
        return current(e);
    }
    bool read_input_frames(float* l,float* r,size_t frames){
        if(!frames||frames>window_frames())return false;
        input_needed_.store(frames,std::memory_order_relaxed);
        auto e=worker_epoch_;
        return current(e)&&inputs_.pop(l,r,frames)&&current(e);
    }
    bool read_input_window(float* l,float* r){
        return read_input_frames(l,r,window_frames());
    }
    bool push_output_window(const float* l,const float* r){
        auto e=worker_epoch_;
        if(!current(e))return false;
        if(!outputs_.push(l,r,window_frames())){fault(e);return false;}
        return current(e);
    }
    bool push_output_frames(const float* data,size_t count,size_t frames){
        auto e=worker_epoch_;
        if(!current(e))return false;
        if(!frames||frames>window_frames()||!outputs_.push_batch(data,count,frames)){
            fault(e);return false;
        }
        return current(e);
    }
    bool push_output_batch(const float* data,size_t count){
        return push_output_frames(data,count,window_frames());
    }
    void process(float* left,float* right,size_t frames){
        process_with(left,right,frames,[&](float* l,float* r,size_t n){return outputs_.pop(l,r,n);});
    }
    void process_mix(float* left,float* right,size_t frames,const StemGains& gains){
        process_with(left,right,frames,[&](float* l,float* r,size_t n){return outputs_.pop_mix(l,r,n,gains);});
    }
    void process_mix_and_stems(float* left,float* right,size_t frames,const StemGains& gains,
                               const std::array<float*,8>& stems){
        auto clear=[&]{for(auto* ch:stems)std::fill_n(ch,frames,0.f);};
        clear();
        if(!process_with(left,right,frames,[&](float* l,float* r,size_t n){
            auto planes=stems;
            for(auto& ch:planes)ch+=l-left;
            return outputs_.pop_mix(l,r,n,gains,planes.data());
        }))clear();
    }
private:
    // A recovered stream starts a new 12-second prefill on the first
    // captured packet. Never emit original dry audio, even during faults.
    template<class Render>
    bool process_with(float* left,float* right,size_t frames,Render render){
        if(!left||!right||!frames)return false;
        auto e=epoch();
        auto silence=[&]{std::fill_n(left,frames,0.f);std::fill_n(right,frames,0.f);};
        if(!(e&1)){silence();return false;}
        if(audio_ack_.load(std::memory_order_relaxed)!=e)
            audio_ack_.store(e,std::memory_order_release);
        if(worker_ack_.load(std::memory_order_acquire)!=e){silence();return false;}
        if(render_epoch_!=e){
            outputs_.discard_available();render_epoch_=e;played_=0;
        }
        if(!current(e)){silence();return false;}
        if(!inputs_.push(left,right,frames)){fault(e);silence();return false;}
        auto delay=delay_frames();
        size_t prefix=std::min<uint64_t>(frames,played_<delay?delay-played_:0);
        std::fill_n(left,prefix,0.f);std::fill_n(right,prefix,0.f);
        size_t n=frames-prefix;
        if(n&&!render(left+prefix,right+prefix,n)){
            fault(e);silence();return false;
        }
        if(!current(e)){silence();return false;}
        played_+=frames;
        return true;
    }
private:
    const uint32_t rate_;
    const size_t window_,delay_;
    StereoSpscQueue inputs_;
    OutputQueue outputs_;
    std::atomic<uint64_t> state_,audio_ack_{3},worker_ack_{3};
    std::atomic<size_t> input_needed_; // next worker capture size
    uint64_t worker_epoch_=3,render_epoch_=3,played_=0;
};
using LiveStemPipeline = BasicLiveStemPipeline<StereoSpscQueue>;
using LiveStemMixPipeline = BasicLiveStemPipeline<StemBatchQueue>;
} // namespace stts
