#pragma once
#include <cstdint>
#include <cstddef>
#include <algorithm>
#include <array>
#include <vector>
namespace sound_dac {
struct TokenEffect {
    uint32_t mode=0,amount=0,seed=42;
};
inline bool valid_effect(TokenEffect e){
    return (e.mode==0&&e.amount<=100)||(e.mode==1&&e.amount<=100)||
        (e.mode>=2&&e.mode<=4&&e.amount>=2&&e.amount<=8);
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
        count!=size_t(frames)*q||!valid_effect(e)||e.mode>2||origin < -4500||origin>INT64_MAX-frames)return false;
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
// Worker-local bounded phrase capture. No history survives a mode/geometry
// change or a worker restart. Freeze replaces tokens, not PCM.
class TokenEditor {
    std::array<int32_t,16> phrase_{};
    uint32_t length_=0;
    int books_=0,size_=0,frames_=0;
    int64_t anchor_=0,next_=0;
    static int phase(int64_t t,uint32_t length){
        const auto n=int64_t(length);return int((t%n+n)%n);
    }
public:
    // Only a contiguous request with identical phrase geometry can reuse.
    int repeat_phase(int frames,int q,int size,int64_t origin,TokenEffect e) const {
        if(e.mode!=3||!valid_effect(e)||length_!=e.amount||books_!=q||
           size_!=size||frames_!=frames||origin!=next_||origin>INT64_MAX-frames)
            return -1;
        return phase(phase(origin,length_)-phase(anchor_,length_),length_);
    }
    bool advance_repeat(int frames,int q,int size,int64_t origin,TokenEffect e){
        if(repeat_phase(frames,q,size,origin,e)<0)return false;
        next_=origin+8;
        return true;
    }
    bool repeat(int32_t*data,int frames,int q,int size,int64_t origin,TokenEffect e){
        const int p=repeat_phase(frames,q,size,origin,e);
        if(p<0||!data)return false;
        for(int i=0;i<frames;++i)
            std::copy_n(phrase_.data()+phase(p+i,length_)*q,q,data+i*q);
        next_=origin+8;
        return true;
    }
    bool apply(int32_t*data,size_t count,int frames,int q,int size,int64_t origin,TokenEffect e){
        if(!valid_effect(e)||!edit_tokens(data,count,frames,q,size,origin,{}))return false;
        if(e.mode!=3)length_=0;
        if(e.mode<=2)return edit_tokens(data,count,frames,q,size,origin,e);
        // The live codec has eight left-context frames and at least eight
        // emitted frames. Require enough source tokens for a full phrase.
        if(frames<8+int(e.amount))return false;
        if(e.mode==3){
            if(repeat_phase(frames,q,size,origin,e)<0){
                length_=e.amount;books_=q;size_=size;frames_=frames;anchor_=origin+8;
                std::copy_n(data+8*q,length_*q,phrase_.data());
            }
            next_=origin+8;
            for(int i=0;i<frames;++i)
                std::copy_n(phrase_.data()+phase(phase(origin+i,length_)-phase(anchor_,length_),length_)*q,q,data+i*q);
        }else{
            // Reverse each absolute-time group. Retain context at window
            // edges when the corresponding token is outside the window.
            const std::vector<int32_t> original(data,data+count);
            for(int i=0;i<frames;++i){
                const int src=i+int(e.amount)-1-2*phase(origin+i,e.amount);
                if(src>=0&&src<frames)std::copy_n(original.data()+src*q,q,data+i*q);
            }
        }
        return true;
    }
};

}
