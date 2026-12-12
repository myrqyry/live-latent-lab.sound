// SPDX-License-Identifier: GPL-3.0-or-later
// Private socket-based STT qualification. No microphone or network listener.
#include <moshi/moshi.h>
#include "framework/gpu-init-admission.hpp"
#include <array>
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include "verified-artifact.hpp"
#include "pair-lease.hpp"
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/socket.h>
#include <unistd.h>
namespace {
constexpr size_t frame_size=1920, max_frames=375;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
bool read_exact(int fd,void* data,size_t size){
    auto* p=static_cast<unsigned char*>(data);
    while(size){auto n=recv(fd,p,size,0);if(n<0&&errno==EINTR)continue;if(n<=0)return false;p+=n;size-=n;}return true;
}
void write_exact(int fd,const void* data,size_t size){
    auto* p=static_cast<const unsigned char*>(data);
    while(size){auto n=send(fd,p,size,MSG_NOSIGNAL);if(n<0&&errno==EINTR)continue;require(n>0,"parent disconnected");p+=n;size-=n;}
}
void packet(int fd,const std::string& text){
    require(text.size()<=8192,"transcript limit");
    auto n=uint32_t(text.size());std::array<unsigned char,4> h{};
    for(int i=0;i<4;++i)h[i]=static_cast<unsigned char>(n>>(8*i));
    write_exact(fd,h.data(),h.size());write_exact(fd,text.data(),text.size());
}
struct BackendDeleter{void operator()(ggml_backend* p)const{if(p)ggml_backend_free(p);}};
}
int main(int argc,char** argv){
    try{
        require(argc>=4,"usage: moshi-stt-resident SOCKET_FD RELEASE_DIR MODEL_ROOT [--q4-qualification PATH] [--cpu-qualification [4|8]]");
        bool cpu_qualification=false,q4_qualification=false;
        int cpu_threads=4,pair_fd=-1;
        bool paired=false;
        std::filesystem::path q4_path;
        for(int i=4;i<argc;++i){
            std::string arg=argv[i];
            if(arg=="--q4-qualification"&&!q4_qualification&&i+1<argc){
                q4_qualification=true;q4_path=std::filesystem::canonical(argv[++i]);
            }else if(arg=="--pair-pressure-fd"&&!paired&&i+1<argc){
                paired=true;pair_fd=std::stoi(argv[++i]);
            }else if(arg=="--cpu-qualification"&&!cpu_qualification){
                cpu_qualification=true;
                if(i+1<argc&&(std::string(argv[i+1])=="4"||std::string(argv[i+1])=="8"))cpu_threads=std::stoi(argv[++i]);
            }else require(false,"unqualified STT argument");
        }
        require(!paired||(q4_qualification&&!cpu_qualification),"pair requires explicit CUDA Q4 qualification");
        const int fd=std::stoi(argv[1]);int type=0;socklen_t len=sizeof(type);
        require(getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&len)==0&&type==SOCK_STREAM,"invalid socket");
        timeval idle{30,0},send_timeout{5,0};
        require(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&idle,sizeof(idle))==0&&setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&send_timeout,sizeof(send_timeout))==0,"socket timeout");
        const auto runtime=std::filesystem::canonical(argv[2]),root=std::filesystem::canonical(argv[3]);
        const auto model=root/"Codes4Fun/stt-1b-en_fr-GGUF",common=root/"Codes4Fun/moshi-common";
        const auto config_path=model/"config.json",weights=model/"model.gguf",mimi=common/"mimi-e351c8d8-125.gguf",tokpath=common/"tokenizer_spm_8k_en_fr.model";
        for(const auto& p:{config_path,weights,mimi,tokpath})require(std::filesystem::is_regular_file(p),"missing STT artifact");
        lll_gpu_init::Lease cold,pressure;
        if(!cpu_qualification){
            require(cold.try_acquire()==lll_gpu_init::Admission::acquired,"GPU initialization busy");
            if(paired)require(moshi_worker::inherit_pair_pressure(pair_fd),"invalid inherited pair pressure lease");
            else require(pressure.try_pressure()==lll_gpu_init::Admission::acquired,"GPU audio pressure busy");
        }
        require(moshi_worker::verified(config_path,1357,EVP_sha1(),"727cbbd1e81d85701cb3bb8287d52a654cd58ac1")&&
                moshi_worker::verified(weights,1978652576,EVP_sha256(),"0f41ae65389fbb6cc6179a742e5332f586026d4f4c1a503336eafba3b992ba04")&&
                moshi_worker::verified(mimi,347236032,EVP_sha256(),"7e0c9ced83cbd035f70b82f1c5602673083fcccec006ea29f48d2e32c60ec697")&&
                moshi_worker::verified(tokpath,120378,EVP_sha256(),"cd87dd5d17169151782ac700280ec057e5d658a9afbe238a048ea5ff318cce69"),"unqualified STT artifact");
        // Explicit standalone experiment only; default OBS invocation still
        // uses the upstream pinned BF16 model. Verify this exact derived file.
        if(q4_qualification)
            require(moshi_worker::verified(q4_path,556768288,EVP_sha256(),"8a167883a22c508047998d6fe19d629d5f1218231dc2e86a88c746b7ca9801cd"),"unqualified derived Q4 STT artifact");
        std::unique_ptr<ggml_backend,BackendDeleter> gpu,cpu;
        if(cpu_qualification){
            // Explicit experiment on the qualified Ryzen 7700 host. Load
            // only the pinned release CPU backend, not CUDA/Vulkan.
#if defined(__x86_64__) && defined(__GNUC__)
            require(__builtin_cpu_supports("avx512f")&&__builtin_cpu_supports("avx512bw")&&
                    __builtin_cpu_supports("avx512dq")&&__builtin_cpu_supports("avx512vl")&&
                    __builtin_cpu_supports("avx512vnni")&&__builtin_cpu_supports("avx2")&&
                    __builtin_cpu_supports("fma")&&__builtin_cpu_supports("f16c"),"CPU qualification ISA unavailable");
#else
            require(false,"CPU qualification ISA unavailable");
#endif
            require(ggml_backend_load((runtime/"libggml-cpu-icelake.so").c_str()),"CPU qualification backend unavailable");
            cpu.reset(ggml_backend_init_by_type(GGML_BACKEND_DEVICE_TYPE_CPU,nullptr));
            require(cpu&&ggml_backend_dev_type(ggml_backend_get_device(cpu.get()))==GGML_BACKEND_DEVICE_TYPE_CPU,"CPU initialization failed");
            auto reg=ggml_backend_dev_backend_reg(ggml_backend_get_device(cpu.get()));
            auto set_threads=reinterpret_cast<ggml_backend_set_n_threads_t>(ggml_backend_reg_get_proc_address(reg,"ggml_backend_set_n_threads"));
            require(set_threads,"CPU thread control unavailable");
            set_threads(cpu.get(),cpu_threads);
        }else{
            ggml_backend_load_all_from_path(runtime.c_str());auto dev=ggml_backend_dev_by_name("CUDA0");
            require(dev,"CUDA0 unavailable");size_t free=0,total=0;ggml_backend_dev_memory(dev,&free,&total);
            require(free>=size_t(paired?2300:3500)*1024*1024,"insufficient free VRAM");
            gpu.reset(ggml_backend_init_by_name("CUDA0",nullptr));
            cpu.reset(ggml_backend_init_by_type(GGML_BACKEND_DEVICE_TYPE_CPU,nullptr));
            require(gpu&&cpu,"backend failed");
        }
        moshi_config_t config{};
        require(moshi_get_config(&config,config_path.c_str())==0&&config.model_type=="stt"&&!config.cross_attention&&config.n_q==32&&config.dep_q==0,"unsupported STT configuration");
        unref_ptr<moshi_context_t> ctx=moshi_alloc(cpu_qualification?cpu.get():gpu.get(),cpu.get());require(ctx.ptr,"context");
        unref_ptr<moshi_lm_t> lm=moshi_lm_from_files(ctx,&config,(q4_qualification?q4_path:weights).c_str());require(lm.ptr,"LM");
        unref_ptr<tokenizer_t> tok=tokenizer_alloc(tokpath.c_str());require(tok.ptr,"tokenizer");
        unref_ptr<mimi_codec_t> codec=mimi_alloc(ctx,mimi.c_str(),32);require(codec.ptr&&mimi_frame_size(codec)==frame_size&&mimi_frame_rate(codec)==12.5f,"Mimi geometry");
        require(moshi_lm_load(lm)==0,"model load");
        unref_ptr<moshi_lm_gen_t> gen=moshi_lm_generator(lm);require(gen.ptr,"generator");
        unref_ptr<mimi_encode_context_t> encoder=mimi_encode_alloc_context(codec);require(encoder.ptr,"encoder");
        srand(0);moshi_lm_start(ctx,gen,config.lm_gen_config.temp,config.lm_gen_config.temp_text);
        cold.release();packet(fd,"READY");
        std::vector<int16_t> tokens(32);std::string transcript;size_t frames=0;bool active=false;
        auto step=[&](std::array<float,frame_size>& pcm){
            mimi_encode_send(encoder,pcm.data());mimi_encode_receive(encoder,tokens.data());
            moshi_lm_send2(gen,tokens);int id=0;float vad=0;moshi_lm_receive2(gen,id,vad);
            if(id>0&&id!=3&&id<8000){
                auto piece=tokenizer_id_to_piece(tok,id);
                for(size_t i=0;(i=piece.find("\xe2\x96\x81",i))!=std::string::npos;++i)piece.replace(i,3," ");
                transcript+=piece;require(transcript.size()<=8192,"transcript limit");
            }
        };
        unsigned sessions=0;
        for(;;){
            std::array<unsigned char,4> h{};if(!read_exact(fd,h.data(),h.size()))return 0;
            uint32_t n=0;for(int i=0;i<4;++i)n|=uint32_t(h[i])<<(8*i);
            if(n==1){
                char command=0;require(read_exact(fd,&command,1)&&command=='R',"invalid reset");
                require(++sessions<=16,"session cap");require(moshi_lm_reset_stt_v1(ctx,gen),"STT reset failed");
                mimi_encode_reset(encoder);srand(0);transcript.clear();frames=0;active=true;packet(fd,"");continue;
            }
            require(active,"phrase not started");
            if(n==0){
                require(frames>0,"empty phrase");
                // Model delay 0.5 s; feed 0.96 s of explicit tail silence.
                std::array<float,frame_size> silence{};
                for(int i=0;i<12;++i)step(silence);
                active=false;packet(fd,transcript);continue;
            }
            require(n==frame_size*2&&++frames<=max_frames,"invalid frame or phrase limit");
            std::array<unsigned char,frame_size*2> bytes{};require(read_exact(fd,bytes.data(),bytes.size()),"incomplete PCM");
            std::array<float,frame_size> pcm{};
            for(size_t i=0;i<frame_size;++i){uint16_t v=uint16_t(bytes[2*i])|uint16_t(bytes[2*i+1])<<8;pcm[i]=float(int32_t(v)-(v>=32768?65536:0))/32768.f;}
            step(pcm);packet(fd,transcript);
        }
    }catch(const std::exception& e){std::fprintf(stderr,"Moshi STT: %s\n",e.what());return 1;}
}
