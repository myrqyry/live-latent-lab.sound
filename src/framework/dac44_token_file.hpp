#pragma once
#include "dac44_latent.hpp"
#include <array>
namespace sound_dac44 {
// Explicit little-endian, model-specific, non-executable token container.
// V1 binds to the pinned 44.1k 9-book FP32 model revision documented by
// prepare-dac44-onnx.py. Codebook-major layout matches ONNX audio_codes.
// [magic:8][version:u32][original samples:u32][frames:u32][10-bit indices].
using Bytes=std::vector<uint8_t>;
inline constexpr std::array<uint8_t,8> token_magic={'S','D','A','C','4','4','T','K'};
inline constexpr size_t header_bytes=20;
inline constexpr size_t max_token_bytes=header_bytes+(max_frames*books*10+7)/8;
struct TokenFile{size_t samples;Codes codes;};
inline void append_u32(Bytes& b,uint32_t v){for(unsigned i=0;i<4;++i)b.push_back(uint8_t(v>>(8*i)));}
inline uint32_t read_u32(const Bytes& b,size_t pos){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(b[pos+i])<<(8*i);return v;}
inline void validate_length(size_t n,size_t frames){
    require(n&&n<=max_samples&&frames==(n+hop-1)/hop,"Invalid token file length");
}
inline Bytes pack(const Codes& c,size_t samples){
    validate(c);validate_length(samples,c.frames);
    Bytes out(token_magic.begin(),token_magic.end());out.reserve(header_bytes+(c.values.size()*10+7)/8);
    append_u32(out,1);append_u32(out,uint32_t(samples));append_u32(out,uint32_t(c.frames));
    uint32_t bits=0;unsigned count=0;
    for(int64_t v:c.values){
        bits|=uint32_t(v)<<count;count+=10;
        while(count>=8){out.push_back(uint8_t(bits));bits>>=8;count-=8;}
    }
    if(count)out.push_back(uint8_t(bits));return out;
}
inline TokenFile unpack(const Bytes& bytes){
    require(bytes.size()>=header_bytes&&bytes.size()<=max_token_bytes&&std::equal(token_magic.begin(),token_magic.end(),bytes.begin()),"Invalid DAC44 token header");
    require(read_u32(bytes,8)==1,"Unsupported DAC44 token version");
    const size_t samples=read_u32(bytes,12),frames=read_u32(bytes,16);
    validate_length(samples,frames);
    const size_t n=frames*books;
    require(bytes.size()==header_bytes+(n*10+7)/8,"Invalid token payload length");
    TokenFile out{samples,{frames,{}}};out.codes.values.reserve(n);
    uint32_t bits=0;unsigned count=0;size_t pos=header_bytes;
    for(size_t i=0;i<n;++i){
        while(count<10){bits|=uint32_t(bytes[pos++])<<count;count+=8;}
        out.codes.values.push_back(bits&1023);bits>>=10;count-=10;
    }
    require(bits==0&&pos==bytes.size(),"Noncanonical token padding");
    return out;
}
}
