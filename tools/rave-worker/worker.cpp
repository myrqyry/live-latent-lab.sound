#include "framework/rave_protocol.hpp"
#include "framework/live-stem-client.hpp"
#include "brosoundml/rave.h"
#include "context.hpp"
#include <memory>
#include <brotensor/runtime.h>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <csignal>
#include <sys/prctl.h>
namespace {
using namespace sound_rave;
volatile std::sig_atomic_t stopping=0;
bool managed=false;
void stop_handler(int){stopping=1;}
struct SocketPath {std::string path;~SocketPath(){::unlink(path.c_str());}};
struct Fd {int fd;~Fd(){if(fd>=0)::close(fd);}};
void serve(int fd,brosoundml::Rave& model,Context* context){
 timeval tv{1,0};if(::setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv)||::setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv))return;
 Request req;if(!stts::read_fully(fd,&req,sizeof req)||!valid(req))return;
 if(context){
  if(req.count!=context_frames)return;
  std::vector<float> l(req.count),r(req.count);
  if(!stts::read_fully(fd,l.data(),l.size()*sizeof(float))||!stts::read_fully(fd,r.data(),r.size()*sizeof(float)))return;
  if(!context->process(req,l.data(),r.data()))return;
  Reply reply;reply.count=req.count;reply.sequence=req.sequence;reply.sample_rate=req.sample_rate;
  stts::write_fully(fd,&reply,sizeof reply)&&stts::write_fully(fd,l.data(),l.size()*sizeof(float))&&stts::write_fully(fd,r.data(),r.size()*sizeof(float));
  return;
 }
 if(req.count!=frames)return;
 std::vector<float> l(frames),r(frames),mono(frames);
 if(!stts::read_fully(fd,l.data(),frames*sizeof(float))||!stts::read_fully(fd,r.data(),frames*sizeof(float)))return;
 for(size_t i=0;i<frames;++i){if(!std::isfinite(l[i])||!std::isfinite(r[i]))return;mono[i]=.5f*(l[i]+r[i]);}
 auto native=brosoundml::resample(brosoundml::AudioBuffer(std::move(mono),req.sample_rate),rate);
 const auto native_frames=native.samples.size();
 auto z=model.encode(native.samples);
 for(size_t c=0;c<8;++c)for(int i=0;i<z.frames;++i)z.at(int(c),i)+=req.latent[c];
 brosoundml::RaveDecodeOptions opts;opts.channels=req.width>0?2:1;opts.latent_pad_std=req.width;
 auto wet=model.decode_multi(z,opts);
 if(wet.frame_count()<native_frames||wet.channels!=opts.channels||wet.sample_rate!=rate)return;
 // Trim model padding before converting back to the source sample clock.
 std::vector<float> a_native(native_frames),b_native(native_frames);
 for(size_t i=0;i<native_frames;++i){
  a_native[i]=wet.samples[i*wet.channels];b_native[i]=wet.samples[i*wet.channels+wet.channels-1];
  if(!std::isfinite(a_native[i])||!std::isfinite(b_native[i]))return;
 }
 auto a_host=brosoundml::resample(brosoundml::AudioBuffer(std::move(a_native),rate),req.sample_rate);
 auto b_host=brosoundml::resample(brosoundml::AudioBuffer(std::move(b_native),rate),req.sample_rate);
 if(a_host.samples.size()<frames||b_host.samples.size()<frames)return;
 for(size_t i=0;i<frames;++i){
  float a=a_host.samples[i],b=b_host.samples[i];
  if(!std::isfinite(a)||!std::isfinite(b))return;
  l[i]=l[i]*(1-req.mix)+a*req.mix;r[i]=r[i]*(1-req.mix)+b*req.mix;
 }
 Reply reply;reply.sequence=req.sequence;reply.sample_rate=req.sample_rate;
 if(stts::write_fully(fd,&reply,sizeof reply)&&stts::write_fully(fd,l.data(),frames*sizeof(float))&&stts::write_fully(fd,r.data(),frames*sizeof(float)))
  if(!managed)std::cout<<"RAVE_WINDOW seq="<<req.sequence<<" rate="<<req.sample_rate<<std::endl;
}
}
int main(int argc,char** argv)try{
 if(argc<3||argc>5)throw std::runtime_error("usage: sound-rave-worker MODEL_DIR SOCKET [PARENT_PID [--context]]");
 const bool context_mode=argc==5&&std::string(argv[4])=="--context";
 if(argc==5&&!context_mode)throw std::runtime_error("unknown worker mode");
#ifndef RAVE_STABLE_CUDA
 if(context_mode)throw std::runtime_error("context requires a shape-stable CUDA worker build");
#endif
 if(argc>=4){
  const auto parent=std::stol(argv[3]);managed=true;
  if(parent<=1||::prctl(PR_SET_PDEATHSIG,SIGTERM)||::getppid()!=parent)throw std::runtime_error("managed parent unavailable");
 }
 if(context_mode&&!qualified_context_model(argv[1]))throw std::runtime_error("context mode requires exact qualified magnets_z8 checkpoint");
 brotensor::init();
 if(!brotensor::is_available(brotensor::Device::CUDA))throw std::runtime_error("CUDA unavailable");
 brosoundml::Rave model;model.load(argv[1],brotensor::Device::CUDA);
 const auto cfg=model.config();
 if(cfg.sampling_rate!=rate||cfg.cropped_latent_size<8||cfg.total_ratio<=0||frames%cfg.total_ratio)throw std::runtime_error("unsupported model geometry");
 if(context_mode&&(cfg.total_ratio!=context_frames||cfg.cropped_latent_size!=8))throw std::runtime_error("context model geometry");
 // Warm both decoder paths before advertising readiness.
 std::vector<float> silence(frames,0.f);auto warm=model.encode(silence);
 for(int ch:{1,2}){brosoundml::RaveDecodeOptions opts;opts.channels=ch;opts.latent_pad_std=ch==2?1.f:0.f;
  auto audio=model.decode_multi(warm,opts);if(audio.frame_count()!=frames||audio.channels!=ch)throw std::runtime_error("warmup failed");
  for(float v:audio.samples)if(!std::isfinite(v))throw std::runtime_error("nonfinite warmup");}
 std::unique_ptr<Context> context;
 if(context_mode){
  context=std::make_unique<Context>(model);
  Request req;req.count=context_frames;
  std::vector<float> l(context_frames),r(context_frames);
  for(uint32_t i=0;i<41;++i){
   req.sequence=i;std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);
   if(!context->process(req,l.data(),r.data()))throw std::runtime_error("context warmup");
  }
  context->reset();
 }
 brotensor::sync(brotensor::Device::CUDA);
 std::string path=argv[2];auto slash=path.find_last_of('/');
 if(slash==std::string::npos||path.size()>=sizeof(sockaddr_un{}.sun_path))throw std::runtime_error("invalid socket path");
 struct stat dir{};if(::stat(path.substr(0,slash).c_str(),&dir)||!S_ISDIR(dir.st_mode)||dir.st_uid!=::geteuid()||(dir.st_mode&077))throw std::runtime_error("socket parent must be private and owned by user");
 Fd server{::socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0)};if(server.fd<0)throw std::runtime_error("socket failed");
 sockaddr_un addr{};addr.sun_family=AF_UNIX;std::memcpy(addr.sun_path,path.c_str(),path.size()+1);
 ::umask(0077);
 if(::bind(server.fd,reinterpret_cast<sockaddr*>(&addr),sizeof addr))throw std::runtime_error("bind failed (existing socket is never replaced)");
 SocketPath cleanup{path};
 struct sigaction sa{};sa.sa_handler=stop_handler;sigemptyset(&sa.sa_mask);
 if(sigaction(SIGINT,&sa,nullptr)||sigaction(SIGTERM,&sa,nullptr))throw std::runtime_error("signal handler failed");
 if(::listen(server.fd,8))throw std::runtime_error("listen failed");
 std::cout<<"RAVE_WORKER_READY CUDA rate="<<cfg.sampling_rate<<" latent="<<cfg.cropped_latent_size<<" context="<<context_mode<<std::endl;
 while(!stopping){
  Fd client{::accept4(server.fd,nullptr,nullptr,SOCK_CLOEXEC)};
  if(client.fd<0){if(errno==EINTR)continue;throw std::runtime_error("accept failed");}
  ucred peer{};socklen_t n=sizeof peer;if(::getsockopt(client.fd,SOL_SOCKET,SO_PEERCRED,&peer,&n)||peer.uid!=::geteuid())continue;
  try{serve(client.fd,model,context.get());}catch(const std::exception& e){std::cerr<<"RAVE_REQUEST_FAILED "<<e.what()<<std::endl;}
 }
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
