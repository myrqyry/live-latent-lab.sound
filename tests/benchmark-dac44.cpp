#include "engines/dac44_onnx.hpp"
#include <chrono>
#include <cstdio>
using namespace sound_dac44;
using Clock=std::chrono::steady_clock;
int main(int argc,char**argv){
 if(argc!=2&&argc!=3)return 2;
 bool cuda=argc==3&&std::string(argv[2])=="cuda";if(argc==3&&!cuda)return 2;
 try{
  Codec c(argv[1],4,cuda?Provider::Cuda:Provider::Cpu);
  for(size_t frames:{size_t(16),size_t(32),size_t(64),size_t(128)}){
   Vec input(frames*hop);
   for(size_t i=0;i<input.size();++i){double t=double(i)/rate;input[i]=float(.17*std::sin(6.283185307*220*t)+.09*std::sin(6.283185307*330*t)+.04*std::sin(6.283185307*660*t));}
   auto warm=c.decode(c.latent(c.encode(input),9),input.size());
   std::array<double,5> enc{},dec{},total{};
   auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};
   for(size_t i=0;i<enc.size();++i){
    auto a=Clock::now();auto code=c.encode(input);auto b=Clock::now();auto out=c.decode(c.latent(code,9),input.size());auto d=Clock::now();
    require(out.size()==input.size(),"Unexpected benchmark output");
    enc[i]=ms(a,b);dec[i]=ms(b,d);total[i]=ms(a,d);
   }
   std::sort(enc.begin(),enc.end());std::sort(dec.begin(),dec.end());std::sort(total.begin(),total.end());
   const double clip_ms=1000.*input.size()/rate;
   std::printf("DAC44_BENCH %s frames=%zu clip_ms=%.2f encode_p50_ms=%.2f rvq_decode_p50_ms=%.2f total_p50_ms=%.2f max_ms=%.2f realtime_factor=%.3f\n",cuda?"cuda":"cpu",frames,clip_ms,enc[2],dec[2],total[2],total.back(),clip_ms/total[2]);
  }
  return 0;
 }catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
