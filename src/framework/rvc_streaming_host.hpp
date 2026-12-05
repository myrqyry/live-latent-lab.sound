#pragma once
#include "rvc_streaming_resampler.hpp"
#include "fixed_delay_mono_pipeline.hpp"
#include <array>
namespace rvc_stream {
inline constexpr size_t delay_ms=450;
class HostBridge {
    size_t n_,skip_;BlockResampler down_,up_;std::vector<float> mono_;bool first_=true;
    static size_t block(size_t rate){if(rate!=44100&&rate!=48000)throw std::invalid_argument("RVC host rate");return rate*15/100;}
public:
    explicit HostBridge(size_t rate):n_(block(rate)),skip_(rate*6/100),down_(n_,pcm_in),up_(pcm_out,n_),mono_(n_){}
    size_t frames()const{return n_;}
    const std::vector<float>& capture(const float*l,const float*r){for(size_t i=0;i<n_;++i){float v=(l[i]+r[i])*.5f;mono_[i]=std::isfinite(v)?std::clamp(v,-1.f,1.f):0;}return down_.run(mono_.data(),n_);}
    std::vector<float> render(const std::vector<float>&v){const auto& out=up_.run(v.data(),v.size());size_t skip=first_?skip_:0;first_=false;return {out.begin()+skip,out.end()};}
    void reset(){down_.reset();up_.reset();first_=true;}
};
class Pipeline:public stts::FixedDelayMonoPipeline{
public:explicit Pipeline(size_t rate):FixedDelayMonoPipeline(rate*15/100,rate*delay_ms/1000,rate*15/100,rate*2,rate*2,100.f/rate){}
};
}
