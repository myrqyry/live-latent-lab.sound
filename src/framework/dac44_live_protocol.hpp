#pragma once
#include "dac44_live_window.hpp"
namespace sound_dac44 {
inline constexpr uint32_t magic=0x44414334;
struct Edit {uint32_t quality=900,mode=0,length=4,amount=100;};
inline bool valid_edit(Edit e){return e.quality>=100&&e.quality<=900&&e.quality%50==0&&e.mode<=1&&e.length>=2&&e.length<=8&&e.amount<=100;}
struct Request{uint32_t magic,sequence,frames,quality,mode,length,amount;};
struct Reply{uint32_t magic,sequence,status,frames;};
static_assert(sizeof(Request)==28&&sizeof(Reply)==16);
inline bool valid(Request r){return r.magic==magic&&r.sequence&&r.frames==live_window&&valid_edit({r.quality,r.mode,r.length,r.amount});}
// Preserve a frozen *continuous* latent phrase across windows, and
// anchor every repeated frame on the same absolute model clock.
class LiveEdit {
    Vec phrase_;
    uint32_t length_=0,quality_=0;
    int64_t anchor_=0;
public:
    void apply(Latent& z,Edit e,int64_t origin){
        validate(z);require(valid_edit(e)&&z.frames==live_window/hop,"Invalid live edit");
        if(e.mode==0){length_=0;return;}
        if(length_!=e.length||quality_!=e.quality){
            length_=e.length;quality_=e.quality;anchor_=origin+live_context/hop;
            phrase_.resize(latent_dim*length_);
            for(size_t d=0;d<latent_dim;++d)std::copy_n(z.values.data()+d*z.frames+live_context/hop,length_,phrase_.data()+d*length_);
        }
        for(size_t i=0;i<z.frames;++i){
            int64_t t=origin+int64_t(i)-anchor_;
            size_t phase=size_t(t-floor_div(t,length_)*length_);
            for(size_t d=0;d<latent_dim;++d){
                auto& v=z.values[d*z.frames+i];v=blend(v,phrase_[d*length_+phase],float(e.amount)/100.f);
            }
        }
    }
};
}
