#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
namespace rvc_stream {
struct RetrievalControls { int strength=50,protection=0; };
inline constexpr bool valid_controls(int32_t packed){return packed>=0&&packed<=10200;}
inline constexpr int32_t encode_controls(RetrievalControls c){
    if(c.strength<0||c.strength>100||c.protection<0||c.protection>100)
        throw std::invalid_argument("RVC retrieval controls");
    return c.strength*101+c.protection;
}
inline constexpr RetrievalControls decode_controls(int32_t packed){
    if(!valid_controls(packed))throw std::invalid_argument("RVC retrieval controls");
    return {packed/101,packed%101};
}
inline int quantize_control(double value,int fallback){
    return std::isfinite(value)?int(std::lround(std::clamp(value,0.,1.)*100)):fallback;
}
// Pitch is on the expanded 10 ms grid, not the 20 ms ContentVec grid.
// Preserve original features only for unvoiced frames. This is not a
// separate consonant classifier or a dry-audio mix.
inline void protect_retrieved(float*out,const float*original,const float*retrieved,size_t n,float f0,int protection){
    if(f0>0||protection==0){std::copy_n(retrieved,n,out);return;}
    if(protection==100){std::copy_n(original,n,out);return;}
    const float amount=protection*.01f;
    for(size_t j=0;j<n;++j)out[j]=retrieved[j]+amount*(original[j]-retrieved[j]);
}
}
