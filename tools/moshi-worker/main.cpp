// SPDX-License-Identifier: GPL-3.0-or-later
// Experimental, private resident speech session. Never link this into OBS.
#include <moshi/moshi.h>
#include "verified-artifact.hpp"
#include "pair-lease.hpp"
#include "framework/gpu-init-admission.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <poll.h>
#include <unistd.h>
#include <vector>

namespace {
constexpr unsigned max_text = 600, max_samples = 24000 * 90, max_requests = 4, extended_pair_requests = 16;
void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
bool read_exact(int fd, void *data, size_t size) {
    auto *p = static_cast<unsigned char *>(data);
    while (size) {
        const auto n = recv(fd, p, size, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        p += n; size -= n;
    }
    return true;
}
void write_exact(int fd, const void *data, size_t size) {
    auto *p = static_cast<const unsigned char *>(data);
    while (size) {
        const auto n = send(fd, p, size, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        require(n > 0, "parent disconnected");
        p += n; size -= n;
    }
}
void append32(std::vector<unsigned char> &v, uint32_t n) {
    for (int i=0; i<4; ++i) v.push_back(static_cast<unsigned char>(n >> (8*i)));
}
void append16(std::vector<unsigned char> &v, uint16_t n) {
    v.push_back(static_cast<unsigned char>(n)); v.push_back(static_cast<unsigned char>(n >> 8));
}
void send_packet(int fd, const void *p, uint32_t n) {
    std::vector<unsigned char> header;
    append32(header,n); write_exact(fd,header.data(),header.size()); write_exact(fd,p,n);
}
std::vector<unsigned char> wav_header(size_t samples) {
    std::vector<unsigned char> v;
    auto tag=[&](const char *s){v.insert(v.end(),s,s+4);};
    tag("RIFF"); append32(v,36+2*samples); tag("WAVE"); tag("fmt "); append32(v,16);
    append16(v,1); append16(v,1); append32(v,24000); append32(v,48000);
    append16(v,2); append16(v,16); tag("data"); append32(v,2*samples);
    return v;
}
struct BackendDeleter {void operator()(ggml_backend *p) const {if(p)ggml_backend_free(p);}};
}
int main(int argc,char **argv) {
    try {
        const bool q4_qualification=(argc==6||argc==8||argc==9)&&std::string(argv[4])=="--q4-qualification";
        const bool paired=(argc==8||argc==9)&&q4_qualification&&std::string(argv[6])=="--pair-pressure-fd";
        const bool extended=paired&&argc==9&&std::string(argv[8])=="--pair-extended";
        require(argc==4||(q4_qualification&&(argc==6||(paired&&(argc==8||extended)))),"usage: moshi-resident SOCKET_FD RELEASE_DIR MODEL_ROOT [--q4-qualification PATH]");
        const auto q4_path=q4_qualification?std::filesystem::canonical(argv[5]):std::filesystem::path{};
        const int fd=std::stoi(argv[1]);
        int socket_type=0; socklen_t len=sizeof(socket_type);
        require(getsockopt(fd,SOL_SOCKET,SO_TYPE,&socket_type,&len)==0 && socket_type==SOCK_STREAM,"invalid stream socket");
        timeval idle{30,0}, write_timeout{5,0};
        require(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&idle,sizeof(idle))==0 &&
                setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&write_timeout,sizeof(write_timeout))==0,"socket timeout failed");
        const auto runtime=std::filesystem::canonical(argv[2]);
        const auto root=std::filesystem::canonical(argv[3]);
        const auto model=root/"Codes4Fun/tts-1.6b-en_fr-GGUF";
        const auto common=root/"Codes4Fun/moshi-common";
        const auto voice=root/"kyutai/tts-voices/expresso/ex03-ex01_happy_001_channel1_334s.wav.1e68beda@240.safetensors";
        const auto config_path=model/"config.json", weights=model/"dsm_tts_1e68beda@240.gguf",
                   mimi=common/"mimi-e351c8d8-125.gguf", tokenizer=common/"tokenizer_spm_8k_en_fr.model";
        for(const auto &p:{config_path,weights,mimi,tokenizer,voice})
            require(std::filesystem::is_regular_file(p),"missing model artifact");
        lll_gpu_init::Lease cold,pressure;
        require(cold.try_acquire()==lll_gpu_init::Admission::acquired,"GPU initialization unavailable or busy");
        if(paired)require(moshi_worker::inherit_pair_pressure(std::stoi(argv[7])),"invalid inherited pair pressure lease");
        else require(pressure.try_pressure()==lll_gpu_init::Admission::acquired,"GPU audio pressure unavailable or busy");
        // Standalone opt-in experiment: verify both the upstream source and
        // the exact transformer-only derivative. Reader/OBS default is unchanged.
        if(q4_qualification)require(
            moshi_worker::verified(weights,3683732512,EVP_sha256(),"886f9b4a0effa9b27965e4b8af91bbf6e2019b9a46df92e736ebd1c4c7229ecf")&&
            moshi_worker::verified(q4_path,2116111392,EVP_sha256(),"75001ef593068dc691e04f4c783d46720a649d468be5cc030b5de683062bcc0b"),
            "unqualified derived Q4 TTS artifact");
        ggml_backend_load_all_from_path(runtime.c_str());
        auto dev=ggml_backend_dev_by_name("CUDA0");
        require(dev!=nullptr,"CUDA0 unavailable");
        size_t free=0,total=0; ggml_backend_dev_memory(dev,&free,&total);
        require(free>=size_t(paired?3900:5200)*1024*1024,"insufficient free VRAM for qualification");
        std::unique_ptr<ggml_backend,BackendDeleter> gpu(ggml_backend_init_by_name("CUDA0",nullptr)),
            cpu(ggml_backend_init_by_type(GGML_BACKEND_DEVICE_TYPE_CPU,nullptr));
        require(gpu && cpu,"backend initialization failed");
        moshi_config_t config{};
        require(moshi_get_config(&config,config_path.c_str())==0 && config.cross_attention && config.n_q==32,
                "unsupported TTS model configuration");
        unref_ptr<moshi_context_t> ctx=moshi_alloc(gpu.get(),cpu.get());
        require(ctx.ptr,"Moshi context failed");
        unref_ptr<moshi_lm_t> lm=moshi_lm_from_files(ctx,&config,(q4_qualification?q4_path:weights).c_str());
        require(lm.ptr,"Moshi LM failed");
        unref_ptr<moshi_lm_gen_t> gen=moshi_lm_generator(lm);
        require(gen.ptr && moshi_lm_set_voice_condition(ctx,gen,voice.c_str())==0,"voice initialization failed");
        unref_ptr<mimi_codec_t> codec=mimi_alloc(ctx,mimi.c_str(),32);
        require(codec.ptr && mimi_frame_size(codec)==1920 && mimi_frame_rate(codec)==12.5f,"unexpected Mimi geometry");
        const int delay=int(config.tts_config.audio_delay*mimi_frame_rate(codec));
        require(delay==16,"unexpected audio delay");
        moshi_lm_set_delay_steps(lm,delay);
        require(moshi_lm_load(lm)==0 && moshi_lm_load_voice_condition(ctx,gen)==0,"model/voice loading failed");
        srand(0);
        unref_ptr<mimi_decode_context_t> decoder=mimi_decode_alloc_context(codec);
        require(decoder.ptr,"decoder failed");
        moshi_lm_start(ctx,gen,0.6f,0.6f);
        cold.release(); // pressure remains held until bounded session exits
        send_packet(fd,"READY",5);
        for(unsigned request=0;request<(extended?extended_pair_requests:max_requests);++request) {
            std::array<unsigned char,4> header{};
            if(!read_exact(fd,header.data(),4))return 0;
            uint32_t n=0;
            for(int i=0;i<4;++i)n|=uint32_t(header[i])<<(8*i);
            const bool streaming=(n & 0x80000000u)!=0;
            n &= 0x7fffffffu;
            require(n>0 && n<=max_text,"invalid request size");
            std::string text(n,'\0');
            require(read_exact(fd,text.data(),n),"incomplete request");
            require(std::all_of(text.begin(),text.end(),[](unsigned char c){return c>=32 && c<=126;}) &&
                    text.find_first_not_of(' ')!=std::string::npos,"only nonempty printable ASCII qualified");
            // Reset all mutable generation state, preserving immutable weights.
            unref_ptr<tokenizer_t> tok=tokenizer_alloc(tokenizer.c_str(),true);
            require(tok.ptr,"tokenizer failed");
            tokenizer_send(tok,text); tokenizer_send(tok,"");
            mimi_decode_reset(decoder);
            require(moshi_lm_reset_tts_v1(ctx,gen),"TTS state reset failed");
            srand(0);
            std::vector<int16_t> tokens,pcm;
            std::vector<unsigned char> block;
            block.reserve(3840);
            size_t samples=0;
            std::array<float,1920> frame{};
            Entry entry;
            int token=0;
            bool active=true;
            for(unsigned steps=0;active;++steps) {
                require(steps<1500,"generation step limit");
                pollfd peer{fd,POLLIN,0};
                const int ready=poll(&peer,1,0);
                require(ready>=0 || errno==EINTR,"parent poll failed");
                if(ready>0 && peer.revents)return 0; // no pipelined requests
                active=false;
                for(int i=0;i<4 && tokenizer_receive(tok,&entry);++i){
                    moshi_lm_send(gen,&entry); active=true;
                }
                if(moshi_lm_receive(gen,token,tokens)){
                    require(tokens.size()>=32 && samples+frame.size()<=(streaming?24000u*40:max_samples),"invalid audio geometry or output limit");
                    mimi_decode_send(decoder,tokens.data()); mimi_decode_receive(decoder,frame.data());
                    for(float x:frame){
                        require(std::isfinite(x),"nonfinite audio");
                        const auto sample=int16_t(std::lround(std::clamp(x,-1.f,1.f)*32767.f));
                        if(streaming)append16(block,uint16_t(sample));
                        else pcm.push_back(sample);
                    }
                    samples+=frame.size();
                    if(streaming){send_packet(fd,block.data(),uint32_t(block.size()));block.clear();}
                }
                if(moshi_lm_is_active(gen))active=true;
            }
            require(samples>0 && moshi_lm_is_empty(gen) && tokenizer_empty(tok),"incomplete speech");
            if(streaming){send_packet(fd,nullptr,0);continue;}
            auto wav=wav_header(pcm.size());
            wav.reserve(44+2*pcm.size());
            for(auto sample:pcm)append16(wav,uint16_t(sample));
            send_packet(fd,wav.data(),uint32_t(wav.size()));
        }
        return 0;
    } catch(const std::exception &e) {std::fprintf(stderr,"Moshi resident: %s\n",e.what());return 1;}
}
