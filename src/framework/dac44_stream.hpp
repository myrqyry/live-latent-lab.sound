#pragma once
// Contextual reconstruction for offline qualification, not a realtime queue.
// Work with absolute codec-frame coordinates and fixed padded windows.
#include "dac44_latent.hpp"
#include <chrono>
namespace sound_dac44 {
struct StreamGeometry {size_t emit,left,right,overlap;};
struct StreamResult {Vec audio;std::vector<double> times_ms;};
template<class Convert>
StreamResult stream_reconstruct(const Vec& input,StreamGeometry g,Convert&& convert){
    require(!input.empty()&&input.size()<=max_samples,"Invalid stream length");
    finite(input);
    require(g.emit&&g.emit<=64&&g.left<=64&&g.right<=64&&g.overlap<=g.emit,"Invalid stream geometry");
    size_t step=g.emit*hop,left=g.left*hop,overlap=g.overlap*hop;
    const size_t window=(g.emit+g.left+g.right+g.overlap)*hop;
    StreamResult result{Vec(input.size()),{}};
    Vec previous(overlap),block(window);
    for(size_t start=0;start<input.size();start+=step){
        std::fill(block.begin(),block.end(),0.f);
        const int64_t origin=int64_t(start)-int64_t(left);
        size_t from=origin<0?size_t(-origin):0;
        size_t src=origin<0?0:size_t(origin);
        if(src<input.size())std::copy_n(input.data()+src,std::min(window-from,input.size()-src),block.data()+from);
        const auto t=std::chrono::steady_clock::now();
        auto decoded=convert(block);
        result.times_ms.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());
        require(decoded.size()==window,"Unexpected stream decoder length");finite(decoded);
        auto n=std::min(step,input.size()-start);
        for(size_t i=0;i<n;++i){
            float v=decoded[left+i];
            if(start&&i<overlap){
                float a=float(i+1)/float(overlap+1);a=a*a*(3-2*a);
                v=blend(previous[i],v,a);
            }
            result.audio[start+i]=v;
        }
        if(overlap)std::copy_n(decoded.data()+left+step,overlap,previous.data());
    }
    return result;
}
}
