// Anira and its inference libraries live in this private process, never OBS.
#include <anira/anira.hpp>
#include "framework/anira_stream.hpp"
#include "framework/live-stem-client.hpp"
#include <sys/prctl.h>
#include <csignal>
#include <iostream>
#include <filesystem>
#include <stdexcept>
using namespace sound_anira;
int main(int argc,char** argv)try{
    if(argc!=7||std::string_view(argv[1])!="--model"||std::string_view(argv[3])!="--socket"||std::string_view(argv[5])!="--parent-pid")return 2;
    auto parent=std::stoi(argv[6]);if(parent<=1||prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=parent)return 2;
    namespace fs=std::filesystem;
    fs::path model=argv[2];std::string path=argv[4],filename=model.string();
    constexpr std::string_view suffix=".model.json";
    if(!model.is_absolute()||!filename.ends_with(suffix)||!fs::is_regular_file(model)||fs::file_size(model)>1048576||path.empty()||path.size()>=sizeof(sockaddr_un{}.sun_path))return 2;
    auto contractPath=filename.substr(0,filename.size()-suffix.size())+".contract.json";
    if(!fs::is_regular_file(contractPath)||fs::file_size(contractPath)>1048576)return 2;
    struct stat dir{};auto slash=path.rfind('/');if(slash==std::string::npos||stat(path.substr(0,slash).c_str(),&dir)||!S_ISDIR(dir.st_mode)||dir.st_uid!=geteuid()||(dir.st_mode&077))return 2;
    auto config=anira::ModelConfig::from_file(model);
    auto contract=anira::ContractHandle::from_file(contractPath);
    // Exactly one explicitly selected engine, no scheduler fallback to a
    // different model/provider. Older manifests without a provider mean CPU.
    if(config.model_count()!=1)throw std::runtime_error("Select exactly one model entry");
    const auto engine=config.model_engine(0).kind;
    const auto provider=config.model_provider(0).kind;
    if(engine!=ANIRA_ENGINE_ONNXRUNTIME&&engine!=ANIRA_ENGINE_LIBTORCH)
        throw std::runtime_error("Only qualified ONNX Runtime and LibTorch engines are supported");
    if(provider!=ANIRA_PROVIDER_NONE&&provider!=ANIRA_PROVIDER_CPU)
        throw std::runtime_error("This qualified local SDK supports CPU only; requested provider rejected");
    config.model_provider(0,ANIRA_PROVIDER_CPU);

    if(config.input_count()<1||config.output_count()<1)throw std::runtime_error("Missing audio streams");
    auto audio_spec=[](const anira::SpecView& spec){
        return spec.role()==ANIRA_ROLE_STREAMED&&spec.dtype()==ANIRA_DTYPE_F32&&
            spec.ndim()==3&&spec.axis(0).tag==ANIRA_AXIS_BATCH&&spec.axis(0).extent==1&&
            spec.axis(1).tag==ANIRA_AXIS_CHANNEL&&spec.axis(1).extent==2&&
            spec.axis(2).tag==ANIRA_AXIS_TIME&&spec.axis(2).extent==frames&&
            spec.window().min==frames&&spec.window().max==frames&&spec.window().overlap==0;
    };
    if(!audio_spec(config.input_spec(0))||!audio_spec(config.output_spec(0)))
        throw std::runtime_error("Expected planar float32 [1,2,256] audio streams");
    // Only slot zero is driven; all other ports must be recurrent state.
    for(unsigned i=1;i<config.input_count();++i)if(config.input_spec(i).role()!=ANIRA_ROLE_STATE)throw std::runtime_error("Unsupported extra input");
    for(unsigned i=1;i<config.output_count();++i)if(config.output_spec(i).role()!=ANIRA_ROLE_STATE)throw std::runtime_error("Unsupported extra output");
    anira::Context context{anira::ContextConfig{}};
    anira::Pipeline pipeline;pipeline.add_inference(config);
    anira::InferenceHandler handler(context,pipeline);
    contract.hard_host_blocks(frames,frames,rate);
    auto report=handler.prepare(contract);
    auto plans=report.plans();
    if(plans.empty()||handler.get_plan()>=plans.size())throw std::runtime_error("No measured inference plan");
    auto selected=plans[handler.get_plan()];
    if(selected.engine!=engine||selected.provider!=ANIRA_PROVIDER_CPU||selected.rt_verdict!=ANIRA_RT_COMFORTABLE||handler.get_latency()!=frames)
        throw std::runtime_error("Requires the selected CPU engine, measured comfortable plan and 256-sample latency");
    umask(0077);int server=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(server<0)return 3;
    sockaddr_un addr{};addr.sun_family=AF_UNIX;std::memcpy(addr.sun_path,path.c_str(),path.size()+1);
    if(bind(server,reinterpret_cast<sockaddr*>(&addr),sizeof addr)||listen(server,1)){close(server);return 3;}
    std::cout<<"ANIRA_READY engine="<<(engine==ANIRA_ENGINE_LIBTORCH?"libtorch":"onnxruntime")<<" provider=cpu latency="<<frames<<std::endl;
    uint32_t expected=1;
    for(;;){
        int fd=accept4(server,nullptr,nullptr,SOCK_CLOEXEC);
        if(fd<0){if(errno==EINTR)continue;break;}
        ucred cred{};socklen_t len=sizeof cred;timeval tv{1,0};
        if(getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&cred,&len)||cred.uid!=geteuid()||cred.pid!=parent||setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv)||setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv)){close(fd);continue;}
        Request req;Reply reply;
        if(!stts::read_fully(fd,&req,sizeof req)||req.tag!=magic||req.sequence!=expected||!finite(req.audio)){close(fd);close(server);return 4;}
        reply.sequence=req.sequence;
        std::array<float*,2> in{req.audio[0].data(),req.audio[1].data()},out{reply.audio[0].data(),reply.audio[1].data()};
        auto x=anira::Tensor::from_host_planar<float>(std::span<float*const>(in),std::array<int64_t,2>{2,frames});
        auto y=anira::Tensor::from_host_planar<float>(std::span<float*const>(out),std::array<int64_t,2>{2,frames});
        size_t delivered=0;
        auto status=handler.process_wait(x,0,y,0,50.0,&delivered);
        if(status!=ANIRA_OK||delivered!=frames||!finite(reply.audio)||!stts::write_fully(fd,&reply,sizeof reply)){close(fd);close(server);return 5;}
        ++expected;close(fd);
    }
    close(server);return 0;
}catch(const std::exception& e){std::cerr<<"Sound Anira: "<<e.what()<<std::endl;return 1;}
