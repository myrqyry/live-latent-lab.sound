#include "framework/rvc_streaming_voice_rate.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){using namespace rvc_stream;
 for(size_t rate:{32000,40000,48000}){
  VoiceRate bridge(rate);assert(bridge.native_hop()==rate*15/100);
  std::vector<float>x(bridge.native_hop(),.25f);
  const auto &first=bridge.convert(x);assert(first.size()==pcm_out);
  const auto &second=bridge.convert(x);for(float v:second)assert(std::abs(v-.25f)<.0001f);
  bridge.reset();std::fill(x.begin(),x.end(),0.f);for(float v:bridge.convert(x))assert(v==0);
  double error=0;size_t count=0;
  for(size_t k=0;k<4;++k){
   for(size_t i=0;i<x.size();++i)x[i]=.3f*std::sin(6.28318530718*317*(k*x.size()+i)/rate);
   const auto &y=bridge.convert(x);
   if(k)for(size_t i=0;i<y.size();++i){double expected=.3*std::sin(6.28318530718*317*(double(k*x.size())+double(i)*rate/40000-(rate==40000?0:25))/rate);error+=std::pow(y[i]-expected,2);++count;}
  }
  assert(std::sqrt(error/count)<.001);
  bool wrong=false;try{bridge.convert(std::vector<float>(1));}catch(const std::invalid_argument&){wrong=true;}assert(wrong);
  std::cout<<"RVC_VOICE_RATE rate="<<rate<<" native="<<bridge.native_hop()<<" wire="<<pcm_out<<" PASS\n";
 }
 bool bad=false;try{VoiceRate b(44100);}catch(const std::invalid_argument&){bad=true;}assert(bad);
}
