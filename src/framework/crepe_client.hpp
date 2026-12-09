#pragma once
#include "crepe_pitch.hpp"
#include "live-stem-client.hpp"
#include <fcntl.h>
namespace sound_crepe {
class Client {
 std::atomic<bool>& stop_;std::mutex mutex_;int fd_=-1;
public:
 explicit Client(std::atomic<bool>& stop):stop_(stop){}
 void cancel(){std::lock_guard<std::mutex> l(mutex_);if(fd_>=0)::shutdown(fd_,SHUT_RDWR);}
 template<class Req,class Rep> bool exchange(const std::string& path,const Req& req,Rep& reply){
  struct stat s{};if(stop_.load()||path.empty()||path.size()>=sizeof(sockaddr_un{}.sun_path)||lstat(path.c_str(),&s)||!S_ISSOCK(s.st_mode)||s.st_uid!=geteuid()||(s.st_mode&077))return false;
  int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);if(fd<0)return false;
  {std::lock_guard<std::mutex> lock(mutex_);if(stop_.load()){close(fd);return false;}fd_=fd;}
  sockaddr_un a{};a.sun_family=AF_UNIX;std::memcpy(a.sun_path,path.c_str(),path.size()+1);
  bool ok=connect(fd,reinterpret_cast<sockaddr*>(&a),sizeof a)==0;
  if(!ok&&errno==EINPROGRESS){pollfd p{fd,POLLOUT,0};int err=0;socklen_t n=sizeof err;ok=poll(&p,1,100)>0&&!getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&n)&&err==0;}
  timeval tv{0,250000};
  if(ok){auto flags=fcntl(fd,F_GETFL,0);ok=flags>=0&&!fcntl(fd,F_SETFL,flags&~O_NONBLOCK)&&!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv)&&!setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);}
  ok=ok&&stts::write_fully(fd,&req,sizeof req)&&stts::read_fully(fd,&reply,sizeof reply)&&valid(reply,req.sequence);
  {std::lock_guard<std::mutex> lock(mutex_);fd_=-1;close(fd);}
  return ok&&!stop_.load();
 }
};
}
