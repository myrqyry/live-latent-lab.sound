#include "engines/dac44_onnx.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <random>
#include <cstring>
using namespace sound_dac44;
using Clock=std::chrono::steady_clock;
int main(int argc,char**argv){
 if(argc!=5&&argc!=7)return 2;
 try{
  const unsigned count=argc==7?std::stoul(argv[5]):12,rounds=argc==7?std::stoul(argv[6]):4;
  require(count>=12&&count<=150&&rounds>=1&&rounds<=4,"bounded trial size");
  std::ifstream f(argv[4],std::ios::binary|std::ios::ate);auto n=f.tellg();
  require(n>0&&n%4==0,"fixture");Vec speech(size_t(n)/4);f.seekg(0);
  require(bool(f.read(reinterpret_cast<char*>(speech.data()),n)),"fixture read");
  std::vector<Vec> windows;std::mt19937 rng(42);std::uniform_real_distribution<float> noise(-.9f,.9f);
  for(int kind=0;kind<6;++kind){
   LiveWindow w;std::array<float,max_output> rendered{};Vec dummy(live_window);
   size_t cursor=0;
   for(unsigned i=0;i<count;++i){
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

  Ort::Session dynamic(env,argv[1],opts),seed(env,argv[2],opts),partial(env,argv[3],opts);
  auto mem=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
  const int64_t dims[]={1,1,live_window},fdims[]={1,512,288};
  const char* inputs[]={"input_values","previous_features"};
  const char* outputs[]={"audio_codes","/encoder/block.3/res_unit1/snake1/Reshape_output_0"};
  auto encode=[&](Ort::Session&s,const Vec& pcm,Vec*cache,bool reuse){
   std::vector<Ort::Value> in;
   in.emplace_back(Ort::Value::CreateTensor<float>(mem,const_cast<float*>(pcm.data()),pcm.size(),dims,3));
   if(reuse){
    require(cache&&cache->size()==512*288,"cache geometry");
    in.emplace_back(Ort::Value::CreateTensor<float>(mem,cache->data(),cache->size(),fdims,3));
   }
   auto out=s.Run(Ort::RunOptions{nullptr},inputs,in.data(),in.size(),outputs,cache?2:1);
   auto info=out[0].GetTensorTypeAndShapeInfo();require(info.GetElementType()==ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64&&info.GetShape()==std::vector<int64_t>({1,9,36}),"code geometry");
   const auto*p=out[0].GetTensorData<int64_t>();Codes c{36,{p,p+324}};validate(c);
   if(cache){
    auto info=out[1].GetTensorTypeAndShapeInfo();
    require(info.GetElementType()==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT&&info.GetShape()==std::vector<int64_t>({1,512,288}),"feature geometry");
    const auto*p=out[1].GetTensorData<float>();Vec next(p,p+512*288);finite(next);cache->swap(next);
   }
   return c.values;
  };
  auto can_reuse=[](const Vec& before,const Vec& now){
   return before.size()==live_window&&now.size()==live_window&&
    std::memcmp(before.data()+live_hop,now.data(),(live_window-live_hop)*sizeof(float))==0;
  };
  Vec cache,previous;
  for(int i=0;i<4;++i){encode(dynamic,windows[i],nullptr,false);encode(i?partial:seed,windows[i],&cache,i!=0);}
  std::vector<double> full_times,partial_times,seed_times;
  size_t mismatch=0,total=0,reused=0,seeded=0,seed_mismatch=0;
  std::array<size_t,6> kind_mismatch{};
  if(count>12){auto& v=windows[count/2][5000];v=v==0?.125f:0;}
  size_t invalidations=0;
  for(unsigned round=0;round<rounds;++round){
   cache.clear();previous.clear();
   for(size_t i=0;i<windows.size();++i){
    auto& pcm=windows[i];bool reuse=false;
    std::vector<int64_t> codes[2];double full_ms=0;
    for(int k=0;k<2;++k){int mode=(round+k)%2;auto t=Clock::now();
     if(mode){reuse=i%count!=0&&can_reuse(previous,pcm)&&!cache.empty();if(i%count&&!reuse)++invalidations;codes[1]=encode(reuse?partial:seed,pcm,&cache,reuse);previous=pcm;}
     else codes[0]=encode(dynamic,pcm,nullptr,false);
     double ms=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
     if(mode)(reuse?partial_times:seed_times).push_back(ms);else full_ms=ms;
    }
    if(reuse){++reused;full_times.push_back(full_ms);}else ++seeded;
    for(size_t j=0;j<codes[0].size();++j){++total;const bool diff=codes[0][j]!=codes[1][j];mismatch+=diff;kind_mismatch[i/count]+=diff;if(!reuse)seed_mismatch+=diff;}
   }
  }
  Vec changed=windows[1];changed[100]=changed[100]==0?.125f:0;
  require(can_reuse(windows[0],windows[1])&&!can_reuse(windows[0],changed),"overlap guard");
  auto report=[](const char*name,std::vector<double>&v){std::sort(v.begin(),v.end());std::cout<<name<<" "<<v.size()<<" "<<v[v.size()/2]<<" "<<v[size_t(std::ceil(.95*v.size()))-1]<<" "<<v.back()<<"\n";};
  std::cout<<std::setprecision(9);
  report("FULL_MS",full_times);report("PARTIAL_MS",partial_times);report("SEED_MS",seed_times);
  std::cout<<"REUSE "<<reused<<" SEED "<<seeded<<" CODE_MISMATCH "<<mismatch<<" TOTAL "<<total<<" SEED_MISMATCH "<<seed_mismatch<<"\n";
  std::cout<<"MISMATCH_BY_FIXTURE";for(auto x:kind_mismatch)std::cout<<" "<<x;std::cout<<"\n";
  std::cout<<"INVALIDATIONS "<<invalidations<<" WINDOWS_PER_FIXTURE "<<count<<" ROUNDS "<<rounds<<"\n";
  require(count==12||invalidations>=2*rounds,"invalidation not exercised");
  require(!mismatch,"categorical parity failed");std::cout<<"PARTIAL_ENCODER_PASS\n";return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}
