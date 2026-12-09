#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Preserve the original level of quiet utterances. Attenuate loud ones
// uniformly BEFORE conversion rather than hard clipping individual samples.
inline bool bark_pcm16(const float* pcm,int frames,std::vector<int16_t>& output){
    output.clear();
    if(!pcm||frames<=0)return false;
    constexpr double peak_limit=.8912509381337456; // -1 dBFS sample peak
    double peak=0,power=0;
    for(int i=0;i<frames;++i){
        const double v=pcm[i];
        if(!std::isfinite(v))return false;
        peak=std::max(peak,std::abs(v));
        power+=v*v;
    }
    if(peak==0||power/frames<1e-6)return false;
    const double gain=std::min(1.,peak_limit/peak);
    output.resize(frames);
    for(int i=0;i<frames;++i)
        output[i]=int16_t(gain==1. ? std::lround(pcm[i]*32767) : std::lround(double(pcm[i])*gain*32767.));
    return true;
}
