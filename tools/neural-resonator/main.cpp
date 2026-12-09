#include "framework/neural_resonator.hpp"
#include "framework/live-stem-client.hpp"
#include <onnxruntime_cxx_api.h>
#include <filesystem>
#include <sys/prctl.h>
#include <csignal>
#include <iostream>
using namespace sound_resonator;
class Predictor {
    Ort::Env env_{ORT_LOGGING_LEVEL_WARNING,"sound-resonator"};
    Ort::SessionOptions opts_, decoderOpts_;
    bool profiling_=false;unsigned encoded_=0,decoded_=0;
    Ort::Session enc_{nullptr},dec_{nullptr};
    Ort::MemoryInfo mem_=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    Mask last_{};bool cached_=false;
    std::array<float,1007> features_{};
    static void contract(Ort::Session& s,const char* input,const char* output,const std::vector<int64_t>& in,const std::vector<int64_t>& out){
        Ort::AllocatorWithDefaultOptions a;
        if(s.GetInputCount()!=1||s.GetOutputCount()!=1||std::string(s.GetInputNameAllocated(0,a).get())!=input||std::string(s.GetOutputNameAllocated(0,a).get())!=output)throw std::runtime_error("Unexpected model names");
        auto it=s.GetInputTypeInfo(0),ot=s.GetOutputTypeInfo(0);
        auto i=it.GetTensorTypeAndShapeInfo(),o=ot.GetTensorTypeAndShapeInfo();
        if(i.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT||o.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT||i.GetShape()!=in||o.GetShape()!=out)throw std::runtime_error("Unexpected model shape");
    }
public:
    Predictor(const std::filesystem::path& dir,const std::string& device){
        opts_.SetIntraOpNumThreads(2);opts_.SetInterOpNumThreads(1);
        if(device=="cuda-hybrid"){
            const auto& api=Ort::GetApi();OrtCUDAProviderOptionsV2* raw=nullptr;Ort::ThrowOnError(api.CreateCUDAProviderOptions(&raw));
            struct Guard{OrtCUDAProviderOptionsV2*p;~Guard(){Ort::GetApi().ReleaseCUDAProviderOptions(p);}} guard{raw};
            const char* keys[]={"device_id","cudnn_conv_algo_search"};const char* vals[]={"0","HEURISTIC"};
            Ort::ThrowOnError(api.UpdateCUDAProviderOptions(raw,keys,vals,2));opts_.AppendExecutionProvider_CUDA_V2(*raw);
        }else if(device!="cpu")throw std::runtime_error("Invalid device");
        decoderOpts_=opts_.Clone();
        if(auto* path=std::getenv("SOUND_RESONATOR_PROFILE");path&&*path){
            profiling_=true;opts_.EnableProfiling((std::string(path)+"-encoder").c_str());decoderOpts_.EnableProfiling((std::string(path)+"-decoder").c_str());
        }
        enc_=Ort::Session(env_,(dir/"encoder.onnx").c_str(),opts_);dec_=Ort::Session(env_,(dir/"decoder.onnx").c_str(),decoderOpts_);
        contract(enc_,"shape","features",{1,3,64,64},{1,1000});contract(dec_,"features_material","raw",{1,1007},{1,320});
    }
    Coeffs predict(const Request& r){
        double coverage=0;for(float x:r.shape){if(!std::isfinite(x)||x<0||x>1)throw std::runtime_error("Invalid mask");coverage+=x;}if(coverage<16)throw std::runtime_error("Empty shape");
        for(unsigned i=0;i<7;++i){auto x=r.controls[i];auto lo=i<4?0.f:-.5f,hi=i==2?2.f:i<4?1.f:1.5f;if(!std::isfinite(x)||x<lo||x>hi)throw std::runtime_error("Invalid material/position");}
        if(!cached_||last_!=r.shape){
            std::array<float,3*side*side> image{};for(unsigned i=0;i<3;++i)std::copy(r.shape.begin(),r.shape.end(),image.begin()+i*side*side);
            const int64_t dims[]={1,3,64,64};const char* in="shape",*out="features";
            auto t=Ort::Value::CreateTensor<float>(mem_,image.data(),image.size(),dims,4);
            auto y=enc_.Run(Ort::RunOptions{nullptr},&in,&t,1,&out,1);
            if(y[0].GetTensorTypeAndShapeInfo().GetShape()!=std::vector<int64_t>{1,1000})throw std::runtime_error("Invalid encoder output");
            std::copy_n(y[0].GetTensorData<float>(),1000,features_.begin());last_=r.shape;cached_=true;
            if(profiling_&&++encoded_==2){Ort::AllocatorWithDefaultOptions a;enc_.EndProfilingAllocated(a);}
        }
        std::copy(r.controls.begin(),r.controls.end(),features_.begin()+1000);
        const int64_t dims[]={1,1007};const char* in="features_material",*out="raw";
        auto t=Ort::Value::CreateTensor<float>(mem_,features_.data(),features_.size(),dims,2);
        auto y=dec_.Run(Ort::RunOptions{nullptr},&in,&t,1,&out,1);
        if(y[0].GetTensorTypeAndShapeInfo().GetShape()!=std::vector<int64_t>{1,320})throw std::runtime_error("Invalid decoder output");
        auto result=decode(y[0].GetTensorData<float>());
        if(profiling_&&++decoded_==3){Ort::AllocatorWithDefaultOptions a;dec_.EndProfilingAllocated(a);}
        return result;
    }
};
int main(int argc,char**argv)try{
    if(argc!=5)return 2;
    auto parent=std::stoi(argv[3]);if(parent<=1||prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=parent)return 2;
    std::string path=argv[2];if(path.empty()||path.size()>=sizeof(sockaddr_un{}.sun_path))return 2;
    struct stat dir{};auto slash=path.rfind('/');if(slash==std::string::npos||stat(path.substr(0,slash).c_str(),&dir)||!S_ISDIR(dir.st_mode)||dir.st_uid!=geteuid()||(dir.st_mode&077))return 2;
    Predictor p(argv[1],argv[4]);
    Request warm;warm.shape=rasterize("-.7,-.7;.7,-.7;.7,.7;-.7,.7");warm.controls.fill(.5f);warm.controls[2]=1;p.predict(warm);
    umask(0077);int server=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(server<0)return 3;
    sockaddr_un addr{};addr.sun_family=AF_UNIX;std::memcpy(addr.sun_path,path.c_str(),path.size()+1);
    if(bind(server,reinterpret_cast<sockaddr*>(&addr),sizeof addr)||listen(server,1))return 3;
    std::cout<<"RESONATOR_READY"<<std::endl;
    for(;;){
        int fd=accept4(server,nullptr,nullptr,SOCK_CLOEXEC);if(fd<0){if(errno==EINTR)continue;break;}
        ucred cred{};socklen_t len=sizeof cred;timeval tv{1,0};
        if(!getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&cred,&len)&&cred.uid==geteuid()&&cred.pid==parent&&!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv)&&!setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv)){
            Request req;if(stts::read_fully(fd,&req,sizeof req)&&req.magic==0x4e523031)try{Reply r;r.sequence=req.sequence;r.coeffs=p.predict(req);stts::write_fully(fd,&r,sizeof r);}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;}
        }
        close(fd);
    }close(server);return 0;
}catch(const std::exception& e){std::cerr<<"Neural resonator: "<<e.what()<<std::endl;return 1;}
