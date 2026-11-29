#pragma once
#include "dac_native_protocol.hpp"
#include "fixed_delay_mono_pipeline.hpp"
#include "codec_overlap.hpp"
#include <array>
#include <cmath>
namespace sound_dac {
#ifdef SOUND_DAC_LOW_LATENCY
inline constexpr int delay_ms=360,warm_budget_ms=65;
#else
inline constexpr int delay_ms=400,warm_budget_ms=85;
#endif
inline constexpr size_t delay=delay_ms*48;
static_assert(delay>first+size_t(warm_budget_ms+20)*48);

class Window {
    std::array<float,window> pcm_{};
    size_t needed_=first;
public:
    size_t needed()const{return needed_;}
    const std::array<float,window>& push(const float*l,const float*r,size_t n){
        if(n!=needed_)throw std::invalid_argument("DAC window size");
        if(n==hop)std::move(pcm_.begin()+hop,pcm_.end(),pcm_.begin());
        for(size_t i=0;i<n;++i){
            const float v=(l[i]+r[i])*.5f;
            pcm_[window-n+i]=std::isfinite(v)?std::clamp(v,-1.f,1.f):0.f;
        }
        needed_=hop;return pcm_;
    }
};
class Pipeline:public stts::FixedDelayMonoPipeline{
public:Pipeline():FixedDelayMonoPipeline(sound_dac::hop,sound_dac::delay,first,48000*2,48000,100.f/48000){}
};
}
