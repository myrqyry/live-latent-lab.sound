#pragma once
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace stts {
// Worker-owned stitcher. All lengths must be aligned to the codec hop.
// Window: left context | emitted hop | overlap with next hop | right context.
// Discard context; blend the retained previous tail into the current prefix.
class CodecOverlap {
    size_t hop_,context_,overlap_;
    std::vector<float> tail_;
    bool have_tail_=false;
public:
    CodecOverlap(size_t hop,size_t context,size_t overlap)
        :hop_(hop),context_(context),overlap_(overlap),tail_(overlap){
        if(!hop||overlap<2||overlap>hop||context>hop)
            throw std::invalid_argument("Invalid codec overlap geometry");
    }
    size_t hop()const{return hop_;}
    size_t window()const{return hop_+2*context_+overlap_;}
    size_t lookahead()const{return context_+overlap_;}
    void reset(){have_tail_=false;}
    bool push(const float* decoded,size_t count,float* out){
        if(!decoded||!out||count!=window())return false;
        for(size_t i=context_;i<context_+hop_+overlap_;++i)
            if(!std::isfinite(decoded[i]))return false;
        const float* center=decoded+context_;
        std::copy_n(center,hop_,out);
        if(have_tail_)for(size_t i=0;i<overlap_;++i){
            const float t=float(i)/float(overlap_-1);
            const float w=t*t*(3.f-2.f*t);
            out[i]=tail_[i]*(1.f-w)+center[i]*w;
        }
        std::copy_n(center+hop_,overlap_,tail_.data());
        have_tail_=true;
        return true;
    }
};
}
