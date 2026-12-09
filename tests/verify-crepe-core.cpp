#include "framework/crepe_pitch.hpp"
#include <iostream>
using namespace sound_crepe;
int main(){
 std::array<float,360> p{};if(decode(p.data()).hz!=0)return 1;
 p[228]=.95f;auto v=decode(p.data());if(v.hz<440||v.hz>465||v.confidence<.9)return 2;
 p[228]=.3f;if(decode(p.data()).hz!=0)return 3;
 p[0]=NAN;try{decode(p.data());return 4;}catch(const std::exception&){}
 Window stream;size_t count=0;std::array<float,16000> pcm{};
 stream.feed(pcm.data(),pcm.size(),[&](const auto& frame){if(frame.size()!=1024)throw 1;++count;});
 if(count!=94)return 5;
 stream.reset();count=0;stream.feed(pcm.data(),1023,[&](auto&){++count;});if(count)return 6;
 std::cout<<"CREPE_CORE_PASS\n";
}
