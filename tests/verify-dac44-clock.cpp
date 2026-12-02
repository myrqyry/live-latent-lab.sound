#include "framework/dac44_live_window.hpp"
#include <cstdio>
#include <cmath>
using namespace sound_dac44;
int main(){
 bool ok=true; LiveWindow w; std::vector<float> l(max_input),r(max_input),out(max_output);
 uint64_t supplied=0,emitted=0; double err=0,peak=0;size_t nerr=0;
 auto signal=[](int64_t i){return .35f*std::sin(6.283185307179586*997.*double(i)/48000.);};
 for(int block=0;block<600;++block){
  auto n=w.needed(); if(!n||n>max_input)return 2;
  for(size_t i=0;i<n;++i)l[i]=r[i]=signal(supplied+i);
  auto &pcm=w.push(l.data(),r.data(),n); supplied+=n;
  auto z=w.render(pcm.data(),pcm.size(),out.data(),out.size());
  ok&=z>0&&z<=max_output;for(size_t i=0;i<z;++i){
   const double delta=out[i]-signal(emitted+i);
   if(emitted+i>64){err+=delta*delta;peak=std::max(peak,std::abs(delta));++nerr;}
  }
  emitted+=z;
  ok&=emitted==uint64_t(block+1)*4096*160/147;
 }
 ok&=err/nerr<1e-8&&peak<.001;
 printf("DAC44_CLOCK_PASS=%d emitted=%llu supplied=%llu rms=%g peak=%g\n",ok,(unsigned long long)emitted,(unsigned long long)supplied,std::sqrt(err/nerr),peak);
 return ok?0:1;
}
