#include "basic_pitch.hpp"
#include <onnxruntime_cxx_api.h>
#include <array>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
using namespace Bpvp;
namespace {
constexpr size_t maxSamples=600*modelSampleRate;
std::vector<float> read_audio(const char* path){
 std::ifstream f(path,std::ios::binary|std::ios::ate);
 if(!f||f.tellg()<=0||f.tellg()%4||f.tellg()>std::streamoff(maxSamples*4))throw std::runtime_error("expected mono 22050 Hz float32 PCM, 0–600 seconds");
 std::vector<float> pcm(size_t(f.tellg())/4);f.seekg(0);
 if(!f.read(reinterpret_cast<char*>(pcm.data()),pcm.size()*4))throw std::runtime_error("audio read failed");
 for(auto x:pcm)if(!std::isfinite(x)||std::abs(x)>16)throw std::runtime_error("invalid audio samples");
 return pcm;
}
void exclusive_write(const char* path,const std::string& data){
 int fd=::open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
 if(fd<0)throw std::runtime_error("output must be a new file");
 size_t done=0;
 while(done<data.size()){
  auto n=::write(fd,data.data()+done,data.size()-done);
  if(n<0&&errno==EINTR)continue;
  if(n<=0)break;done+=size_t(n);
 }
 const bool success=::close(fd)==0&&done==data.size();
 if(!success){::unlink(path);throw std::runtime_error("MIDI write failed");}
}
void append(Matrix& m,const Ort::Value& v,size_t keep){
 auto info=v.GetTensorTypeAndShapeInfo();
 if(info.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT||info.GetShape()!=std::vector<int64_t>{1,172,88})throw std::runtime_error("unexpected Basic Pitch output shape");
 auto* ptr=v.GetTensorData<float>()+modelNumOverlappingFrames/2*modelNumNotes;
 for(size_t j=0;j<keep;++j){
  std::array<float,modelNumNotes> frame;
  for(size_t k=0;k<frame.size();++k){
   const float x=*ptr++;
   if(!std::isfinite(x)||x<-.001f||x>1.001f)throw std::runtime_error("invalid activation");
   frame[k]=std::clamp(x,0.f,1.f);
  }
  m.push_back(frame);
 }
}
}
int main(int argc,char** argv)try{
 if(argc!=5&&argc!=8){
  std::cerr<<"Usage: sound-basic-pitch MODEL.onnx MONO_22050.f32 NEW.mid --cpu|--cuda|--cuda-hybrid [FRAME_THRESHOLD ONSET_THRESHOLD MIN_NOTE_MS]\n";return 2;
 }
 const std::string device=argv[4];if(device!="--cpu"&&device!="--cuda"&&device!="--cuda-hybrid")throw std::runtime_error("choose --cpu, --cuda (strict), or --cuda-hybrid explicitly");
 float frame=.3f,onset=.5f;double minMs=128;
 if(argc==8){
  auto parse=[](const char* s){size_t n=0;double v=std::stod(s,&n);if(n!=std::strlen(s)||!std::isfinite(v))throw std::runtime_error("invalid threshold");return v;};
  frame=parse(argv[5]);onset=parse(argv[6]);minMs=parse(argv[7]);
  if(frame<.05||frame>.95||onset<.05||onset>.95||minMs<0||minMs>1000)throw std::runtime_error("threshold out of range");
 }
 auto pcm=read_audio(argv[2]);double duration=double(pcm.size())/modelSampleRate;
 Ort::Env env(ORT_LOGGING_LEVEL_WARNING,"sound-basic-pitch");Ort::SessionOptions opts;
 opts.SetIntraOpNumThreads(2);opts.SetInterOpNumThreads(1);
 if(device!="--cpu"){
  const auto& api=Ort::GetApi();OrtCUDAProviderOptionsV2* raw=nullptr;Ort::ThrowOnError(api.CreateCUDAProviderOptions(&raw));
  struct Guard{OrtCUDAProviderOptionsV2*p;~Guard(){Ort::GetApi().ReleaseCUDAProviderOptions(p);}} guard{raw};
  const char* keys[]={"device_id","cudnn_conv_algo_search","arena_extend_strategy"};const char* values[]={"0","HEURISTIC","kSameAsRequested"};
  Ort::ThrowOnError(api.UpdateCUDAProviderOptions(raw,keys,values,3));opts.AppendExecutionProvider_CUDA_V2(*raw);
  if(device=="--cuda")opts.AddConfigEntry("session.disable_cpu_ep_fallback","1");
  else std::cerr<<"Explicit hybrid mode: unsupported graph nodes may run on CPU.\n";
 }
 const char* profile=std::getenv("SOUND_BASIC_PITCH_PROFILE");
 if(profile&&*profile)opts.EnableProfiling(profile);
 Ort::Session session(env,argv[1],opts);
 Ort::AllocatorWithDefaultOptions allocator;
 const char* input="serving_default_input_2:0";
 const char* outputs[]={"StatefulPartitionedCall:1","StatefulPartitionedCall:2"};
 if(session.GetInputCount()!=1||session.GetOutputCount()!=3||std::string(session.GetInputNameAllocated(0,allocator).get())!=input)throw std::runtime_error("incompatible Basic Pitch model");
 auto info=session.GetInputTypeInfo(0);auto tensor=info.GetTensorTypeAndShapeInfo();
 if(tensor.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT||tensor.GetShape()!=std::vector<int64_t>{-1,43844,1})throw std::runtime_error("incompatible input tensor");
 Ort::MemoryInfo mem=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
 const std::array<int64_t,3> dims{1,43844,1};std::array<float,modelBlockSize> audio{};
 Matrix frames,onsets;
 size_t windows=0;auto begin=std::chrono::steady_clock::now();
 for(size_t pos=0;pos<pcm.size();pos+=modelBlockHop){
  std::fill(audio.begin(),audio.end(),0.f);
  const int64_t start=int64_t(pos)-int64_t(modelBlockPadding/2);
  for(size_t j=0;j<audio.size();++j){auto ix=start+int64_t(j);if(ix>=0&&size_t(ix)<pcm.size())audio[j]=pcm[size_t(ix)];}
  auto value=Ort::Value::CreateTensor<float>(mem,audio.data(),audio.size(),dims.data(),dims.size());
  auto result=session.Run(Ort::RunOptions{nullptr},&input,&value,1,outputs,2);
  size_t keep=0;while(keep<modelNumValidFrames&&frameToSeconds(frames.size()+keep)<duration)++keep;
  append(frames,result[0],keep);append(onsets,result[1],keep);++windows;
 }
 if(profile&&*profile){auto path=session.EndProfilingAllocated(allocator);std::cerr<<"PROFILE "<<path.get()<<"\n";}
 auto notes=flatten(getNotes(frames,onsets,true,88,frame,onset,minMs/1000,11),duration);
 exclusive_write(argv[3],midi_file(notes));
 const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
 std::cout<<"BASIC_PITCH_OK device="<<device<<" duration="<<duration<<" windows="<<windows<<" notes="<<notes.size()<<" seconds="<<elapsed<<"\n";
 for(auto n:notes)std::cout<<"NOTE "<<n.midi<<" "<<n.start<<" "<<n.end<<" "<<n.velocity<<"\n";
 return 0;
}catch(const std::exception& e){std::cerr<<"Basic Pitch: "<<e.what()<<"\n";return 1;}
