// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Worker/control lanes only. One explicit listener and one shared reader.
// The inherited OFD remains locked if an owning child outlives OBS.
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
namespace stts {
enum class MoshiPairRole { Listener, Speaker };
class MoshiPairReservation {
    int fd_=-1;
public:
    MoshiPairReservation(){
        const char* dir=std::getenv("LLL_GPU_INIT_LOCK_DIR");
        if(!dir||!*dir)dir=std::getenv("XDG_RUNTIME_DIR");
        const std::string fallback="/run/user/"+std::to_string(geteuid());
        if(!dir||!*dir)dir=fallback.c_str();
        if(*dir!='/')return;
        const int root=open(dir,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(root<0)return;
        struct stat st{};
        if(!fstat(root,&st)&&st.st_uid==geteuid()&&!(st.st_mode&0077)){
            fd_=openat(root,"lll-gpu-audio-pressure-v1.lock",O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
            if(fd_>=0&&(fstat(fd_,&st)||!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||
                       st.st_nlink!=1||(st.st_mode&0077)||flock(fd_,LOCK_EX|LOCK_NB))){
                close(fd_);fd_=-1;
            }
            if(fd_>=0&&fd_<3){const int copy=fcntl(fd_,F_DUPFD_CLOEXEC,3);close(fd_);fd_=copy;}
        }
        close(root);
    }
    MoshiPairReservation(const MoshiPairReservation&)=delete;
    MoshiPairReservation& operator=(const MoshiPairReservation&)=delete;
    ~MoshiPairReservation(){if(fd_>=0)close(fd_);}
    int fd()const{return fd_;}
};
class MoshiPairSlot {
    std::shared_ptr<MoshiPairReservation> reservation_;
public:
    explicit MoshiPairSlot(std::shared_ptr<MoshiPairReservation> reservation):reservation_(std::move(reservation)){}
    int fd()const{return reservation_->fd();}
};
inline std::shared_ptr<MoshiPairSlot> acquire_moshi_pair(MoshiPairRole role){
    static std::mutex mutex;
    static std::weak_ptr<MoshiPairReservation> reservation;
    static std::weak_ptr<MoshiPairSlot> listener,speaker;
    std::lock_guard lock(mutex);
    auto& slot=role==MoshiPairRole::Listener?listener:speaker;
    if(!slot.expired())return {};
    auto owner=reservation.lock();
    if(!owner){
        owner=std::make_shared<MoshiPairReservation>();
        if(owner->fd()<0)return {};
        reservation=owner;
    }
    auto acquired=std::make_shared<MoshiPairSlot>(std::move(owner));
    slot=acquired;return acquired;
}
}
