#pragma once
#include <c-api.h>
#include <openssl/evp.h>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <array>
#include <memory>
#include <cmath>
#include <algorithm>
#include <stdexcept>
namespace sound_gtcrn {
inline constexpr size_t model_hop=256,host_hop=768,delay_samples=5760;
inline bool verified(const std::filesystem::path& p,size_t size,const char* sha){
 std::error_code ec;
 if(!std::filesystem::is_regular_file(p,ec)||std::filesystem::file_size(p,ec)!=size||ec)return false;
 std::ifstream f(p,std::ios::binary);
 std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),EVP_MD_CTX_free);
 if(!f||!ctx||EVP_DigestInit_ex(ctx.get(),EVP_sha256(),nullptr)!=1)return false;
 std::array<char,65536> block{};
 while(f.read(block.data(),block.size())||f.gcount())if(EVP_DigestUpdate(ctx.get(),block.data(),size_t(f.gcount()))!=1)return false;
 unsigned char bytes[EVP_MAX_MD_SIZE];unsigned len=0;
 if(!f.eof()||f.bad()||EVP_DigestFinal_ex(ctx.get(),bytes,&len)!=1||len!=32)return false;
 std::string hex;for(unsigned i=0;i<len;++i){constexpr char digits[]="0123456789abcdef";hex+=digits[bytes[i]>>4];hex+=digits[bytes[i]&15];}
 return hex==sha;
}
class Engine{
 void* library_=nullptr;
 const SherpaOnnxOnlineSpeechDenoiser* handle_=nullptr;
 decltype(&SherpaOnnxGetVersionStr) version_=nullptr;
 decltype(&SherpaOnnxCreateOnlineSpeechDenoiser) create_=nullptr;
 decltype(&SherpaOnnxDestroyOnlineSpeechDenoiser) destroy_=nullptr;
 decltype(&SherpaOnnxOnlineSpeechDenoiserGetSampleRate) rate_=nullptr;
 decltype(&SherpaOnnxOnlineSpeechDenoiserGetFrameShiftInSamples) hop_=nullptr;
 decltype(&SherpaOnnxOnlineSpeechDenoiserRun) run_=nullptr;
 decltype(&SherpaOnnxOnlineSpeechDenoiserReset) reset_=nullptr;
 decltype(&SherpaOnnxDestroyDenoisedAudio) free_=nullptr;
 bool first_=true;
 template<typename T>bool sym(T&fn,const char*n){fn=reinterpret_cast<T>(dlsym(library_,n));return fn!=nullptr;}
public:
 Engine()=default;Engine(const Engine&)=delete;Engine&operator=(const Engine&)=delete;
 ~Engine(){close();}
 void close(){if(handle_){destroy_(handle_);handle_=nullptr;}if(library_){dlclose(library_);library_=nullptr;}first_=true;}
 bool open(const std::filesystem::path& library,const std::filesystem::path& model){
  close();
  if(!library.is_absolute()||!model.is_absolute()||
     !verified(model,535638,"e77603ac0c23dac3227dd2d7135b3a585cbee2679048aecfa886657d3ae1b534")||
     !verified(library,7341329,"b2fe1e36b16102a987f96665fc738e7d1b4a618eddca33f93ddfb2cf0d6f485b")||
     !verified(library.parent_path()/"libsound-zipformer-onnxruntime.so",27038177,"7f58c907f47b427f5c158e80638a0de9c9bcce537f437fb0657165ad69cb0a63"))return false;
  library_=dlopen(library.c_str(),RTLD_NOW|RTLD_LOCAL|RTLD_DEEPBIND|RTLD_NODELETE);
  if(!library_)return false;
  if(!sym(version_,"SherpaOnnxGetVersionStr")||std::string(version_())!="2.0.4"||
     !sym(create_,"SherpaOnnxCreateOnlineSpeechDenoiser")||!sym(destroy_,"SherpaOnnxDestroyOnlineSpeechDenoiser")||
     !sym(rate_,"SherpaOnnxOnlineSpeechDenoiserGetSampleRate")||!sym(hop_,"SherpaOnnxOnlineSpeechDenoiserGetFrameShiftInSamples")||
     !sym(run_,"SherpaOnnxOnlineSpeechDenoiserRun")||!sym(reset_,"SherpaOnnxOnlineSpeechDenoiserReset")||
     !sym(free_,"SherpaOnnxDestroyDenoisedAudio")){close();return false;}
  SherpaOnnxOnlineSpeechDenoiserConfig c{};c.model.gtcrn.model=model.c_str();c.model.provider="cpu";c.model.num_threads=1;
  handle_=create_(&c);
  if(!handle_||rate_(handle_)!=16000||hop_(handle_)!=int(model_hop)){close();return false;}
  return true;
 }
 void reset(){if(!handle_)throw std::runtime_error("GTCRN not loaded");reset_(handle_);first_=true;}
 size_t feed(const float*in,float*out){
  if(!handle_||!in||!out||!std::all_of(in,in+model_hop,[](float x){return std::isfinite(x)&&std::abs(x)<=1;}))throw std::runtime_error("invalid GTCRN input");
  const auto* r=run_(handle_,in,int(model_hop),16000);
  struct Guard{decltype(free_) free;const SherpaOnnxDenoisedAudio*r;~Guard(){if(r)free(r);}} guard{free_,r};
  const size_t expected=first_?0:model_hop;first_=false;
  if(!r){if(expected)throw std::runtime_error("missing GTCRN frame");return 0;}
  if(r->n!=int(expected)||r->sample_rate!=16000||(expected&&!r->samples))throw std::runtime_error("GTCRN output geometry");
  for(size_t i=0;i<expected;++i){if(!std::isfinite(r->samples[i])||std::abs(r->samples[i])>4)throw std::runtime_error("invalid GTCRN PCM");out[i]=std::clamp(r->samples[i],-1.f,1.f);}
  return expected;
 }
};
}
