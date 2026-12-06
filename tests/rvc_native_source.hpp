#pragma once
// Experimental single-harmonic NSF source arithmetic, inspired by Mobile RVC.
// Caller owns all storage and supplies standard-normal samples. No RNG,
// phase-lock state, audio callback integration, or model selection here.
#include <cmath>
#include <cstddef>
namespace rvc_source {
inline bool generate(const float*f0,size_t frames,int rate,float weight,float bias,
                     const float*noise,size_t samples,float*out){
    if(!f0||!noise||!out||!frames||frames>120||(rate!=32000&&rate!=40000&&rate!=48000)
       ||!std::isfinite(weight)||!std::isfinite(bias))return false;
    const size_t up=rate/100;
    if(samples!=frames*up)return false;
    for(size_t i=0;i<frames;++i)if(!std::isfinite(f0[i])||f0[i]<0||f0[i]>4000)return false;
    for(size_t i=0;i<samples;++i)if(!std::isfinite(noise[i]))return false;
    double phase=0;
    for(size_t i=0;i<frames;++i){
        float hz=f0[i],step=hz/float(rate),start=static_cast<float>(std::fmod(phase,1.0));
        float amp=hz>0?.003f:float(.1/3);
        for(size_t j=0;j<up;++j){
            size_t k=i*up+j;
            float sine=hz>0?.1f*std::sin(6.283185307179586f*(step*float(j+1)+start)):0;
            out[k]=std::tanh(weight*(sine+amp*noise[k])+bias);
        }
        phase+=std::fmod(step*float(up)+.5f,1.f)-.5f;
    }
    return true;
}
}
