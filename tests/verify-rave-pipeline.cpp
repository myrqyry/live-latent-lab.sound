#include "framework/rave_pipeline.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace sound_rave;
int main(){
  Pipeline p;
  std::vector<float> l(hop,0.25f),r(hop,-0.25f),a(window),b(window);
  for(unsigned i=0;i<3;i++){
    std::fill(l.begin(),l.end(),0.25f+i);std::fill(r.begin(),r.end(),-0.25f-i);
    p.process(l.data(),r.data(),hop);
    for(float v:l)assert(v==0);
    if(i==0)assert(!p.next(a.data(),b.data()));
    else {
      assert(p.next(a.data(),b.data()));
      assert(a[0]==0.25f+i-1 && a[hop]==0.25f+i);
      assert(b[0]==-0.25f-i+1 && b[hop]==-0.25f-i);
      std::fill(a.begin(),a.end(),float(i));
      std::fill(b.begin(),b.end(),-float(i));
      assert(p.publish(a.data(),b.data()));
    }
  }
  p.process(l.data(),r.data(),hop);
  for(float v:l)assert(v==1);
  assert(p.next(a.data(),b.data()));
  std::fill(a.begin(),a.end(),3.f);std::fill(b.begin(),b.end(),-3.f);
  assert(p.publish(a.data(),b.data()));
  p.process(l.data(),r.data(),hop);
  assert(l.front()==1.f && l.back()==2.f && r.front()==-1.f && r.back()==-2.f);
  p.process(l.data(),r.data(),hop);
  assert(l.front()==2.f && l.back()==3.f);
  p.process(l.data(),r.data(),hop);
  assert(!p.ok()); for(float v:l)assert(v==0);
  p.process(l.data(),r.data(),hop);for(float v:r)assert(v==0);
  std::puts("RAVE_PIPELINE_PASS");
}
