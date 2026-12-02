#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace sound_dac44 {
using Vec=std::vector<float>;
inline constexpr size_t rate=44100,hop=512,books=9,latent_dim=1024,max_samples=rate*8;
inline constexpr size_t max_frames=(max_samples+hop-1)/hop;
inline constexpr std::array<const char*,books> cumulative={"/Add_output_0","/Add_1_output_0","/Add_2_output_0","/Add_3_output_0","/Add_4_output_0","/Add_5_output_0","/Add_6_output_0","/Add_7_output_0","/Add_8_output_0"};
struct Codes{size_t frames;std::vector<int64_t> values;};
struct Latent{size_t frames;Vec values;};
inline void require(bool ok,const char* reason){if(!ok)throw std::invalid_argument(reason);}
inline void finite(const Vec& v){require(std::all_of(v.begin(),v.end(),[](float x){return std::isfinite(x);}),"Nonfinite tensor");}
inline void validate(const Codes& c){
    require(c.frames&&c.frames<=max_frames&&c.values.size()==books*c.frames,"Invalid code geometry");
    require(std::all_of(c.values.begin(),c.values.end(),[](int64_t v){return v>=0&&v<1024;}),"Invalid code index");
}
inline void validate(const Latent& z){
    require(z.frames&&z.frames<=max_frames&&z.values.size()==latent_dim*z.frames,"Invalid latent geometry");finite(z.values);
}
inline void amount(float v){require(std::isfinite(v)&&v>=0&&v<=1,"Morph amount must be in [0,1]");}
inline float blend(float a,float b,float t){return t==0?a:t==1?b:float(double(a)*(1.-t)+double(b)*t);}
inline Latent morph(const Latent&a,const Latent&b,float first,float last){
    validate(a);validate(b);amount(first);amount(last);require(a.frames==b.frames,"Latent lengths must match");
    Latent out{a.frames,Vec(a.values.size())};
    for(size_t t=0;t<a.frames;++t){float w=a.frames==1?first:blend(first,last,float(t)/float(a.frames-1));
        for(size_t d=0;d<latent_dim;++d){size_t i=d*a.frames+t;out.values[i]=blend(a.values[i],b.values[i],w);}
    }return out;
}
inline Latent freeze(const Latent& z,size_t start,size_t length){
    validate(z);require(start<z.frames&&length&&length<=z.frames-start,"Invalid freeze phrase");
    Latent out{z.frames,Vec(z.values.size())};
    for(size_t d=0;d<latent_dim;++d)for(size_t t=0;t<z.frames;++t)out.values[d*z.frames+t]=z.values[d*z.frames+start+t%length];
    return out;
}
}
