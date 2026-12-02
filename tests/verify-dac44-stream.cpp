#include "engines/dac44_onnx.hpp"
#include "framework/dac44_stream.hpp"
#include <cstdio>
#include <fstream>
#include <chrono>
using namespace sound_dac44;
static double mse(const Vec&a,const Vec&b){require(a.size()==b.size()&&!a.empty(),"geometry");double e=0;for(size_t i=0;i<a.size();++i){double d=a[i]-b[i];e+=d*d;}return e/a.size();}
static Vec read(const char* path){
 std::ifstream f(path,std::ios::binary|std::ios::ate);auto n=f.tellg();
 require(n>0&&n<=std::streamoff(max_samples*4)&&n%4==0,"invalid test input");
 Vec v(size_t(n)/4);f.seekg(0);require(bool(f.read(reinterpret_cast<char*>(v.data()),n)),"read");return v;
}
int main(int argc,char**argv){
 if(argc!=4)return 2;
 try{
  Codec codec(argv[1],4,Provider::Cuda);
  const auto convert=[&](const Vec& x){return codec.decode(codec.latent(codec.encode(x),9),x.size());};
  bool ok=true;
  for(size_t n:{size_t(1),hop-1,hop,hop+1,8*hop-1,8*hop,8*hop+1,17*hop+3}){
   Vec input(n);for(size_t i=0;i<n;++i)input[i]=float((i%43)-21.)/23.f;
   auto out=stream_reconstruct(input,{8,12,12,4},[](const Vec&x){return x;});
   ok&=out.audio==input;
  }
  auto rejects=[&](auto fn){try{fn();return false;}catch(const std::exception&){return true;}};
  ok&=rejects([&]{stream_reconstruct(Vec{.1f},{0,12,12,4},[](const Vec& x){return x;});});
  ok&=rejects([&]{stream_reconstruct(Vec{.1f},{8,12,12,4},[](const Vec&){return Vec{};});});
  // Prewarm the exact contextual shape before measuring warmed processing.
  convert(Vec(36*hop,.01f));
  for(int k=2;k<4;++k){
   auto input=read(argv[k]),reference=convert(input);
   auto naive=stream_reconstruct(input,{8,0,0,0},convert);
   auto contextual=stream_reconstruct(input,{8,12,12,4},convert);
   require(contextual.audio.size()==input.size(),"length");
   finite(contextual.audio);
   // Correct absolute sample placement with an identity converter, even
   // when input ends between latent frames or overlap boundaries.
   auto identity=stream_reconstruct(input,{8,12,12,4},[](const Vec&x){return x;});
   double e=mse(contextual.audio,reference),base=mse(naive.audio,reference),alignment=mse(identity.audio,input);
   ok&=e<base&&alignment<1e-15&&contextual.times_ms.size()==(input.size()+8*hop-1)/(8*hop);
   auto times=contextual.times_ms;std::sort(times.begin(),times.end());
   std::printf("DAC44_STREAM clip=%d samples=%zu blocks=%zu naive_mse=%g context_mse=%g identity_mse=%g median_ms=%.2f max_ms=%.2f deadline_ms=%.2f\n",k-1,input.size(),times.size(),base,e,alignment,times[times.size()/2],times.back(),8000.*hop/rate);
  }
  std::printf("DAC44_STREAM_PASS=%d\n",ok);return ok?0:1;
 }catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
