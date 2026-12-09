#include "framework/crepe_pitch.hpp"
#include "framework/live-stem-client.hpp"
#include <onnxruntime_cxx_api.h>
#include <sys/prctl.h>
#include <iostream>
#include <csignal>
#include <cstdlib>
using namespace sound_crepe;
class Engine {
 Ort::Env env_{ORT_LOGGING_LEVEL_WARNING,"sound-crepe"};
 Ort::SessionOptions options_;
 Ort::Session session_{nullptr};
 unsigned profiled_=0;bool profiling_=false;
 Ort::MemoryInfo mem_=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
public:
 Engine(const char* model,bool cuda){
  options_.SetIntraOpNumThreads(2);options_.SetInterOpNumThreads(1);
  if(cuda){
   const auto& api=Ort::GetApi();OrtCUDAProviderOptionsV2* raw=nullptr;Ort::ThrowOnError(api.CreateCUDAProviderOptions(&raw));
   struct Guard{OrtCUDAProviderOptionsV2*p;~Guard(){Ort::GetApi().ReleaseCUDAProviderOptions(p);}} guard{raw};
   const char* keys[]={"device_id","cudnn_conv_algo_search"};const char* vals[]={"0","HEURISTIC"};
   Ort::ThrowOnError(api.UpdateCUDAProviderOptions(raw,keys,vals,2));options_.AppendExecutionProvider_CUDA_V2(*raw);
   std::cerr<<"Explicit hybrid CUDA; CPU graph ops allowed\n";
  }
  if(auto* p=std::getenv("SOUND_CREPE_PROFILE");p&&*p){options_.EnableProfiling(p);profiling_=true;}
  session_=Ort::Session(env_,model,options_);
  Ort::AllocatorWithDefaultOptions a;
  if(session_.GetInputCount()!=1||session_.GetOutputCount()!=1||std::string(session_.GetInputNameAllocated(0,a).get())!="frames"||std::string(session_.GetOutputNameAllocated(0,a).get())!="probabilities")throw std::runtime_error("CREPE tensor names");
  auto i=session_.GetInputTypeInfo(0),o=session_.GetOutputTypeInfo(0);
  auto in=i.GetTensorTypeAndShapeInfo(),out=o.GetTensorTypeAndShapeInfo();
  if(in.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT||out.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT||in.GetShape()!=std::vector<int64_t>{-1,1024}||out.GetShape()!=std::vector<int64_t>{-1,360})throw std::runtime_error("CREPE tensor geometry");
  std::array<float,frame_size> warm{};for(size_t j=0;j<warm.size();++j)warm[j]=std::sin(6.283185307*440*j/16000);predict(warm);
 }
 Pitch predict(std::array<float,frame_size>& frame){
  if(!normalize(frame))return {};
  const int64_t dims[]={1,1024};const char* input="frames",*output="probabilities";
  auto t=Ort::Value::CreateTensor<float>(mem_,frame.data(),frame.size(),dims,2);
  auto result=session_.Run(Ort::RunOptions{nullptr},&input,&t,1,&output,1);
  auto info=result[0].GetTensorTypeAndShapeInfo();
  if(info.GetShape()!=std::vector<int64_t>{1,360})throw std::runtime_error("CREPE output geometry");
  auto pitch=decode(result[0].GetTensorData<float>());
  if(profiling_&&++profiled_==100){Ort::AllocatorWithDefaultOptions a;auto path=session_.EndProfilingAllocated(a);std::cerr<<"CREPE_PROFILE "<<path.get()<<std::endl;profiling_=false;}
  return pitch;
 }
};
int main(int argc,char**argv)try{
 // Managed child only, socket owned by the parent.
 if(argc!=6||std::string(argv[1])!="--model")return 2;
 const auto parent=std::stoi(argv[4]);if(parent<=1||prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=parent)return 2;
 const std::string path=argv[3];if(path.empty()||path.size()>=sizeof(sockaddr_un{}.sun_path))return 2;
 struct stat dir{};auto slash=path.rfind('/');if(slash==std::string::npos||stat(path.substr(0,slash).c_str(),&dir)||!S_ISDIR(dir.st_mode)||dir.st_uid!=geteuid()||(dir.st_mode&077))return 2;
 const std::string device=argv[5];if(device!="cpu"&&device!="cuda-hybrid")return 2;
 const bool cuda=device=="cuda-hybrid";
 Engine engine(argv[2],cuda);
 umask(0077);int server=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(server<0)return 3;
 sockaddr_un addr{};addr.sun_family=AF_UNIX;std::memcpy(addr.sun_path,path.c_str(),path.size()+1);
 if(bind(server,reinterpret_cast<sockaddr*>(&addr),sizeof addr)||listen(server,1))return 3;
 std::cout<<"CREPE_READY pid="<<getpid()<<std::endl;
 for(;;){
  int fd=accept4(server,nullptr,nullptr,SOCK_CLOEXEC);if(fd<0){if(errno==EINTR)continue;break;}
  ucred cred{};socklen_t len=sizeof cred;timeval tv{1,0};
  if(!getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&cred,&len)&&cred.uid==geteuid()&&cred.pid==parent&&!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv)&&!setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv)){
   Request req;if(stts::read_fully(fd,&req,sizeof req)&&req.magic==0x43525031){
    Reply reply;reply.sequence=req.sequence;reply.pitch=engine.predict(req.pcm);stts::write_fully(fd,&reply,sizeof reply);
   }
  }close(fd);
 }close(server);return 0;
}catch(const std::exception& e){std::cerr<<"CREPE "<<e.what()<<std::endl;return 1;}
