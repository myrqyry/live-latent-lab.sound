#pragma once
#include "live-stem-pipeline.hpp"
#include <array>
namespace sound_rave {
constexpr size_t hop=8192, window=2*hop, delay=3*hop;
constexpr size_t context_hop=2048,context_delay=2*context_hop;
class Pipeline {
public:
 explicit Pipeline(bool context=false):context_(context){}
 size_t hop_frames()const{return context_?context_hop:hop;}
 size_t delay_frames()const{return context_?context_delay:delay;}
 bool ok() const {return valid_.load(std::memory_order_acquire);}
 void invalidate(){valid_.store(false,std::memory_order_release);}
 bool next(float* l,float* r){
  if(!ok())return false;
  if(context_)return input_.pop(l,r,context_hop);
  if(!primed_){
   if(!input_.pop(l,r,window))return false;
   primed_=true;
  }else{
   std::copy(last_l_.begin(),last_l_.end(),l);
   std::copy(last_r_.begin(),last_r_.end(),r);
   if(!input_.pop(l+hop,r+hop,hop))return false;
  }
  std::copy_n(l+hop,hop,last_l_.begin());std::copy_n(r+hop,hop,last_r_.begin());
  return true;
 }
 bool publish(const float* l,const float* r){
  if(!ok())return false;
  if(context_){if(!output_.push(l,r,context_hop)){invalidate();return false;}return true;}
  for(size_t i=0;i<hop;++i){
   const float w=float(i)/float(hop-1);
   blended_l_[i]=published_?prev_l_[i]*(1-w)+l[i]*w:l[i];
   blended_r_[i]=published_?prev_r_[i]*(1-w)+r[i]*w:r[i];
  }
  std::copy_n(l+hop,hop,prev_l_.begin());std::copy_n(r+hop,hop,prev_r_.begin());
  published_=true;
  if(!output_.push(blended_l_.data(),blended_r_.data(),hop)){invalidate();return false;}
  return true;
 }
 void process(float* l,float* r,size_t n){
  if(!n)return;
  if(!ok()||!input_.push(l,r,n)){invalidate();std::fill_n(l,n,0.f);std::fill_n(r,n,0.f);return;}
  const size_t latency=delay_frames();
  size_t zero=std::min(n,played_<latency?latency-played_:size_t(0));
  std::fill_n(l,zero,0.f);std::fill_n(r,zero,0.f);
  if(n>zero&&!output_.pop(l+zero,r+zero,n-zero)){invalidate();std::fill_n(l+zero,n-zero,0.f);std::fill_n(r+zero,n-zero,0.f);}
  played_=std::min(latency,played_+n);
 }
private:
 const bool context_;
 stts::StereoSpscQueue input_{8*hop},output_{8*hop};
 std::atomic<bool> valid_{true};
 size_t played_=0;
 bool primed_=false,published_=false;
 std::array<float,hop> last_l_{},last_r_{},prev_l_{},prev_r_{},blended_l_{},blended_r_{};
};
}
