#include "engines/dac44_onnx.hpp"
#include <cstdio>
using namespace sound_dac44;
double mse(const Vec&a,const Vec&b){
 require(a.size()==b.size(),"length mismatch");double e=0;
 for(size_t i=0;i<a.size();++i){double d=a[i]-b[i];e+=d*d;}return e/a.size();
}
int main(int argc,char**argv){
 if(argc!=3)return 2;
 try{
  Codec cpu(argv[1],4);
  Codec gpu(argv[1],4,Provider::Cuda,argv[2]);
  Vec x(32*hop);for(size_t i=0;i<x.size();++i)x[i]=.2f*std::sin(6.283185307*220*i/rate)+.08f*std::sin(6.283185307*330*i/rate);
  auto c=cpu.encode(x),g=gpu.encode(x);
  auto z=cpu.latent(c,9),gz=gpu.latent(c,9);
  auto a=cpu.decode(z,x.size()),b=gpu.decode(gz,x.size());
  auto d=gpu.decode(gpu.latent(g,9),x.size()),r=gpu.reference(g);r.resize(x.size());
  double latent=mse(z.values,gz.values),wave=mse(a,b),split=mse(d,r);
  size_t equal=0;for(size_t i=0;i<c.values.size();++i)equal+=c.values[i]==g.values[i];
  // Discrete ties can change token IDs; numerical parity is tested using
  // identical input codes, independently of the GPU encoder.
  bool ok=latent<1e-9&&wave<1e-8&&split<1e-8;
  for(auto& p:gpu.finish_profiles())std::printf("DAC44_PROFILE %s\n",p.c_str());
  std::printf("DAC44_CUDA_PASS=%d matching_codes=%zu/%zu latent_mse=%g waveform_mse=%g split_mse=%g\n",ok,equal,c.values.size(),latent,wave,split);
  return ok?0:1;
 }catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
