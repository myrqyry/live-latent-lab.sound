#pragma once
#include "rvc_streaming_geometry.hpp"
#include "fixed_delay_mono_pipeline.hpp"
#include <array>
namespace rvc_stream {
// Fixed rational block converter. A 25-input-sample causal FIR delay
// preserves history across calls; no per-hop phase rounding at either rate.
class BlockResampler {
    static constexpr size_t taps=48,history=taps;
    size_t input_,output_;std::vector<std::array<float,taps>> coeff_;
    std::vector<float> samples_,result_;
public:
    BlockResampler(size_t input,size_t output):input_(input),output_(output),coeff_(output),samples_(history+input),result_(output){
        constexpr double pi=3.14159265358979323846;
        const double fc=.45*std::min(1.,double(output)/input);
        for(size_t i=0;i<output;++i){double frac=double((i*input)%output)/output,sum=0;
            for(size_t j=0;j<taps;++j){double t=double(j)-23-frac;double v=(std::abs(t)<1e-10?2*fc:std::sin(2*pi*fc*t)/(pi*t))*(.5-.5*std::cos(2*pi*j/(taps-1)));coeff_[i][j]=float(v);sum+=v;}
            for(auto&v:coeff_[i])v/=float(sum);
        }
    }
    void reset(){std::fill(samples_.begin(),samples_.end(),0);}
    const std::vector<float>& run(const float*pcm,size_t n){
        if(!pcm||n!=input_)throw std::invalid_argument("RVC resample block");
        std::copy_n(pcm,n,samples_.begin()+history);
        for(size_t i=0;i<output_;++i){size_t base=i*input_/output_;float sum=0;for(size_t j=0;j<taps;++j)sum+=samples_[base+j]*coeff_[i][j];result_[i]=std::clamp(sum,-1.f,1.f);}
        std::copy_n(samples_.end()-history,history,samples_.begin());return result_;
    }
};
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
