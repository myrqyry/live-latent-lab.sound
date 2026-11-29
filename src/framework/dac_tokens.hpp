#pragma once
#include <cstdint>
#include <cstddef>
#include <algorithm>
namespace sound_dac {
struct TokenEffect {
    uint32_t mode=0,amount=0,seed=42;
};
inline bool valid_effect(TokenEffect e){
    return (e.mode==0&&e.amount<=100)||(e.mode==1&&e.amount<=100)||
        (e.mode==2&&e.amount>=2&&e.amount<=8);
}
// Stateless hash over absolute token time, so overlapping windows choose
// the same edits instead of generating independent randomness at seams.
inline uint32_t token_hash(uint64_t x){
    x^=x>>30;x*=UINT64_C(0xbf58476d1ce4e5b9);
    x^=x>>27;x*=UINT64_C(0x94d049bb133111eb);
    return uint32_t(x^(x>>31));
}
inline bool edit_tokens(int32_t*data,size_t count,int frames,int q,int size,int64_t origin,TokenEffect e){
    if(!data||frames<=0||frames>4500||(q!=1&&q!=2)||size<2||size>65536||
        count!=size_t(frames)*q||!valid_effect(e)||origin < -4500||origin>INT64_MAX-frames)return false;
    for(size_t i=0;i<count;++i)if(data[i]<0||data[i]>=size)return false;
    if(e.mode==1&&e.amount){
        for(int i=0;i<frames;++i){
            uint64_t key=uint64_t(origin+i)^ (uint64_t(e.seed)<<32);
            if(token_hash(key)%100>=e.amount)continue;
            auto&v=data[size_t(i)*q+q-1];
            // Replace the residual codebook (or only book when q=1).
            // Codebook indices are categorical, not ordered amplitudes.
            v=int32_t((uint32_t(v)+1+token_hash(key^UINT64_C(0x7a07ce119e371f3d))%uint32_t(size-1))%uint32_t(size));
        }
    }else if(e.mode==2){
        // Walk backward, preserving the original anchor tokens. The left
        // context covers the largest possible hold interval.
        for(int i=frames-1;i>=0;--i){
            const int64_t t=origin+i;
            int back=int((t%e.amount+e.amount)%e.amount);
            int anchor=std::max(0,i-back);
            for(int k=0;k<q;++k)data[size_t(i)*q+k]=data[size_t(anchor)*q+k];
        }
    }
    return true;
}
}
