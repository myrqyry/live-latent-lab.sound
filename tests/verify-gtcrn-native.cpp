#include "engines/gtcrn.hpp"
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>
int main(int argc,char**argv){
 if(argc!=5)return 2;
 sound_gtcrn::Engine e;
 if(e.open(argv[1],argv[4])||!e.open(argv[1],argv[2]))return 3;
 std::ifstream file(argv[3],std::ios::binary);
 std::array<float,256> input{},output{};
 std::vector<float> result;
 size_t hops=0;
 while(file.read(reinterpret_cast<char*>(input.data()),sizeof(input))){
  size_t n=e.feed(input.data(),output.data());
  if(n!=(hops?256:0))return 4;
  ++hops;result.insert(result.end(),output.begin(),output.begin()+n);
 }
 if(hops<200||result.size()!=(hops-1)*256)return 5;
 double energy=0,voice=0;
 for(size_t i=8000;i<14000;++i)energy+=result[i]*result[i];
 for(size_t i=16000;i<50000;++i)voice+=result[i]*result[i];
 double rms=std::sqrt(energy/6000);
 std::cout<<"GTCRN_NATIVE rms="<<rms<<" voice_energy="<<voice<<" hops="<<hops<<"\n";
 if(rms>.005||voice<.01)return 6;
 e.reset();
 if(e.feed(input.data(),output.data())!=0||e.feed(input.data(),output.data())!=256)return 7;
 input[0]=NAN;
 try{e.feed(input.data(),output.data());return 8;}catch(const std::exception&){}
 return 0;
}
