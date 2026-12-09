#include "framework/rave_pipeline.hpp"
#include "framework/rave_protocol.hpp"
#include <cassert>
#include <cstdio>
using namespace sound_rave;
int main(){
 Pipeline p(true);
 assert(p.hop_frames()==2048&&p.delay_frames()==4096);
 std::vector<float> l(2048),r(2048),a(2048),b(2048);
 for(int i=0;i<20;++i){
  std::fill(l.begin(),l.end(),float(i+1));std::fill(r.begin(),r.end(),float(-i-1));
  p.process(l.data(),r.data(),2048);
  for(float v:l)assert(v==float(i<2?0:i-1));
  assert(p.next(a.data(),b.data()));
  assert(a.front()==float(i+1)&&b.back()==float(-i-1));
  assert(p.publish(a.data(),b.data()));
 }
 Request req;req.count=2048;assert(valid(req));
 req.width=.5;assert(!valid(req));
 req.width=0;req.sample_rate=44100;assert(!valid(req));
 Reply rep;rep.count=2048;assert(valid(rep,0,48000,2048));assert(!valid(rep,0,48000,16384));
 std::puts("RAVE_CONTEXT_PIPELINE_PASS");
}
