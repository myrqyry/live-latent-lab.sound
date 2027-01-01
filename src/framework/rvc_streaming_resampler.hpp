#pragma once
#include "rvc_streaming_geometry.hpp"
#include <array>
#include <numeric>
namespace rvc_stream {
// Fixed rational block converter. A 25-input-sample causal FIR delay
// preserves history across calls; no per-hop phase rounding at either rate.
class BlockResampler {
    static constexpr size_t taps=48,history=taps;
    size_t input_,output_,phases_,step_;std::vector<std::array<float,taps>> coeff_;
    std::vector<float> samples_,result_;
public:
    BlockResampler(size_t input,size_t output):input_(input),output_(output),
        phases_(output/std::gcd(input,output)),step_(input/std::gcd(input,output)),
        coeff_(phases_),samples_(history+input),result_(output){
        constexpr double pi=3.14159265358979323846;
        const double fc=.45*std::min(1.,double(output)/input);
        for(size_t p=0;p<phases_;++p){double frac=double(p)/double(phases_),sum=0;
            for(size_t j=0;j<taps;++j){double t=double(j)-23-frac;double v=(std::abs(t)<1e-10?2*fc:std::sin(2*pi*fc*t)/(pi*t))*(.5-.5*std::cos(2*pi*j/(taps-1)));coeff_[p][j]=float(v);sum+=v;}
            for(auto&v:coeff_[p])v/=float(sum);
        }
    }
    void reset(){std::fill(samples_.begin(),samples_.end(),0);}
    const std::vector<float>& run(const float*pcm,size_t n){
        if(!pcm||n!=input_)throw std::invalid_argument("RVC resample block");
        std::copy_n(pcm,n,samples_.begin()+history);
        for(size_t i=0;i<output_;++i){size_t base=i*input_/output_;const auto& c=coeff_[(i*step_)%phases_];float sum=0;for(size_t j=0;j<taps;++j)sum+=samples_[base+j]*c[j];result_[i]=std::clamp(sum,-1.f,1.f);}
        std::copy_n(samples_.end()-history,history,samples_.begin());return result_;
    }
};
}
