#include "engines/dac44_onnx.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <random>
using namespace sound_dac44;
using Clock=std::chrono::steady_clock;
int main(int argc,char**argv){
 if(argc!=4)return 2;
 try{
  std::ifstream f(argv[3],std::ios::binary|std::ios::ate);auto n=f.tellg();
  require(n>0&&n%4==0,"fixture");Vec speech(size_t(n)/4);f.seekg(0);
  require(bool(f.read(reinterpret_cast<char*>(speech.data()),n)),"fixture read");
  std::vector<Vec> windows;std::mt19937 rng(42);std::uniform_real_distribution<float> noise(-.9f,.9f);
  for(int kind=0;kind<6;++kind){
   LiveWindow w;std::array<float,max_output> rendered{};Vec dummy(live_window);
   size_t cursor=0;
   for(int i=0;i<12;++i){
    Vec in(w.needed());
    for(float&v:in){double t=double(cursor)/48000;
      switch(kind){case 0:v=speech[cursor%speech.size()];break;case 1:v=0;break;
      case 2:v=cursor%997==0?.95f:0;break;case 3:v=.5f*std::sin(6.283185307*440*t);break;
      case 4:v=noise(rng);break;default:v=.6f*std::sin(6.283185307*(40*t+1800*t*t));break;}
      ++cursor;}
    const auto&pcm=w.push(in.data(),in.data(),in.size());windows.emplace_back(pcm.begin(),pcm.end());
    w.render(dummy.data(),dummy.size(),rendered.data(),rendered.size());
   }
  }
  Ort::Env env(ORT_LOGGING_LEVEL_WARNING,"dac44-static-encoder");
  Ort::SessionOptions opts;opts.SetIntraOpNumThreads(4);opts.SetInterOpNumThreads(1);opts.SetGraphOptimizationLevel(ORT_ENABLE_EXTENDED);
  const auto&api=Ort::GetApi();OrtCUDAProviderOptionsV2* raw=nullptr;Ort::ThrowOnError(api.CreateCUDAProviderOptions(&raw));
  struct Guard{OrtCUDAProviderOptionsV2*p;~Guard(){Ort::GetApi().ReleaseCUDAProviderOptions(p);}} guard{raw};
  const char*keys[]={"device_id","cudnn_conv_algo_search","use_tf32","gpu_mem_limit"};
  const char*vals[]={"0","HEURISTIC","0","2147483648"};
  Ort::ThrowOnError(api.UpdateCUDAProviderOptions(raw,keys,vals,4));opts.AppendExecutionProvider_CUDA_V2(*raw);
  Ort::Session dynamic(env,argv[1],opts),fixed(env,argv[2],opts);
  auto mem=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
  const int64_t dims[]={1,1,live_window};const char* input="input_values",*output="audio_codes";
  auto encode=[&](Ort::Session&s,Vec& pcm){
   auto in=Ort::Value::CreateTensor<float>(mem,pcm.data(),pcm.size(),dims,3);
   auto out=s.Run(Ort::RunOptions{nullptr},&input,&in,1,&output,1);
   auto info=out[0].GetTensorTypeAndShapeInfo();require(info.GetElementType()==ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64&&info.GetShape()==std::vector<int64_t>({1,9,36}),"geometry");
   const auto*p=out[0].GetTensorData<int64_t>();Codes c{36,{p,p+324}};validate(c);return c.values;
  };
  for(int i=0;i<4;++i){encode(dynamic,windows[i]);encode(fixed,windows[i]);}
  std::vector<double> times[2];size_t mismatch=0,total=0;
  std::vector<std::vector<int64_t>> originals;
  for(int round=0;round<2;++round)for(auto& pcm:windows){
   std::vector<int64_t> codes[2];
   for(int k=0;k<2;++k){int mode=(round+k)%2;auto t=Clock::now();codes[mode]=encode(mode?fixed:dynamic,pcm);
    times[mode].push_back(std::chrono::duration<double,std::milli>(Clock::now()-t).count());}
   for(size_t j=0;j<codes[0].size();++j){++total;mismatch+=codes[0][j]!=codes[1][j];}
   if(round==0)originals.push_back(std::move(codes[0]));
  }
  size_t identical_pcm_pairs=0,interior_equal=0,interior_total=0,all_equal=0,all_total=0;
  for(size_t i=1;i<windows.size();++i){
   if(i%12==0)continue; // independent fixture epochs
   if(!std::equal(windows[i-1].begin()+live_hop,windows[i-1].end(),windows[i].begin()))continue;
   ++identical_pcm_pairs;
   for(size_t b=0;b<books;++b)for(size_t j=0;j<28;++j){
    const bool same=originals[i-1][b*36+j+8]==originals[i][b*36+j];
    ++all_total;all_equal+=same;
    if(j>=8&&j<=19){++interior_total;interior_equal+=same;}
   }
  }
  std::cout<<"SHIFTED_PCM_PAIRS "<<identical_pcm_pairs<<" INTERIOR_CODES "<<interior_equal<<"/"<<interior_total<<" ALL_OVERLAP_CODES "<<all_equal<<"/"<<all_total<<"\n";
  std::cout<<std::setprecision(8);
  for(int i=0;i<2;++i){auto&v=times[i];std::sort(v.begin(),v.end());std::cout<<(i?"FIXED_MS ":"DYNAMIC_MS ")<<v[v.size()/2]<<" "<<v[size_t(std::ceil(.95*v.size()))-1]<<" "<<v.back()<<"\n";}
  std::cout<<"CODE_MISMATCH "<<mismatch<<" TOTAL "<<total<<" WINDOWS "<<windows.size()<<"\n";
  require(!mismatch,"categorical parity failed");std::cout<<"STATIC_ENCODER_PASS\n";return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}
