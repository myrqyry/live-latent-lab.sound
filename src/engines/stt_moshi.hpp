// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Worker lane only. Isolate Moshi's GGML ABI in an owned child.
#include "runtime/posix-child.hpp"
#include "framework/moshi-pair-session.hpp"
#include <media-io/audio-resampler.h>
#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <cerrno>
#include <poll.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/socket.h>
#include <unistd.h>
extern char** environ;
namespace stts {
class SttMoshi {
    using Clock=std::chrono::steady_clock;
    using Abort=bool(*)(void*);
    using Child=starter::runtime::PosixChild;
    std::shared_ptr<MoshiPairSlot> slot_;
    Child child_;
    int fd_=-1;
    std::string worker_,runtime_,root_,quant_;
    std::unique_ptr<audio_resampler_t,decltype(&audio_resampler_destroy)> resampler_{nullptr,audio_resampler_destroy};
    std::array<unsigned char,3840> pcm_{};
    size_t used_=0;
    unsigned phrases_=0;
    Clock::time_point last_{};
    bool active_=false;
    static bool cancelled(Abort abort,void* opaque){return abort&&abort(opaque);}
    bool transfer(void* data,size_t size,bool write,Clock::time_point deadline,Abort abort,void* opaque){
        auto* p=static_cast<unsigned char*>(data);
        while(size){
            if(cancelled(abort,opaque)||Clock::now()>=deadline)return false;
            pollfd f{fd_,short(write?POLLOUT:POLLIN),0};
            int rc=poll(&f,1,20);
            if(rc<0&&errno==EINTR)continue;
            if(rc<0)return false;
            if(!rc)continue;
            auto n=write?send(fd_,p,size,MSG_DONTWAIT|MSG_NOSIGNAL):recv(fd_,p,size,MSG_DONTWAIT);
            if(n<0&&(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK))continue;
            if(n<=0)return false;
            p+=n;size-=size_t(n);
        }
        return !cancelled(abort,opaque);
    }
    bool receive(std::string& out,Clock::time_point deadline,Abort abort,void* opaque){
        std::array<unsigned char,4> h{};
        if(!transfer(h.data(),h.size(),false,deadline,abort,opaque))return false;
        uint32_t n=0;for(int i=0;i<4;++i)n|=uint32_t(h[i])<<(i*8);
        if(n>8192)return false;
        out.resize(n);
        return transfer(out.data(),n,false,deadline,abort,opaque)&&out.find('\0')==std::string::npos;
    }
    bool exchange(const void* data,size_t size,std::string& out,Abort abort,void* opaque){
        auto deadline=Clock::now()+std::chrono::seconds(8);
        std::array<unsigned char,4> h{};for(int i=0;i<4;++i)h[i]=static_cast<unsigned char>(size>>(i*8));
        if(!transfer(h.data(),h.size(),true,deadline,abort,opaque)||
           !transfer(const_cast<void*>(data),size,true,deadline,abort,opaque)||
           !receive(out,deadline,abort,opaque)){close_child();return false;}
        last_=Clock::now();return true;
    }
    void close_child(){
        if(fd_>=0){::close(fd_);fd_=-1;}
        child_.stop(std::chrono::milliseconds(100));active_=false;phrases_=0;
    }
    bool launch(Abort abort,void* opaque){
        close_child();
        if(cancelled(abort,opaque))return false;
        int pair[2];if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair))return false;
        // Avoid collisions with the child stdin redirection when OBS has
        // a closed standard descriptor.
        for(auto& end:pair)if(end<3){
            int dup=fcntl(end,F_DUPFD_CLOEXEC,3);
            if(dup<0){::close(pair[0]);::close(pair[1]);return false;}
            ::close(end);end=dup;
        }
        posix_spawn_file_actions_t actions;
        if(posix_spawn_file_actions_init(&actions)){::close(pair[0]);::close(pair[1]);return false;}
        // dup2(fd,fd) in posix_spawn clears CLOEXEC on the child's endpoint.
        bool ok=!posix_spawn_file_actions_addclose(&actions,pair[0])&&
                !posix_spawn_file_actions_adddup2(&actions,pair[1],pair[1])&&
                !posix_spawn_file_actions_addopen(&actions,0,"/dev/null",O_RDONLY,0);
        std::string number=std::to_string(pair[1]);
        std::string pair_fd;
        std::vector<char*> argv{worker_.data(),number.data(),runtime_.data(),root_.data()};
        if(slot_){
            pair_fd=std::to_string(slot_->fd());
            ok=ok&&!posix_spawn_file_actions_adddup2(&actions,slot_->fd(),slot_->fd());
            argv.insert(argv.end(),{const_cast<char*>("--q4-qualification"),quant_.data(),
                const_cast<char*>("--pair-pressure-fd"),pair_fd.data()});
        }
        argv.push_back(nullptr);
        pid_t pid=-1;
        if(ok)ok=!posix_spawn(&pid,worker_.c_str(),&actions,nullptr,argv.data(),environ);
        posix_spawn_file_actions_destroy(&actions);::close(pair[1]);
        if(!ok){::close(pair[0]);return false;}
        child_.adopt(pid);fd_=pair[0];
        std::string ready;
        if(!receive(ready,Clock::now()+std::chrono::seconds(25),abort,opaque)||ready!="READY"){
            close_child();return false;
        }
        last_=Clock::now();return true;
    }
public:
    ~SttMoshi(){close();}
    void close(){close_child();reset();slot_.reset();}
    bool open(const std::string& worker,const std::string& runtime,const std::string& root,const std::string& quant,Abort abort=nullptr,void* opaque=nullptr){
        close();namespace fs=std::filesystem;std::error_code ec;
        if(!fs::path(worker).is_absolute()||!fs::path(runtime).is_absolute()||!fs::path(root).is_absolute()||
           !fs::is_regular_file(worker,ec)||access(worker.c_str(),X_OK)||!fs::is_directory(runtime,ec)||!fs::is_directory(root,ec))return false;
        worker_=worker;runtime_=runtime;root_=root;quant_=quant;
        if(!quant.empty()){
            if(!fs::path(quant).is_absolute()||!fs::is_regular_file(quant,ec))return false;
            slot_=acquire_moshi_pair(MoshiPairRole::Listener);
            if(!slot_)return false;
        }
        if(launch(abort,opaque))return true;
        close();return false;
    }
    void reset(){resampler_.reset();used_=0;active_=false;}
    bool begin(Abort abort,void* opaque){
        reset();
        int status=0;
        if(fd_<0||phrases_>=16||Clock::now()-last_>=std::chrono::seconds(25)||
           child_.poll(status)!=starter::runtime::ChildState::running)
            if(!launch(abort,opaque))return false;
        const resample_info input{16000,AUDIO_FORMAT_FLOAT_PLANAR,SPEAKERS_MONO},
                            output{24000,AUDIO_FORMAT_FLOAT_PLANAR,SPEAKERS_MONO};
        resampler_.reset(audio_resampler_create(&output,&input));
        if(!resampler_)return false;
        std::string reply;
        if(!exchange("R",1,reply,abort,opaque)||!reply.empty()){close_child();return false;}
        ++phrases_;active_=true;return true;
    }
    bool feed(const float* data,size_t count,std::string& out,Abort abort,void* opaque){
        if(!active_||!resampler_||!count||count>1280)return false;
        const uint8_t* input[MAX_AUDIO_CHANNELS]{};input[0]=reinterpret_cast<const uint8_t*>(data);
        uint8_t* output[MAX_AUDIO_CHANNELS]{};uint32_t n=0;uint64_t offset=0;
        if(!audio_resampler_resample(resampler_.get(),output,&n,&offset,input,uint32_t(count))||
           (n&&!output[0])||n>3840){close_child();return false;}
        auto* samples=reinterpret_cast<const float*>(output[0]);
        for(uint32_t i=0;i<n;++i){
            if(!std::isfinite(samples[i])){close_child();return false;}
            uint16_t v=uint16_t(int16_t(std::lround(std::clamp(samples[i],-1.f,1.f)*32767.f)));
            pcm_[used_++]=static_cast<unsigned char>(v);pcm_[used_++]=static_cast<unsigned char>(v>>8);
            if(used_==pcm_.size()){
                if(!exchange(pcm_.data(),used_,out,abort,opaque))return false;
                used_=0;
            }
        }
        return !cancelled(abort,opaque);
    }
    bool finish(std::string& out,Abort abort,void* opaque){
        if(!active_)return false;
        // Flush the resampler's delayed tail with a bounded zero pad.
        std::array<float,1280> silence{};
        if(!feed(silence.data(),silence.size(),out,abort,opaque))return false;
        if(used_){std::fill(pcm_.begin()+used_,pcm_.end(),0);
            if(!exchange(pcm_.data(),pcm_.size(),out,abort,opaque))return false;}
        used_=0;active_=false;
        return exchange(nullptr,0,out,abort,opaque);
    }
};
}
