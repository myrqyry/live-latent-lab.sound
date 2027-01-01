#pragma once
// Worker-only bounded rational-clock window conversion. Phase is derived
// from absolute sample coordinates, not rounded independently per hop.
#include "dac44_latent.hpp"
#include <array>
namespace sound_dac44 {
inline constexpr int64_t live_hop=8*hop,live_context=12*hop,live_overlap=4*hop;
inline constexpr size_t live_window=live_hop+2*live_context+live_overlap;
inline constexpr int radius=16;
inline constexpr size_t max_output=(live_hop*160+146)/147,max_input=(live_window*160+146)/147+2*radius+4;
inline constexpr int delay_ms=480;
inline constexpr size_t delay_samples=delay_ms*48;
inline int64_t floor_div(int64_t n,int64_t d){const auto q=n/d;return n%d<0?q-1:q;}
inline int64_t host_at(int64_t model){return floor_div(model*160,147);}
inline int64_t capture_end(int64_t start){return host_at(start+live_hop+live_overlap+live_context)+radius+1;}
inline size_t initial_read(){return size_t(capture_end(0));}

template<int Num,int Den>
class RationalSinc {
    std::array<std::array<float,2*radius>,Den> weights_{};
public:
    RationalSinc(){
        constexpr double pi=3.14159265358979323846;
        constexpr double cutoff=Num>Den?.92*double(Den)/Num:.96;
        for(int phase=0;phase<Den;++phase){
            double sum=0;
            for(int j=0;j<2*radius;++j){
                double x=double(j-radius+1)-double(phase)/Den;
                double sinc=std::abs(x)<1e-12?cutoff:std::sin(pi*cutoff*x)/(pi*x);
                double w=(std::abs(x)<radius)?sinc*(.5+.5*std::cos(pi*x/radius)):0.;
                weights_[phase][j]=float(w);sum+=w;
            }
            for(auto& w:weights_[phase])w=float(w/sum);
        }
    }
    template<class Read>float sample(int64_t output_index,Read&& read)const{
        const int64_t numerator=output_index*Num;
        const auto center=floor_div(numerator,Den);
        const auto phase=size_t(numerator-center*Den);
        double v=0;
        for(int j=0;j<2*radius;++j)v+=double(weights_[phase][j])*read(center+j-radius+1);
        return float(v);
    }
    static void span_bounds(int64_t first_out,int64_t last_out,int64_t& min_in,int64_t& max_in){
        min_in=floor_div(first_out*Num,Den)-radius+1;
        max_in=floor_div(last_out*Num,Den)+radius;
    }
    float sample_unchecked(int64_t output_index,const float* base_ptr,int64_t base_index)const{
        const int64_t numerator=output_index*Num;
        const auto center=floor_div(numerator,Den);
        const auto phase=size_t(numerator-center*Den);
        const float* src=base_ptr+(center-radius+1-base_index);
        const float* w=weights_[phase].data();
        double v=0;
        for(int j=0;j<2*radius;++j)v+=double(w[j])*src[j];
        return float(v);
    }
    float sample_ring_unchecked(int64_t output_index,const float* ring,size_t mask,size_t head,int64_t base_index)const{
        const int64_t numerator=output_index*Num;
        const auto center=floor_div(numerator,Den);
        const auto phase=size_t(numerator-center*Den);
        const size_t start=(head+size_t(center-radius+1-base_index))&mask;
        const float* w=weights_[phase].data();
        double v=0;
        if(start+2*radius<=mask+1){
            const float* src=ring+start;
            for(int j=0;j<2*radius;++j)v+=double(w[j])*src[j];
        }else{
            for(int j=0;j<2*radius;++j)v+=double(w[j])*ring[(start+size_t(j))&mask];
        }
        return float(v);
    }
};

class LiveWindow{
    static constexpr size_t ring_cap_=32768,ring_mask_=ring_cap_-1;
    static_assert((ring_cap_&(ring_cap_-1))==0&&ring_cap_>=max_input,"Ring capacity must be power-of-two >= max_input");
    int64_t start_=0,base_=host_at(-live_context)-radius-1,end_=0;
    size_t head_=0,size_=0;
    bool pending_=false,have_tail_=false,have_window_=false;
    Vec capture_,tail_;
    std::array<float,live_window> window_{};
    RationalSinc<160,147> down_;
    RationalSinc<147,160> up_;
public:
    LiveWindow(){capture_.assign(ring_cap_,0.f);size_=size_t(-base_);tail_.reserve(max_output);}
    size_t needed()const{return size_t(capture_end(start_)-end_);}
    size_t next_needed()const{return size_t(capture_end(start_+live_hop)-capture_end(start_));}
    int64_t model_start()const{return start_;}
    const std::array<float,live_window>& push(const float*l,const float*r,size_t n){
        require(!pending_&&l&&r&&n==needed()&&size_+n<=max_input,"Invalid live capture");
        size_t wpos=(head_+size_)&ring_mask_;
        for(size_t i=0;i<n;++i){
            float v=.5f*l[i]+.5f*r[i];
            capture_[wpos]=std::isfinite(v)?std::clamp(v,-1.f,1.f):0.f;
            wpos=(wpos+1)&ring_mask_;
        }
        size_+=n;
        end_+=int64_t(n);
        size_t begin_i=0;
        if(have_window_){
            std::move(window_.begin()+live_hop,window_.end(),window_.begin());
            begin_i=live_window-size_t(live_hop);
        }
        const int64_t first_out=start_-live_context+int64_t(begin_i);
        const int64_t last_out=start_-live_context+int64_t(live_window-1);
        int64_t min_x=0,max_x=0;
        RationalSinc<160,147>::span_bounds(first_out,last_out,min_x,max_x);
        require(min_x>=base_&&max_x<end_,"Capture resample context");
        for(size_t i=begin_i;i<live_window;++i){
            window_[i]=std::clamp(down_.sample_ring_unchecked(
                start_-live_context+int64_t(i),capture_.data(),ring_mask_,head_,base_),-1.f,1.f);
        }
        have_window_=true;
        pending_=true;return window_;
    }
    size_t render(const float* decoded,size_t count,float* out,size_t capacity){
        require(pending_&&decoded&&count==live_window&&out,"Invalid live decode");
        const auto begin=host_at(start_),end=host_at(start_+live_hop),tail_end=host_at(start_+live_hop+live_overlap);
        const size_t n=size_t(end-begin);
        const size_t tail_n=size_t(tail_end-end);
        require(n<=capacity&&n<=max_output,"Invalid output size");
        int64_t min_m=0,max_m=0;
        RationalSinc<147,160>::span_bounds(begin,tail_end-1,min_m,max_m);
        require(min_m>=start_-live_context&&max_m<start_-live_context+int64_t(count),"Decode resample context");
        const int64_t dec_base=start_-live_context;
        for(size_t i=0;i<n;++i){
            float v=up_.sample_unchecked(begin+int64_t(i),decoded,dec_base);
            require(std::isfinite(v),"Nonfinite resampled output");
            v=std::clamp(v,-1.f,1.f);
            if(have_tail_&&i<tail_.size()){
                float a=float(i+1)/float(tail_.size()+1);a=a*a*(3-2*a);
                v=blend(tail_[i],v,a);
            }
            out[i]=v;
        }
        tail_.resize(tail_n);
        for(size_t i=0;i<tail_n;++i){
            float v=up_.sample_unchecked(end+int64_t(i),decoded,dec_base);
            require(std::isfinite(v),"Nonfinite resampled output");
            tail_[i]=std::clamp(v,-1.f,1.f);
        }
        have_tail_=true;pending_=false;start_+=live_hop;
        const auto next_base=host_at(start_-live_context)-radius-1;
        const auto drop=size_t(next_base-base_);
        require(drop<=size_,"Invalid capture retirement");
        head_=(head_+drop)&ring_mask_;
        size_-=drop;
        base_=next_base;
        return n;
    }
};
}
