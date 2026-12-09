#pragma once
#include "rave_protocol.hpp"
#include "live-stem-client.hpp"
namespace sound_rave {
class Client {
public:
 explicit Client(std::atomic<bool>& stop):stop_(stop){}
 void cancel(){std::lock_guard<std::mutex> lock(mutex_);if(fd_>=0)::shutdown(fd_,SHUT_RDWR);}
 bool exchange(const std::string& path,const Request& req,const float* l,const float* r,float* out_l,float* out_r){
  if(stop_.load()||!valid(req)||path.empty()||path.size()>=sizeof(sockaddr_un{}.sun_path))return false;
  struct stat s{};
  if(::lstat(path.c_str(),&s)||!S_ISSOCK(s.st_mode)||s.st_uid!=::geteuid()||(s.st_mode&077))return false;
  int fd=::socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(fd<0)return false;
  {std::lock_guard<std::mutex> lock(mutex_);if(stop_.load()){::close(fd);return false;}fd_=fd;}
  timeval tv{1,0};sockaddr_un addr{};addr.sun_family=AF_UNIX;std::memcpy(addr.sun_path,path.c_str(),path.size()+1);
  Reply reply{};
  bool ok=!::setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv)&&!::setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv)
   &&!::connect(fd,reinterpret_cast<sockaddr*>(&addr),sizeof addr)
   &&stts::write_fully(fd,&req,sizeof req)&&stts::write_fully(fd,l,req.count*sizeof(float))&&stts::write_fully(fd,r,req.count*sizeof(float))
   &&stts::read_fully(fd,&reply,sizeof reply)&&valid(reply,req.sequence,req.sample_rate,req.count)
   &&stts::read_fully(fd,out_l,req.count*sizeof(float))&&stts::read_fully(fd,out_r,req.count*sizeof(float));
  {std::lock_guard<std::mutex> lock(mutex_);fd_=-1;::close(fd);}
  if(ok)for(size_t i=0;i<req.count;++i)if(!std::isfinite(out_l[i])||!std::isfinite(out_r[i]))return false;
  return ok&&!stop_.load();
 }
private:
 std::atomic<bool>& stop_;std::mutex mutex_;int fd_=-1;
};
}
