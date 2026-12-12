// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Explicit standalone pair qualification only. Inherit the supervisor's
// exclusive open-file-description lock; never unlock it while a child lives.
#include <cstdlib>
#include <cerrno>
#include <string>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
namespace moshi_worker {
inline bool inherit_pair_pressure(int fd){
    if(fd<3)return false;
    const char* dir=std::getenv("LLL_GPU_INIT_LOCK_DIR");
    if(!dir||!*dir)dir=std::getenv("XDG_RUNTIME_DIR");
    const std::string fallback="/run/user/"+std::to_string(geteuid());
    if(!dir||!*dir)dir=fallback.c_str();
    if(*dir!='/')return false;
    const int root=open(dir,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(root<0)return false;
    struct stat r{},given{},named{};
    const bool valid=!fstat(root,&r)&&r.st_uid==geteuid()&&!(r.st_mode&0077)&&
        !fstat(fd,&given)&&S_ISREG(given.st_mode)&&given.st_uid==geteuid()&&
        given.st_nlink==1&&!(given.st_mode&0077)&&
        !fstatat(root,"lll-gpu-audio-pressure-v1.lock",&named,AT_SYMLINK_NOFOLLOW)&&
        given.st_dev==named.st_dev&&given.st_ino==named.st_ino;
    if(!valid){close(root);return false;}
    const int probe=openat(root,"lll-gpu-audio-pressure-v1.lock",O_RDWR|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    close(root);
    if(probe<0)return false;
    struct stat check{};
    if(fstat(probe,&check)||check.st_dev!=given.st_dev||check.st_ino!=given.st_ino){close(probe);return false;}
    // A free or shared-only inode is not a supervisor's exclusive grant.
    const int rc=flock(probe,LOCK_SH|LOCK_NB);
    const int error=errno;
    close(probe);
    if(rc==0||(error!=EWOULDBLOCK&&error!=EAGAIN))return false;
    // A distinct open of an already-held inode fails. Only the shared
    // OFD can retain this exclusive lease in the intended launch path.
    return flock(fd,LOCK_EX|LOCK_NB)==0&&fcntl(fd,F_SETFD,FD_CLOEXEC)==0;
}
}
