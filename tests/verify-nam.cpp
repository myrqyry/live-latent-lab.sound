#include "framework/nam_capture.hpp"
#include <iostream>
#include <cmath>
#ifdef SOUND_NAM_TRACK_ALLOCATIONS
#include "tools/test/allocation_tracking.h"
#endif
using namespace sound_nam;
int main(int argc,char** argv)try{
 if(argc!=2)return 2;
 Capture model(argv[1],48000,2);
 std::array<float,512> a{},b{},dry{};
 double change=0;
 for(int block=0;block<100;++block){
  for(int i=0;i<512;++i)a[i]=b[i]=dry[i]=.2f*std::sin(6.283185307*440*(block*512+i)/48000);
  float* channels[]={a.data(),b.data()};
  bool ok=false;
#ifdef SOUND_NAM_TRACK_ALLOCATIONS
  allocation_tracking::run_allocation_test_no_allocations(nullptr,[&]{ok=model.process(channels,512,1,1,1);},nullptr,"Sound NAM stereo hot path");
#else
  ok=model.process(channels,512,1,1,1);
#endif
  if(!ok)return 3;
  for(int i=0;i<512;++i){if(!std::isfinite(a[i])||a[i]!=b[i])return 4;change+=std::abs(a[i]-dry[i]);}
 }
 if(change<1)return 5;
 a=dry;b=dry;float* channels[]={a.data(),b.data()};
 if(!model.process(channels,512,1,1,0)||a!=dry||b!=dry)return 6;
 try{Capture mismatch(argv[1],44100,2);return 7;}catch(const std::exception&){}
 try{Capture bad("/nonexistent.nam",48000,2);return 8;}catch(const std::exception&){}
 std::cout<<"NAM_CORE_PASS change="<<change<<" peak_budget="<<model.budget()<<std::endl;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
