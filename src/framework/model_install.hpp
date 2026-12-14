#pragma once
// Explicit, bounded HTTPS downloads to a user-selected model library.
// The job owns its worker; the UI reads snapshots and explicitly applies
// verified files. Never called on an audio/render callback.
#include <curl/curl.h>
#include <openssl/evp.h>
#include <atomic>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <linux/fs.h>
#include <sys/syscall.h>
namespace sound_model_install {
namespace fs=std::filesystem;
struct Model {
 const char* url;
 const char* filename;
 uint64_t size;
 const char* sha;
};
inline constexpr Model gtcrn{
 "https://github.com/k2-fsa/sherpa-onnx/releases/download/speech-enhancement-models/gtcrn_simple.onnx",
 "gtcrn_simple.onnx",535638,"e77603ac0c23dac3227dd2d7135b3a585cbee2679048aecfa886657d3ae1b534"};
inline constexpr Model rvc{
 "https://huggingface.co/audio-cpp/audio.cpp-gguf/resolve/46877f63ff8a2e4704b4925176a40e9b3e9d456e/RVC-GGUF/rvc-f16.gguf",
 "rvc-f16.gguf",1260187648,"09bd8f233e7ae82697826513c94d754c3904e58e30ad503b83437defccf99a72"};
enum class Phase{Idle,Running,Ready,Cancelled,Error};
struct Result{Phase phase=Phase::Idle;std::string detail,path;uint64_t bytes=0,total=0;};
inline bool initialize(){static const bool ok=curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK;return ok;}
inline bool verified(const fs::path& p,const Model& m,const std::atomic<bool>& cancel){
 std::error_code ec;
 if(!fs::is_regular_file(p,ec)||fs::file_size(p,ec)!=m.size||ec)return false;
 std::ifstream f(p,std::ios::binary);
 std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> md(EVP_MD_CTX_new(),EVP_MD_CTX_free);
 if(!f||!md||EVP_DigestInit_ex(md.get(),EVP_sha256(),nullptr)!=1)return false;
 std::array<char,65536> bytes{};uint64_t n=0;
 while(!cancel&&(f.read(bytes.data(),bytes.size())||f.gcount())){
  n+=uint64_t(f.gcount());if(n>m.size||EVP_DigestUpdate(md.get(),bytes.data(),size_t(f.gcount()))!=1)return false;
 }
 unsigned char digest[EVP_MAX_MD_SIZE];unsigned len=0;
 if(cancel||f.bad()||!f.eof()||n!=m.size||EVP_DigestFinal_ex(md.get(),digest,&len)!=1||len!=32)return false;
 std::string hex;for(unsigned i=0;i<len;++i){constexpr char d[]="0123456789abcdef";hex+=d[digest[i]>>4];hex+=d[digest[i]&15];}
 return hex==m.sha;
}
class Job{
 mutable std::mutex mutex_;
 std::mutex control_;
 Result result_;
 std::atomic<bool> cancel_{false};
 std::atomic<uint64_t> bytes_{0};
 std::thread worker_;
 struct Transfer{Job* job;FILE* file;uint64_t limit;};
 static size_t write(char* b,size_t size,size_t count,void* ptr){
  auto& t=*static_cast<Transfer*>(ptr);
  if(size&&count>SIZE_MAX/size)return 0;
  const size_t n=size*count;
  if(t.job->cancel_||n>t.limit-t.job->bytes_.load())return 0;
  const size_t written=std::fwrite(b,1,n,t.file);t.job->bytes_+=written;return written;
 }
 static int progress(void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t){return static_cast<Job*>(p)->cancel_?1:0;}
 void finish(Phase phase,std::string detail={},std::string path={}){
  std::lock_guard lock(mutex_);result_.phase=phase;result_.detail=std::move(detail);result_.path=std::move(path);
 }
 void run(Model m,fs::path dir){
  auto fail=[&](const char* reason){finish(cancel_?Phase::Cancelled:Phase::Error,cancel_?"Cancelled":reason);};
  if(cancel_){fail("Cancelled");return;}
  if(!dir.is_absolute()||!fs::is_directory(dir)){fail("Choose a writable model library");return;}
  auto dest=dir/m.filename;
  std::error_code ec;
  // Existing valid local files are reused, never replaced.
  auto st=fs::symlink_status(dest,ec);
  if(fs::exists(st)){
   if(verified(dest,m,cancel_)&&!cancel_){bytes_=m.size;finish(Phase::Ready,"",dest.string());}
   else fail("Existing file is not the qualified model; choose another library or file");
   return;
  }
  ec.clear();auto space=fs::space(dir,ec);
  if(ec||space.available<m.size+64*1024*1024){fail("Not enough free space in model library");return;}
  auto pattern=(dir/(".sound-model-"+std::string(m.filename)+".XXXXXX")).string();
  std::vector<char> tmp(pattern.begin(),pattern.end());tmp.push_back(0);
  int fd=mkostemp(tmp.data(),O_CLOEXEC);
  if(fd<0){fail("Cannot create temporary model file");return;}
  struct Temp{const char* p;~Temp(){unlink(p);}} cleanup{tmp.data()};
  FILE* file=fdopen(fd,"wb");
  if(!file){close(fd);fail("Cannot open temporary model file");return;}
  auto close_file=[](FILE* f){if(f)fclose(f);};
  std::unique_ptr<FILE,decltype(close_file)> out(file,close_file);
  std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(curl_easy_init(),curl_easy_cleanup);
  if(!curl){fail("Cannot initialize HTTPS transfer");return;}
  Transfer t{this,file,m.size};auto* c=curl.get();
  curl_easy_setopt(c,CURLOPT_URL,m.url);
  curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS_STR,"https");
  curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);curl_easy_setopt(c,CURLOPT_MAXREDIRS,5L);
  curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,2L);
  curl_easy_setopt(c,CURLOPT_FAILONERROR,1L);curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);
  curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,15L);curl_easy_setopt(c,CURLOPT_TIMEOUT,1800L);
  curl_easy_setopt(c,CURLOPT_LOW_SPEED_LIMIT,1024L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_TIME,30L);
  curl_easy_setopt(c,CURLOPT_MAXFILESIZE_LARGE,curl_off_t(m.size));
  curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,write);curl_easy_setopt(c,CURLOPT_WRITEDATA,&t);
  curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,progress);curl_easy_setopt(c,CURLOPT_XFERINFODATA,this);
  auto result=curl_easy_perform(c);
  long status=0;curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
  const bool closed=fclose(out.release())==0;
  if(result!=CURLE_OK||status!=200||!closed||bytes_!=m.size){fail("Download failed or returned unexpected bytes");return;}
  if(!verified(tmp.data(),m,cancel_)){fail("Model checksum did not match");return;}
  if(cancel_){fail("Cancelled");return;}
  // Linux atomic no-replace publication: another filter/download may win.
  if(syscall(SYS_renameat2,AT_FDCWD,tmp.data(),AT_FDCWD,dest.c_str(),RENAME_NOREPLACE)!=0){
   if(!verified(dest,m,cancel_)){fail("Cannot publish model without replacing an existing file");return;}
  }
  finish(Phase::Ready,"",dest.string());
 }
public:
 Job()=default;Job(const Job&)=delete;
 ~Job(){cancel();if(worker_.joinable())worker_.join();}
 void cancel(){cancel_=true;}
 Result snapshot()const{std::lock_guard lock(mutex_);auto r=result_;r.bytes=bytes_;return r;}
 bool start(Model m,fs::path dir){
  std::lock_guard control(control_);
  {std::lock_guard lock(mutex_);if(result_.phase==Phase::Running)return false;}
  if(worker_.joinable())worker_.join();
  cancel_=false;bytes_=0;
  {std::lock_guard lock(mutex_);result_={Phase::Running,"","",0,m.size};}
  if(!initialize()){finish(Phase::Error,"HTTPS initialization failed");return false;}
  try{worker_=std::thread([this,m,dir=std::move(dir)]{try{run(m,dir);}catch(...){finish(cancel_?Phase::Cancelled:Phase::Error,"Model library or transfer error");}});}
  catch(...){finish(Phase::Error,"Cannot start download worker");return false;}
  return true;
 }
};
}
