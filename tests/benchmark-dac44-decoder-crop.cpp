#include "engines/dac44_onnx.hpp"
#include "framework/dac44_live_protocol.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
using namespace sound_dac44;
using Clock=std::chrono::steady_clock;
constexpr size_t crop_begin=live_context-radius,crop_end=live_context+live_hop+live_overlap+radius;
static_assert(crop_begin==6128&&crop_end==12304);
int main(int argc,char**argv){
 if(argc!=4)return 2;
 try{
  std::ifstream f(argv[3],std::ios::binary|std::ios::ate);auto n=f.tellg();require(n>0&&n%4==0,"fixture");
  Vec speech(size_t(n)/4);f.seekg(0);require(bool(f.read(reinterpret_cast<char*>(speech.data()),n)),"fixture read");
  std::vector<Latent> latents;
  std::vector<Vec> captures;
  {
   Codec codec(argv[1],4,Provider::Cuda);LiveWindow window;LiveEdit edit;
   size_t cursor=0;std::array<float,max_output> out{};
   for(unsigned i=0;i<16;++i){
    Vec in(window.needed());for(auto&v:in)v=speech[cursor++%speech.size()];
    const auto& pcm=window.push(in.data(),in.data(),in.size());
    const float quality=i<8?9.f:2.5f;
    auto z=codec.latent(codec.encode(Vec(pcm.begin(),pcm.end())),quality);
    edit.apply(z,{uint32_t(quality*100),i>=8?1u:0u,4,i>=12?100u:50u},int64_t(i)*8-12);
    auto decoded=codec.decode(z,live_window);
    window.render(decoded.data(),decoded.size(),out.data(),out.size());
    latents.push_back(std::move(z));captures.push_back(std::move(in));
   }
  }
  size_t identical=0,total=0;
  for(size_t j=1;j<latents.size();++j)for(size_t d=0;d<latent_dim;++d)for(size_t i=0;i<28;++i){
   ++total;if(latents[j-1].values[d*36+i+8]==latents[j].values[d*36+i])++identical;
  }
  std::cout<<"OVERLAP_LATENT_VALUES "<<identical<<" "<<total<<"\n";
  Ort::Env env(ORT_LOGGING_LEVEL_WARNING,"dac44-crop");
  Ort::SessionOptions opts;opts.SetIntraOpNumThreads(4);opts.SetInterOpNumThreads(1);opts.SetGraphOptimizationLevel(ORT_ENABLE_EXTENDED);
  const auto&api=Ort::GetApi();OrtCUDAProviderOptionsV2* raw=nullptr;
  Ort::ThrowOnError(api.CreateCUDAProviderOptions(&raw));
  struct Guard{OrtCUDAProviderOptionsV2*p;~Guard(){Ort::GetApi().ReleaseCUDAProviderOptions(p);}} guard{raw};
  const char*keys[]={"device_id","cudnn_conv_algo_search","use_tf32","gpu_mem_limit"};
  const char*vals[]={"0","HEURISTIC","0","2147483648"};
  Ort::ThrowOnError(api.UpdateCUDAProviderOptions(raw,keys,vals,4));opts.AppendExecutionProvider_CUDA_V2(*raw);
  Ort::Session full(env,(std::filesystem::path(argv[1])/"split-v1/latent_decoder.onnx").c_str(),opts),crop(env,argv[2],opts);
  auto mem=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
  const int64_t dims[]={1,1024,36};const char*input="/Add_8_output_0",*output="audio_values";
  auto decode=[&](Ort::Session& s,Latent& z,size_t size){
   auto v=Ort::Value::CreateTensor<float>(mem,z.values.data(),z.values.size(),dims,3);
   auto out=s.Run(Ort::RunOptions{nullptr},&input,&v,1,&output,1);
   auto info=out[0].GetTensorTypeAndShapeInfo();require(info.GetShape()==std::vector<int64_t>({1,1,int64_t(size)}),"output shape");
   const auto*p=out[0].GetTensorData<float>();Vec result(p,p+size);finite(result);return result;
  };
  for(int i=0;i<4;++i){decode(full,latents[i],live_window);decode(crop,latents[i],crop_end-crop_begin);}
  std::vector<double> times[2];double max_raw=0,max_render=0,sum_sq=0,signal=0;size_t differing=0,render_count=0;
  for(unsigned round=0;round<4;++round){
   LiveWindow windows[2];
   std::array<float,max_output> rendered[2]{};
   for(size_t i=0;i<latents.size();++i){
    Vec results[2];
    for(unsigned k=0;k<2;++k){
     const bool c=(k+round)%2;const auto t=Clock::now();
     results[c]=decode(c?crop:full,latents[i],c?crop_end-crop_begin:live_window);
     times[c].push_back(std::chrono::duration<double,std::milli>(Clock::now()-t).count());
    }
    for(size_t j=0;j<results[1].size();++j){
     double a=results[0][crop_begin+j],b=results[1][j];max_raw=std::max(max_raw,std::abs(a-b));differing+=(a!=b);
    }
    Vec padded(live_window);std::copy(results[1].begin(),results[1].end(),padded.begin()+crop_begin);
    auto& capture=captures[i];
    size_t count=0;
    for(unsigned c=0;c<2;++c){
     windows[c].push(capture.data(),capture.data(),capture.size());
     auto& decoded=c?padded:results[0];
     for(auto&v:decoded)v=std::clamp(v,-1.f,1.f);
     const size_t got=windows[c].render(decoded.data(),decoded.size(),rendered[c].data(),rendered[c].size());
     if(c)require(got==count,"render count");else count=got;
    }
    for(size_t j=0;j<count;++j){
     const double a=rendered[0][j],b=rendered[1][j],diff=a-b;max_render=std::max(max_render,std::abs(diff));sum_sq+=diff*diff;signal+=a*a;++render_count;
    }
   }
  }
  auto report=[](std::vector<double>& t){std::sort(t.begin(),t.end());std::cout<<t[t.size()/2]<<" "<<t[size_t(std::ceil(.95*t.size()))-1]<<" "<<t.back();};
  std::cout<<std::setprecision(9)<<"FULL_MS ";report(times[0]);std::cout<<"\nCROP_MS ";report(times[1]);
  std::cout<<"\nRAW_MAX "<<max_raw<<" RAW_DIFFERING "<<differing<<" RENDER_MAX "<<max_render<<" RENDER_RMS "<<std::sqrt(sum_sq/render_count)<<" SNR_DB "<<(sum_sq?10*std::log10(signal/sum_sq):INFINITY)<<" RENDER_SAMPLES "<<render_count<<"\n";
  require(max_render<1e-4&&max_raw<1e-4,"numeric tolerance exceeded");
  std::cout<<"DAC44_DECODER_CROP_RESEARCH_PASS\n";return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}
