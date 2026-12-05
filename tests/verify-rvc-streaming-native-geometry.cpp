#include "framework/rvc_streaming_geometry.hpp"
#include "framework/rvc_streaming_protocol.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){using namespace rvc_stream;
 auto r=region(120,15);assert(r.begin==91&&r.end==120&&r.crop==8&&r.count==19);
 std::vector<float> old(120),tail(48);for(size_t i=0;i<old.size();++i)old[i]=i;for(size_t i=0;i<tail.size();++i)tail[i]=1000+i;
 update_pitch(old,tail,15);assert(old[0]==15&&old[71]==86&&old[72]==1000&&old.back()==1047);
 float s[360]{};s[100]=1;assert(std::abs(decode_pitch(s)-10*std::pow(2.,(1997.3794084376191+2000)/1200))<.001);s[100]=.01f;assert(decode_pitch(s)==0);
 assert(coarse_pitch(0)==1&&coarse_pitch(1100)==255);
 assert(reflected(-1,5)==1&&reflected(5,5)==3&&reflected(8,5)==0);
 Request q{magic,1,uint32_t(Command::convert),pcm_in,0};assert(valid(q,0)&&!valid(q,1));q.frames--;assert(!valid(q,0));q={magic,2,uint32_t(Command::reset),0,0};assert(valid(q,1));q.semitones=1;assert(!valid(q,1));
 bool bad=false;try{region(10,15);}catch(const std::invalid_argument&){bad=true;}assert(bad);std::cout<<"RVC_STREAM_GEOMETRY PASS\n";
}
