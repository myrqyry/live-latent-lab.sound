#include "framework/rvc_streaming_protocol.hpp"
#include "framework/rvc_retrieval_controls.hpp"
#include <cassert>
#include <limits>
#include <iostream>
int main(){
 using namespace rvc_stream;
 for(int strength=0;strength<=100;++strength)for(int protection=0;protection<=100;++protection){
  RetrievalControls c{strength,protection};
  auto q=controls_request(1,c);
  assert(valid(q,0)&&!valid(q,1));
  auto d=decode_controls(q.semitones);
  assert(d.strength==strength&&d.protection==protection);
 }
 auto q=controls_request(1,{50,0});
 q.frames=1;assert(!valid(q,0));q.frames=0;q.semitones=-1;assert(!valid(q,0));q.semitones=10201;assert(!valid(q,0));
 assert(quantize_control(.504,50)==50&&quantize_control(.506,50)==51);
 assert(quantize_control(-1,50)==0&&quantize_control(2,50)==100);
 assert(quantize_control(std::numeric_limits<double>::quiet_NaN(),50)==50);
 float original[]={1,-1},retrieved[]={.5f,1};
 float out[2]{};
 protect_retrieved(out,original,retrieved,2,0.f,100);assert(out[0]==1&&out[1]==-1);
 protect_retrieved(out,original,retrieved,2,220.f,100);assert(out[0]==.5f&&out[1]==1);
 protect_retrieved(out,original,retrieved,2,0.f,50);assert(out[0]==.75f&&out[1]==0);
 protect_retrieved(out,original,retrieved,2,0.f,0);assert(out[0]==.5f&&out[1]==1);
 std::cout<<"RVC_RETRIEVAL_CONTROLS PASS 10201 combinations\n";
}
