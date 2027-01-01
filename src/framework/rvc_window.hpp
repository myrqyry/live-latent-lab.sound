#pragma once
#include "fixed_delay_mono_pipeline.hpp"
#include <array>
#include <cmath>
#include <numeric>
#include <stdexcept>
namespace rvc_native {
// Bounded host-rate capture, fixed delayed stereo dry, mono wet.
// No lock, allocation, I/O or inference on the audio callback.
class Pipeline : public stts::FixedDelayMonoPipeline {
public:
    explicit Pipeline(size_t rate):FixedDelayMonoPipeline(
        rate/2,rate*3/2,rate*3/4,rate*4,rate*3,100.f/rate){}
};
// One-second causal overlap window; initial 250 ms is zero history.
// Each subsequent window advances exactly 500 ms. Windowed-sinc lowpass
// resampling to 16 kHz, with coefficient table built off the audio thread.
class Window {
    static constexpr size_t out_size_=16000;
    size_t rate_,needed_,phases_,step_;
    std::vector<float> history_;
    std::vector<std::array<float,48>> coeff_;
    std::array<float,out_size_> prev_out_{};
    bool has_prev_=false;
    float eval_sample(size_t i)const{
        const int pos=int(i*rate_/out_size_);
        const auto& c=coeff_[(i*step_)%phases_];
        float sum=0;
        if(pos>=23&&pos+24<int(rate_)){
            const float* hp=history_.data()+size_t(pos-23);
            for(int j=0;j<48;++j)sum+=hp[j]*c[j];
        }else{
            for(int j=0;j<48;++j){
                int k=std::clamp(pos+j-23,0,int(rate_-1));
                sum+=history_[size_t(k)]*c[j];
            }
        }
        return std::clamp(sum,-1.f,1.f);
    }
public:
    explicit Window(size_t rate):rate_(rate),needed_(rate*3/4),history_(rate){
        const size_t g=std::gcd(rate_,out_size_);
        phases_=out_size_/g;
        step_=rate_/g;
        coeff_.resize(phases_);
        constexpr double pi=3.14159265358979323846;double fc=7200./rate;
        for(size_t p=0;p<phases_;++p){
            double frac=double(p)/double(phases_),sum=0;
            for(int j=0;j<48;++j){double t=j-23-frac;double v=(std::abs(t)<1e-9?2*fc:std::sin(2*pi*fc*t)/(pi*t))*(.5-.5*std::cos(2*pi*j/47.));coeff_[p][j]=float(v);sum+=v;}
            for(float& v:coeff_[p])v/=float(sum);
        }
    }
    size_t needed()const{return needed_;}
    size_t unique_phases()const{return phases_;}
    std::array<float,16000> push(const float* l,const float* r,size_t n){
        if(n!=needed_)throw std::invalid_argument("RVC window size");
        const bool overlap_shift=(n==rate_/2)&&has_prev_&&(rate_%2==0);
        if(n==rate_/2)std::move(history_.begin()+n,history_.end(),history_.begin());
        for(size_t i=0;i<n;++i){float v=(l[i]+r[i])*.5f;history_[rate_-n+i]=std::isfinite(v)?std::clamp(v,-1.f,1.f):0;}
        needed_=rate_/2;
        std::array<float,16000> out{};
        if(overlap_shift){
            const int half=int(rate_/2);
            for(size_t i=0;i<out_size_/2;++i){
                const int pos=int(i*rate_/out_size_);
                if(pos>=23&&pos+24<half)out[i]=prev_out_[i+out_size_/2];
                else out[i]=eval_sample(i);
            }
            for(size_t i=out_size_/2;i<out_size_;++i)out[i]=eval_sample(i);
        }else{
            for(size_t i=0;i<out_size_;++i)out[i]=eval_sample(i);
        }
        prev_out_=out;
        has_prev_=true;
        return out;
    }
};
}
