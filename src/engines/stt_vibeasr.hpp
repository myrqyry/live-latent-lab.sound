// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Linux STT worker lane only. The isolated BitNet process owns its GGML ABI.
#include "runtime/posix-child.hpp"
#include "framework/worker_transport.hpp"
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <fcntl.h>
#include <linux/memfd.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>
extern char** environ;

namespace stts {
class SttVibeAsr {
    using Clock=std::chrono::steady_clock;
    using Abort=bool(*)(void*);
    using Child=starter::runtime::PosixChild;
    Child child_;
    int fd_=-1,audio_=-1;
    std::string worker_,vae_,lm_;
    int threads_=3;
    static bool cancelled(Abort abort,void* opaque){return abort&&abort(opaque);}
    static bool descriptor(int& fd){
        if(fd<0)return false;
        if(fd>=3)return true;
        const int next=fcntl(fd,F_DUPFD_CLOEXEC,3);::close(fd);fd=next;return fd>=3;
    }
    static void close_fd(int& fd){if(fd>=0){::close(fd);fd=-1;}}
    void close_child(){close_fd(fd_);child_.stop(std::chrono::milliseconds(100));close_fd(audio_);}
    bool transfer(void* data,size_t size,bool write,Clock::time_point deadline,Abort abort,void* opaque){
        return sound_transport::transfer_exact(fd_,data,size,write,deadline,[&]{
            return cancelled(abort,opaque)?sound_transport::TransferCode::cancelled:sound_transport::TransferCode::ok;
        }).code==sound_transport::TransferCode::ok;
    }
    bool receive(char expected,std::string& text,Clock::time_point deadline,Abort abort,void* opaque){
        std::array<unsigned char,5> h{};
        if(!transfer(h.data(),h.size(),false,deadline,abort,opaque))return false;
        uint32_t n=0;for(unsigned i=0;i<4;++i)n|=uint32_t(h[i+1])<<(i*8);
        if(h[0]!=expected||n>16384)return false;
        text.resize(n);
        return transfer(text.data(),n,false,deadline,abort,opaque)&&text.find('\0')==std::string::npos;
    }
    bool launch(Abort abort,void* opaque){
        close_child();if(cancelled(abort,opaque))return false;
        audio_=static_cast<int>(syscall(SYS_memfd_create,"sound-vibeasr-audio",MFD_CLOEXEC));
        if(!descriptor(audio_))return false;
        int pair[2];if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair)){close_child();return false;}
        if(!descriptor(pair[0])||!descriptor(pair[1])){close_fd(pair[0]);close_fd(pair[1]);close_child();return false;}
        posix_spawn_file_actions_t actions;
        if(posix_spawn_file_actions_init(&actions)){close_fd(pair[0]);close_fd(pair[1]);close_child();return false;}
        bool ok=!posix_spawn_file_actions_addclose(&actions,pair[0])&&
            !posix_spawn_file_actions_adddup2(&actions,pair[1],0)&&
            !posix_spawn_file_actions_adddup2(&actions,pair[1],1)&&
            !posix_spawn_file_actions_addclose(&actions,pair[1])&&
            !posix_spawn_file_actions_adddup2(&actions,audio_,audio_)&&
            !posix_spawn_file_actions_addopen(&actions,2,"/dev/null",O_WRONLY,0);
        std::string threads=std::to_string(threads_);
        const char* args[]={worker_.c_str(),"--vae-model",vae_.c_str(),"--lm-model",lm_.c_str(),"-t",threads.c_str(),"-c","2048","-b","512","--max-tokens","512","--greedy","--no-token-stream",nullptr};
        pid_t pid=-1;
        if(ok)ok=!posix_spawn(&pid,worker_.c_str(),&actions,nullptr,const_cast<char* const*>(args),environ);
        posix_spawn_file_actions_destroy(&actions);close_fd(pair[1]);
        if(!ok){close_fd(pair[0]);close_child();return false;}
        child_.adopt(pid);fd_=pair[0];
        std::string ready;
        if(!receive('R',ready,Clock::now()+std::chrono::seconds(40),abort,opaque)||ready!="sound-vibeasr-1"){
            close_child();return false;
        }
        return true;
    }
    bool write_at(const void* raw,size_t n,off_t offset,Abort abort,void* opaque){
        const auto* data=static_cast<const unsigned char*>(raw);
        size_t done=0;
        while(done<n){
            if(cancelled(abort,opaque))return false;
            const auto wrote=pwrite(audio_,data+done,n-done,offset+static_cast<off_t>(done));
            if(wrote<0&&errno==EINTR)continue;
            if(wrote<=0)return false;
            done+=static_cast<size_t>(wrote);
        }
        return true;
    }
    bool write_wav(const std::vector<float>& pcm,Abort abort,void* opaque){
        if(pcm.empty()||pcm.size()>16u*16000u||cancelled(abort,opaque))return false;
        // 16 kHz PCM input; the pinned VibeASR loader resamples to 24 kHz.
        std::array<unsigned char,44> h{'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,0x80,0x3e,0,0,0,0x7d,0,0,2,0,16,0,'d','a','t','a'};
        const uint32_t size=static_cast<uint32_t>(pcm.size()*2);
        auto put=[&](size_t at,uint32_t n){for(unsigned i=0;i<4;++i)h[at+i]=static_cast<unsigned char>(n>>(i*8));};
        put(4,36+size);put(40,size);
        if(ftruncate(audio_,static_cast<off_t>(44+size))||!write_at(h.data(),h.size(),0,abort,opaque))return false;
        std::array<unsigned char,4096> block{};
        for(size_t offset=0;offset<pcm.size();){
            size_t count=std::min(pcm.size()-offset,block.size()/2);
            for(size_t i=0;i<count;++i){
                const float v=std::isfinite(pcm[offset+i])?std::clamp(pcm[offset+i],-1.f,1.f):0.f;
                const auto q=static_cast<uint16_t>(static_cast<int16_t>(std::lrint(v*32767.f)));
                block[2*i]=static_cast<unsigned char>(q);block[2*i+1]=static_cast<unsigned char>(q>>8);
            }
            if(!write_at(block.data(),count*2,static_cast<off_t>(44+offset*2),abort,opaque))return false;
            offset+=count;
        }
        return true;
    }
public:
    static constexpr const char* vae_file="vibeasr-vae-encoder-i8_s.gguf";
    static constexpr const char* lm_file="vibeasr-lm-i2_s-embed-q6_k.gguf";
    ~SttVibeAsr(){close();}
    void close(){close_child();worker_.clear();vae_.clear();lm_.clear();}
    bool open(const std::string& worker,const std::string& root,int threads,Abort abort=nullptr,void* opaque=nullptr){
        close();namespace fs=std::filesystem;std::error_code ec;
        if(!fs::path(worker).is_absolute()||!fs::path(root).is_absolute()||
           !fs::is_regular_file(worker,ec)||access(worker.c_str(),X_OK)||threads<1||threads>8)return false;
        auto gguf=[](const fs::path& p){
            std::error_code err;if(!fs::is_regular_file(p,err))return false;
            std::ifstream f(p,std::ios::binary);char h[4];return bool(f.read(h,4))&&std::string(h,4)=="GGUF";
        };
        const auto vae=fs::path(root)/vae_file,lm=fs::path(root)/lm_file;
        if(!gguf(vae)||!gguf(lm))return false;
        worker_=worker;vae_=vae.string();lm_=lm.string();threads_=threads;
        if(launch(abort,opaque))return true;
        close();return false;
    }
    bool transcribe(const std::vector<float>& pcm,Abort abort,void* opaque,std::string& out){
        out.clear();if(worker_.empty()||cancelled(abort,opaque)||pcm.empty()||pcm.size()>16u*16000u)return false;
        int status=0;
        if(fd_<0||child_.poll(status)!=starter::runtime::ChildState::running){if(!launch(abort,opaque))return false;}
        if(!write_wav(pcm,abort,opaque)){close_child();return false;}
        auto path="/proc/self/fd/"+std::to_string(audio_)+"\n";
        const auto deadline=Clock::now()+std::chrono::seconds(45);
        if(!transfer(path.data(),path.size(),true,deadline,abort,opaque)||!receive('T',out,deadline,abort,opaque)||cancelled(abort,opaque)){
            out.clear();close_child();return false;
        }
        // No captured audio remains after successful processing.
        if(ftruncate(audio_,0)){out.clear();close_child();return false;}
        return true;
    }
    pid_t owned_pid()const{return child_.pid();}
};
} // namespace stts
