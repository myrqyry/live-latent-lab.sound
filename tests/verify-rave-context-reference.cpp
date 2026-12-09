// Compare actual OBS context output with a whole-clip CUDA decode.
#include "brosoundml/rave.h"
#include "../tools/rave-worker/context.hpp"
#include <brotensor/runtime.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
static std::vector<float> read(const char* p){
 std::ifstream f(p,std::ios::binary|std::ios::ate);
 if(!f||f.tellg()<=0||f.tellg()%sizeof(float))throw std::runtime_error("invalid fixture");
 std::vector<float> v(size_t(f.tellg())/sizeof(float));f.seekg(0);
 if(!f.read(reinterpret_cast<char*>(v.data()),v.size()*sizeof(float)))throw std::runtime_error("read failed");
 return v;
}
int main(int argc,char**argv)try{
 if(argc!=5)return 2;
 auto pcm=read(argv[2]);auto captured=read(argv[3]);
 if(captured.size()!=pcm.size()*2||pcm.size()<=4096)return 3;
 const auto dry=pcm;
 for(float& x:pcm)x*=.75f;
 brotensor::init();
 if(!brotensor::is_available(brotensor::Device::CUDA))return 4;
 brosoundml::Rave model;model.load(argv[1],brotensor::Device::CUDA);
 auto z=model.encode(pcm);
 for(int i=0;i<z.frames;++i)z.at(2,i)+=std::stof(argv[4]);
 auto y=model.decode(z);
 const size_t count=pcm.size()-4096;
 if(y.samples.size()<count)return 5;
 double err=0,norm=0,peak=0;size_t peak_index=0;
 for(size_t i=0;i<count;++i){
  double a=captured[i+4096],b=y.samples[i];
  if(!std::isfinite(a)||!std::isfinite(b))return 6;
  if(a!=captured[pcm.size()+i+4096])return 7;
  double d=a-b;err+=d*d;norm+=b*b;if(std::abs(d)>peak){peak=std::abs(d);peak_index=i;}
 }
 double rel=std::sqrt(err/norm);
 std::cout<<"CONTEXT_OBS_REFERENCE relative_l2="<<rel<<" peak="<<peak<<" peak_index="<<peak_index<<" samples="<<count<<std::endl;
 // Independent replay of the exact worker context algorithm on the same
 // float input, not a replacement for the strict whole-clip comparison.
 sound_rave::Context context(model);
 double transport_peak=0;
 for(size_t i=0;i<count;i+=sound_rave::context_frames){
  std::array<float,sound_rave::context_frames> l{},r{};
  for(size_t j=0;j<l.size()&&i+j<dry.size();++j){l[j]=dry[i+j];r[j]=.5f*l[j];}
  sound_rave::Request req;req.count=sound_rave::context_frames;req.sequence=i/l.size();req.latent[2]=std::stof(argv[4]);
  if(!context.process(req,l.data(),r.data()))return 8;
  for(size_t j=0;j<l.size()&&i+j<count;++j){
   transport_peak=std::max(transport_peak,std::abs(double(l[j])-captured[i+j+4096]));
   transport_peak=std::max(transport_peak,std::abs(double(r[j])-captured[pcm.size()+i+j+4096]));
  }
 }
 std::cout<<"CONTEXT_OBS_TRANSPORT peak="<<transport_peak<<std::endl;
 return std::isfinite(rel)&&rel<1e-4&&peak<1e-5&&transport_peak<1e-5?0:1;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
