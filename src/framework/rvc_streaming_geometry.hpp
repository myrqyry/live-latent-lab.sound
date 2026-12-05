#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace rvc_stream {
inline constexpr size_t context=120,hop=15,pcm_in=hop*160,voice_rate=40000,pcm_out=hop*400,latent_channels=192;
struct Region{size_t begin,end,crop,count;};
inline Region region(size_t frames,size_t block){
    if(block<4||frames<block+6)throw std::invalid_argument("RVC region");
    const size_t start=frames-block-6,begin=start>8?start-8:0,count=block+4;
    return {begin,std::min(frames,start+count+8),start-begin,count};
}
inline void update_pitch(std::vector<float>& old,const std::vector<float>& tail,size_t step){
    if(!step||step>tail.size()||tail.size()>old.size())throw std::invalid_argument("RVC pitch geometry");
    std::move(old.begin()+step,old.begin()+step+old.size()-tail.size(),old.begin());
    std::copy(tail.begin(),tail.end(),old.end()-tail.size());
}
inline float decode_pitch(const float* p){
    auto i=std::max_element(p,p+360)-p;if(p[i]<=.03f)return 0;
    double sum=0,weight=0;for(auto j=std::max<ptrdiff_t>(0,i-4);j<=std::min<ptrdiff_t>(359,i+4);++j){sum+=p[j]*(1997.3794084376191+20*j);weight+=p[j];}
    return float(10*std::exp2(sum/std::max(weight,1e-12)/1200));
}
inline int64_t coarse_pitch(float f){
    const double lo=1127*std::log1p(50./700),hi=1127*std::log1p(1100./700);
    return int64_t(std::nearbyint(std::clamp(1+(1127*std::log1p(double(f)/700)-lo)*254/(hi-lo),1.,255.)));
}
inline size_t reflected(ptrdiff_t i,size_t n){
    if(n<2)throw std::invalid_argument("RVC reflection");
    const auto period=ptrdiff_t(2*(n-1));i%=period;
    if(i<0)i+=period;
    return size_t(i<ptrdiff_t(n)?i:period-i);
}
}
