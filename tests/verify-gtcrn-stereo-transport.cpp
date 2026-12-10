#include "framework/fixed_delay_mono_pipeline.hpp"
#include <array>
#include <cmath>
#include <iostream>
int main(){
 stts::FixedDelayMonoPipeline p(4,8,4,64,64,1.f,true);
 std::array<float,4> l{},r{},in_l{},in_r{};
 const std::array<float,4> a{.1f,.2f,.3f,.4f},b{-.1f,-.2f,-.3f,-.4f};
 for(int i=0;i<2;++i){
  l.fill(.6f);r.fill(-.7f);p.process(l.data(),r.data(),4,1.f);
  if(!p.worker_prepare()||!p.read(in_l.data(),in_r.data(),4)||!p.write_stereo(a.data(),b.data()))return 1;
 }
 l.fill(.6f);r.fill(-.7f);p.process(l.data(),r.data(),4,1.f);
 for(int i=0;i<4;++i)if(std::abs(l[i]-a[i])>1e-6||std::abs(r[i]-b[i])>1e-6)return 2;
 p.fail();l.fill(.8f);r.fill(-.9f);p.process(l.data(),r.data(),4,1.f);
 for(int i=0;i<4;++i)if(l[i]!=.6f||r[i]!=-.7f)return 3;
 if(!p.restart())return 4;
 l.fill(0);r.fill(0);p.process(l.data(),r.data(),4,1.f);
 if(!p.worker_prepare())return 5;
 // Mono write compatibility uses the same paired queue.
 for(int i=0;i<2;++i){
  l.fill(0);r.fill(0);p.process(l.data(),r.data(),4,1.f);
  if(!p.read(in_l.data(),in_r.data(),4)||!p.write(a.data()))return 6;
 }
 l.fill(0);r.fill(0);p.process(l.data(),r.data(),4,1.f);
 for(int i=0;i<4;++i)if(std::abs(l[i]-a[i])>1e-6||std::abs(r[i]-a[i])>1e-6)return 7;
 // One-sided/oversized publications must not enqueue anything.
 if(p.write_stereo(a.data(),nullptr)||p.write_stereo_variable(a.data(),b.data(),5))return 8;
 {
  stts::FixedDelayMonoPipeline q(4,8,4,64,4,1.f,true);
  if(!q.write_stereo(a.data(),b.data())||q.write_stereo(a.data(),b.data())||
      !q.failed()||q.wet_overflows()!=1)return 9;
 }
 {
  stts::FixedDelayMonoPipeline q(4,8,4,64,64,1.f,true);
  l.fill(.6f);r.fill(-.7f);q.process(l.data(),r.data(),4,1.f);
  l.fill(.6f);r.fill(-.7f);q.process(l.data(),r.data(),4,1.f);
  if(!q.write_stereo_variable(a.data(),b.data(),2))return 10;
  l.fill(.6f);r.fill(-.7f);q.process(l.data(),r.data(),4,1.f);
  if(!q.failed()||q.wet_underruns()!=1)return 11;
  for(int i=0;i<2;++i)if(std::abs(l[i]-a[i])>1e-6||std::abs(r[i]-b[i])>1e-6)return 12;
  for(int i=2;i<4;++i)if(l[i]!=.6f||r[i]!=-.7f)return 13;
 }
 std::cout<<"GTCRN_PAIRED_TRANSPORT_PASS\n";
}
