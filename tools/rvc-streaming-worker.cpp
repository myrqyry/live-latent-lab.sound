// Experimental fixed-profile native ONNX RVC. Not linked into OBS.
#include "engines/rvc_streaming_onnx.hpp"
#include "framework/rvc_streaming_protocol.hpp"
#include "framework/rvc_timing_trace.hpp"
#include "framework/rvc_native_protocol.hpp"
#include "framework/rvc_streaming_voice_manifest.hpp"
#include "framework/gpu-droop-bus.hpp"
#include <chrono>
#include <openssl/evp.h>
#include <sys/socket.h>
#include <sys/prctl.h>
#include <unistd.h>
#include <signal.h>
#include <dlfcn.h>
#include <fstream>
#include <cerrno>
#include <cstdio>
namespace {
using namespace rvc_stream;
using rvc_native::WorkerExit;
struct WorkerFailure:std::runtime_error{WorkerExit code;WorkerFailure(WorkerExit c,const char*msg):std::runtime_error(msg),code(c){}};
void verify(const std::filesystem::path&p,const char*expected){
    require(std::filesystem::is_regular_file(p),"RVC graph must be a regular file");
    std::ifstream f(p,std::ios::binary);require(bool(f),"Missing RVC graph");std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),EVP_MD_CTX_free);require(ctx&&EVP_DigestInit_ex(ctx.get(),EVP_sha256(),nullptr)==1,"SHA initialization");std::array<char,65536>b{};size_t count=0;while(f){f.read(b.data(),b.size());auto n=f.gcount();if(n>0){count+=size_t(n);require(count<=512ULL*1024*1024&&EVP_DigestUpdate(ctx.get(),b.data(),size_t(n))==1,"RVC graph size/hash");}}unsigned char hash[32];unsigned n=0;require(!f.bad()&&count&&EVP_DigestFinal_ex(ctx.get(),hash,&n)==1&&n==32,"Graph digest");char hex[65]{};for(size_t i=0;i<32;++i)std::snprintf(hex+2*i,3,"%02x",hash[i]);require(std::string(hex)==expected,"Unqualified RVC graph hash");
}
size_t verify_models(const std::filesystem::path&root){
    verify(root/"hubert.onnx","e582dc5cf7feb2fd187f4325703812d36b350df7de83cab16f4d89d1a9a4750c");
#ifdef RVC_FCPE_PITCH
    verify(root/"fcpe.onnx","b7e4f3871b10641869b7ac5a2d56ed94deb37552c0336d77e17ad6e66760adf0");
#else
    verify(root/"rmvpe.onnx","2874a2e62bc56a0262da6fd3d9009df67a882e911c7ef3da4426f1d386888b6e");
#endif
    VoiceManifest voice{"318dec654574b16138de98609d256c1a827d4ad8842ef6a3fdd1893d4cd1c456","e61c19447a1cb1763c6381f7d5250aaba60117a4162a800996659a7899344a5f"};
    const auto manifest=root/"voice.manifest";
    std::error_code ec;auto info=std::filesystem::symlink_status(manifest,ec);
    if(info.type()!=std::filesystem::file_type::not_found){
        require(!ec&&std::filesystem::is_regular_file(info),"Invalid local voice manifest");
        std::ifstream f(manifest,std::ios::binary);std::array<char,256> buf{};
        require(bool(f),"Cannot open voice manifest");f.read(buf.data(),buf.size());
        require(f.eof()&&!f.bad()&&f.gcount()>0,"Invalid voice manifest size");
        voice=parse_voice_manifest(std::string_view(buf.data(),size_t(f.gcount())));
    }
    verify(root/"voice.enc.onnx",voice.encoder.c_str());
    verify(root/"voice.dec.onnx",voice.decoder.c_str());
#ifdef RVC_RETRIEVAL
    const auto retrieval_manifest=root/"retrieval.manifest";
    require(std::filesystem::is_regular_file(std::filesystem::symlink_status(retrieval_manifest)),"Missing regular retrieval manifest");
    std::ifstream rf(retrieval_manifest,std::ios::binary);
    std::array<char,256> rb{};rf.read(rb.data(),rb.size());
    require(rf.eof()&&!rf.bad(),"Invalid retrieval manifest size");
    const std::string prefix="RVS1-RETRIEVAL-V1\n"+voice.encoder+"\n"+voice.decoder+"\n";
    const std::string content(rb.data(),size_t(rf.gcount()));
    require(content.size()==prefix.size()+65&&content.compare(0,prefix.size(),prefix)==0&&content.back()=='\n',"Retrieval voice binding");
    const auto hash=content.substr(prefix.size(),64);
    require(std::all_of(hash.begin(),hash.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}),"Retrieval digest syntax");
    verify(root/"retrieval.index",hash.c_str());
#else
    require(std::filesystem::symlink_status(root/"retrieval.manifest").type()==std::filesystem::file_type::not_found,"Retrieval package requires retrieval helper");
#endif
    return voice.sample_rate;
}
struct Budget{
    void*lib=dlopen("libcudart.so.12",RTLD_NOW|RTLD_LOCAL);int(*mem)(size_t*,size_t*)=nullptr;
    Budget(){try{if(!lib)throw WorkerFailure(WorkerExit::cuda_runtime,"CUDA runtime unavailable");auto set=reinterpret_cast<int(*)(int)>(dlsym(lib,"cudaSetDevice"));mem=reinterpret_cast<int(*)(size_t*,size_t*)>(dlsym(lib,"cudaMemGetInfo"));if(!set||!mem||set(0)!=0)throw WorkerFailure(WorkerExit::cuda_runtime,"CUDA device unavailable");check(4000);}catch(...){if(lib)dlclose(lib);throw;}}
    ~Budget(){dlclose(lib);}void check(size_t mib){size_t f=0,t=0;if(mem(&f,&t)!=0)throw WorkerFailure(WorkerExit::cuda_runtime,"CUDA memory query failed");if(f<mib*1024*1024)throw WorkerFailure(WorkerExit::gpu_headroom,"CUDA headroom unavailable");}
};
bool transfer(void*p,size_t n,bool write){auto*b=static_cast<char*>(p);while(n){auto r=write?send(0,b,n,MSG_NOSIGNAL):recv(0,b,n,0);if(r<0&&errno==EINTR)continue;if(r<=0)return false;b+=r;n-=size_t(r);}return true;}
}
int main(int argc,char**argv){using namespace rvc_stream;
    // Explicit offline integrity check; does not load ORT or initialize CUDA.
    if(argc==3&&(std::string_view(argv[1])=="--verify-package"
#ifdef RVC_RETRIEVAL
                 ||std::string_view(argv[1])=="--verify-retrieval-package"
#endif
                 )){
        try{verify_models(argv[2]);
#ifdef RVC_RETRIEVAL
            Retrieval index(std::filesystem::path(argv[2])/"retrieval.index");
            std::fprintf(stderr,"RVC_RETRIEVAL_STORAGE %s vector_bytes=%zu\n",index.is_compact()?"fp16-lossless":"fp32",index.vector_bytes());
#endif
            std::puts("RVC_PACKAGE_VERIFIED");return 0;}
        catch(const std::exception&e){std::fprintf(stderr,"RVC package: %s\n",e.what());return static_cast<int>(WorkerExit::model_initialization);}
    }
    if(argc<2||argc>3)return 2;
    auto parent=getppid();if(parent<=1||prctl(PR_SET_PDEATHSIG,SIGKILL)||getppid()!=parent)return 3;
    WorkerExit phase=WorkerExit::model_initialization;
    try{int type=0;socklen_t n=sizeof(type);require(getsockopt(0,SOL_SOCKET,SO_TYPE,&type,&n)==0&&type==SOCK_STREAM,"Expected private socket");const auto rate=verify_models(argv[1]);Budget budget;std::string profile=argc==3?argv[2]:"";Engine engine(argv[1],profile,rate);phase=WorkerExit::inference;std::array<float,pcm_in> pcm{};uint32_t last=0;
        TimingTrace timing(std::getenv("SOUND_RVC_TIMING_TRACE_DIR"),TimingTrace::Role::child,getpid());
        // Opt-in droop governor: bus pressure + local hop utilization
        // shed retrieval/pitch tiers before the deadline cliff. The
        // worker has no wet-slack view (that lives in the filter), so
        // slack is proxied by utilization against the 100 ms pressure
        // budget; publishing lets peers (Sight/DAC44) shed too.
        const bool droop=[]{const char*v=std::getenv("LLL_GPU_DROOP");return v&&std::string_view(v)=="1";}();
        lll_gpu_droop::DroopBus bus;TierGovernor governor;double hop_ewma_ms=0;
        if(droop&&bus.open())std::fprintf(stderr,"RVC_DROOP enabled\n");
        StageTiming stages(std::getenv("SOUND_RVC_STAGE_TRACE_DIR"));
        for(;;){Request r{};if(!transfer(&r,sizeof r,false))break;if(!valid(r,last))return 4;last=r.sequence;std::vector<float> out;volatile TimingTrace::Row* row=nullptr;if(r.command==uint32_t(Command::retrieval_controls_v1)){
#ifdef RVC_RETRIEVAL
            engine.set_retrieval_controls(decode_controls(r.semitones));
#else
            return 4;
#endif
         }else if(r.command==uint32_t(Command::reset)){engine.reset();governor.reset();engine.set_droop_tier(2);hop_ewma_ms=0;}else{
            if(timing.enabled())row=timing.begin(last,TimingTrace::now());
            if(!transfer(pcm.data(),sizeof pcm,false))return 4;
            if(row)TimingTrace::mark(row,1,TimingTrace::now());
            budget.check(1024);
            if(row)TimingTrace::mark(row,2,TimingTrace::now());
            const auto cpu_start=row?TimingTrace::thread_cpu():0;
            const auto hop_start=std::chrono::steady_clock::now();
            if(droop){
                const double slack=hop_ewma_ms>0?std::clamp(1.0-hop_ewma_ms/100.0,0.0,1.0):1.0;
                const int tier=governor.update(bus.read(),slack);
                if(tier!=engine.droop_tier()){engine.set_droop_tier(tier);std::fprintf(stderr,"RVC_DROOP tier=%d bus=%.2f ewma_ms=%.1f\n",tier,bus.read(),hop_ewma_ms);}
            }
            out=engine.run(pcm.data(),r.semitones,stages.enabled()?stages.begin(last):nullptr);
            if(droop){
                const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-hop_start).count();
                hop_ewma_ms=hop_ewma_ms>0?0.7*hop_ewma_ms+0.3*ms:ms;
                bus.publish(lll_gpu_droop::pressure_for_utilization(ms/100.0));
            }
            if(row){TimingTrace::mark(row,3,TimingTrace::now());if(cpu_start){auto cpu_end=TimingTrace::thread_cpu();if(cpu_end>=cpu_start)TimingTrace::cpu(row,cpu_end-cpu_start);}}
            budget.check(1024);
        }
        Reply reply{magic,last,0,uint32_t(out.size())};
        if(!transfer(&reply,sizeof reply,true))break;
        if(row)TimingTrace::mark(row,4,TimingTrace::now());
        if(!out.empty()&&!transfer(out.data(),out.size()*sizeof(float),true))break;
        if(row)TimingTrace::mark(row,5,TimingTrace::now());
        }
        if(!profile.empty())engine.finish_profiles();
        return 0;
    }catch(const WorkerFailure&e){std::fprintf(stderr,"RVC streaming worker: %s\n",e.what());return static_cast<int>(e.code);}
    catch(const std::exception&e){std::fprintf(stderr,"RVC streaming worker: %s\n",e.what());return static_cast<int>(phase);}
}
