#pragma once
#include <cmath>
#include <stdexcept>
#include <vector>
namespace rvc_stream {
// Pinned FCPE export emits a final centre frame and NaN for some unvoiced
// frames (documented upstream). This is not a general nonfinite PCM waiver.
inline std::vector<float> fcpe_frames(const float* values,size_t count,size_t frames){
    if((frames!=48&&frames!=120)||count!=frames+1)throw std::runtime_error("FCPE frame geometry");
    std::vector<float> result(frames);
    for(size_t i=0;i<count;++i){
        const float v=values[i];
        if(!std::isnan(v)&&(!std::isfinite(v)||v<0||v>4000))throw std::runtime_error("FCPE pitch range");
        if(i<frames)result[i]=std::isnan(v)?0.f:v;
    }
    return result;
}
}
