#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
namespace sound_rave {
constexpr uint32_t magic=0x31564152,version=2,rate=48000,frames=16384,context_frames=2048;
struct Request {uint32_t tag=magic,revision=version,sequence=0,count=frames,sample_rate=rate;float mix=1,width=0;float latent[8]{};};
struct Reply {uint32_t tag=magic,revision=version,sequence=0,count=frames,sample_rate=rate,status=0;};
static_assert(sizeof(Request)==60 && sizeof(Reply)==24 && sizeof(float)==4);
static_assert(__BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__ && std::numeric_limits<float>::is_iec559);
inline bool supported_rate(uint32_t sample_rate){return sample_rate==44100||sample_rate==rate;}
inline bool valid(const Request& r){
 if(r.tag!=magic||r.revision!=version||(r.count!=frames&&r.count!=context_frames)||!supported_rate(r.sample_rate)||(r.count==context_frames&&(r.sample_rate!=rate||r.width!=0))||!std::isfinite(r.mix)||r.mix<0||r.mix>1||!std::isfinite(r.width)||r.width<0||r.width>1)return false;
 for(float x:r.latent)if(!std::isfinite(x)||x< -3||x>3)return false;
 return true;
}
inline bool valid(const Reply& r,uint32_t seq,uint32_t sample_rate,uint32_t count=frames){return r.tag==magic&&r.revision==version&&r.sequence==seq&&r.count==count&&r.sample_rate==sample_rate&&!r.status;}
}
