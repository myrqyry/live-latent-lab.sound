#pragma once
#include "dac44_live_window.hpp"
#include <cstring>
namespace sound_dac44 {
class LiveEncoderHistory{
    std::array<float,live_window> previous_{};
    uint32_t seq_=0;
    bool valid_=false;
public:
    bool eligible(const Vec& pcm,uint32_t seq)const noexcept{
        return valid_&&seq_!=UINT32_MAX&&seq==seq_+1&&pcm.size()==live_window&&
          std::memcmp(previous_.data()+live_hop,pcm.data(),(live_window-live_hop)*sizeof(float))==0;
    }
    void invalidate()noexcept{valid_=false;}
    void commit(const Vec& pcm,uint32_t seq){
        require(pcm.size()==live_window&&seq!=0,"Invalid encoder history");
        std::copy(pcm.begin(),pcm.end(),previous_.begin());seq_=seq;valid_=true;
    }
};
}
