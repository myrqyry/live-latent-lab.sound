#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
namespace sound_crepe {
constexpr size_t frame_size=1024,hop=160,bins=360;
struct Pitch {float hz=0,confidence=0;};
inline Pitch decode(const float* p){
 size_t peak=0;for(size_t i=0;i<bins;++i){if(!std::isfinite(p[i])||p[i]<0||p[i]>1)throw std::runtime_error("CREPE activation range");if(p[i]>p[peak])peak=i;}
 if(p[peak]<=.5f)return {0,p[peak]};
 double sum=0,weight=0;for(size_t i=peak>4?peak-4:0;i<std::min(bins,peak+5);++i){sum+=i*p[i];weight+=p[i];}
 return {float(10*std::exp2((1997.3794084376191+20*sum/weight)/1200)),p[peak]};
}
inline bool normalize(std::array<float,frame_size>& f){
 double mean=0;for(auto x:f){if(!std::isfinite(x))throw std::runtime_error("Nonfinite CREPE audio");mean+=x;}mean/=f.size();
 double v=0;for(auto x:f)v+=(x-mean)*(x-mean);
 double sd=std::sqrt(v/f.size());if(sd<=1e-8)return false;
 for(auto& x:f)x=float((x-mean)/sd);return true;
}
class Window {
 std::array<float,frame_size> ring_{},frame_{};size_t pos_=0,count_=0,next_=frame_size;
public:
 void reset(){pos_=count_=0;next_=frame_size;}
 template<class F> void feed(const float* data,size_t n,F&& f){
  for(size_t i=0;i<n;++i){ring_[pos_]=data[i];pos_=(pos_+1)%frame_size;if(++count_==next_){
   for(size_t j=0;j<frame_size;++j)frame_[j]=ring_[(pos_+j)%frame_size];
   f(frame_);next_+=hop;
  }}
 }
};
struct Request {uint32_t magic=0x43525031,sequence=0;std::array<float,frame_size> pcm{};};
struct Reply {uint32_t magic=0x43525031,sequence=0;Pitch pitch{};};
inline bool valid(const Reply& r,uint32_t seq){return r.magic==0x43525031&&r.sequence==seq&&std::isfinite(r.pitch.hz)&&r.pitch.hz>=0&&r.pitch.hz<=2100&&std::isfinite(r.pitch.confidence)&&r.pitch.confidence>=0&&r.pitch.confidence<=1&&(r.pitch.hz==0||r.pitch.confidence>.5f);}
}
