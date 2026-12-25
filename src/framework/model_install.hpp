#pragma once
// Explicit, bounded HTTPS downloads to a user-selected model library.
// The job owns its worker; the UI reads snapshots and explicitly applies
// verified files. Never called on an audio/render callback.
#include <curl/curl.h>
#include "framework/model_verify.hpp"
#include "engines/ddsp_manifest.hpp"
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
 // A null URL identifies a required, user-provisioned local asset.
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
// The instrument archive is provisioned separately. Require and verify all
// 11 instrument assets before downloading the standalone feature extractor.
inline constexpr Model ddsp_feature{
 "https://raw.githubusercontent.com/magenta/ddsp-vst/f2996e97f9469f3956a6b8e9d2d9b50b6555e1e9/models/pitch-detection/extract_features_micro.tflite",
 ddsp::feature_asset.filename,ddsp::feature_asset.bytes,ddsp::feature_asset.sha};
inline constexpr auto ddsp_set=[] {
 std::array<Model,std::size(ddsp::instruments)+1> models{};
 for(size_t i=0;i<std::size(ddsp::instruments);++i){
  const auto& asset=ddsp::instruments[i];
  models[i]={nullptr,asset.filename,asset.bytes,asset.sha};
 }
 models.back()=ddsp_feature;
 return models;
}();
// Verified Zipformer EN 20M int8 transducer set (stt_zipformer.hpp + tests/fixtures/zipformer-en-20m-int8.json).
inline constexpr Model zipformer_encoder{
 "https://huggingface.co/csukuangfj/sherpa-onnx-streaming-zipformer-en-20M-2023-02-17/resolve/d42f2d9f7ca24806fb667456a18a9f1b60f70d16/encoder-epoch-99-avg-1.int8.onnx",
 "encoder-epoch-99-avg-1.int8.onnx",42845182,"3810755ce7c3ab26b42a8bcf39d191308fa27fb0f53358823ba46141d03b7eb3"};
inline constexpr Model zipformer_decoder{
 "https://huggingface.co/csukuangfj/sherpa-onnx-streaming-zipformer-en-20M-2023-02-17/resolve/d42f2d9f7ca24806fb667456a18a9f1b60f70d16/decoder-epoch-99-avg-1.int8.onnx",
 "decoder-epoch-99-avg-1.int8.onnx",539499,"21e2a2acd961b3ac72f55be2f10f1a285e1b0b0ba010d7c0b6eab141411b163c"};
inline constexpr Model zipformer_joiner{
 "https://huggingface.co/csukuangfj/sherpa-onnx-streaming-zipformer-en-20M-2023-02-17/resolve/d42f2d9f7ca24806fb667456a18a9f1b60f70d16/joiner-epoch-99-avg-1.int8.onnx",
 "joiner-epoch-99-avg-1.int8.onnx",259572,"e085d73b593cf9b0707f370dbd656d58327d3fe36d80d849202ef81df02cb01e"};
inline constexpr Model zipformer_tokens{
 "https://huggingface.co/csukuangfj/sherpa-onnx-streaming-zipformer-en-20M-2023-02-17/resolve/d42f2d9f7ca24806fb667456a18a9f1b60f70d16/tokens.txt",
 "tokens.txt",5048,"49e3c2646595fd907228b3c6787069658f67b17377c60aeb8619c4551b2316fb"};
inline constexpr std::array<Model,4> zipformer_set{
 zipformer_encoder,zipformer_decoder,zipformer_joiner,zipformer_tokens};
enum class Phase{Idle,Running,Ready,Cancelled,Error};
struct Result{Phase phase=Phase::Idle;std::string detail,path;uint64_t bytes=0,total=0;};
inline bool initialize(){static const bool ok=curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK;return ok;}
inline bool verified(const fs::path& p,const Model& m,const std::atomic<bool>& cancel){
 return m.sha&&sound_crypto::verify_sha256(p,m.size,m.sha,&cancel);
}
class Job{
 mutable std::mutex mutex_;
 std::mutex control_;
 Result result_;
 std::atomic<bool> cancel_{false};
 std::atomic<uint64_t> bytes_{0};
 std::thread worker_;
 struct Transfer{Job* job;FILE* file;uint64_t limit;uint64_t file_bytes=0;};
 static size_t write(char* b,size_t size,size_t count,void* ptr){
  auto& t=*static_cast<Transfer*>(ptr);
  if(size&&count>SIZE_MAX/size)return 0;
  const size_t n=size*count;
  if(t.job->cancel_||n>t.limit-t.file_bytes)return 0;
  const size_t written=std::fwrite(b,1,n,t.file);t.file_bytes+=written;t.job->bytes_+=written;return written;
 }
 static int progress(void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t){return static_cast<Job*>(p)->cancel_?1:0;}
 void finish(Phase phase,std::string detail={},std::string path={}){
  std::lock_guard lock(mutex_);result_.phase=phase;result_.detail=std::move(detail);result_.path=std::move(path);
 }
 bool run_one(const Model& m,const fs::path& dir,fs::path& out_dest){
  auto fail=[&](std::string reason){finish(cancel_?Phase::Cancelled:Phase::Error,cancel_?"Cancelled":std::move(reason));return false;};
  if(cancel_)return fail("Cancelled");
  if(!dir.is_absolute()||!fs::is_directory(dir))return fail("Choose a writable model library");
  auto dest=dir/m.filename;
  std::error_code ec;
  // Existing valid local files are reused, never replaced.
  auto st=fs::symlink_status(dest,ec);
  if(fs::exists(st)){
   if(verified(dest,m,cancel_)&&!cancel_){bytes_+=m.size;out_dest=dest;return true;}
   return fail(std::string("Existing file is not qualified: ")+m.filename+"; choose another library or file");
  }
  if(!m.url)return fail(std::string("Missing required local model file: ")+m.filename+"; provision the instrument pack first");
  ec.clear();auto space=fs::space(dir,ec);
  if(ec||space.available<m.size+64*1024*1024)return fail("Not enough free space in model library");
  auto pattern=(dir/(".sound-model-"+std::string(m.filename)+".XXXXXX")).string();
  std::vector<char> tmp(pattern.begin(),pattern.end());tmp.push_back(0);
  int fd=mkostemp(tmp.data(),O_CLOEXEC);
  if(fd<0)return fail("Cannot create temporary model file");
  struct Temp{const char* p;~Temp(){unlink(p);}} cleanup{tmp.data()};
  FILE* file=fdopen(fd,"wb");
  if(!file){close(fd);return fail("Cannot open temporary model file");}
  auto close_file=[](FILE* f){if(f)fclose(f);};
  std::unique_ptr<FILE,decltype(close_file)> out(file,close_file);
  std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(curl_easy_init(),curl_easy_cleanup);
  if(!curl)return fail("Cannot initialize HTTPS transfer");
  Transfer t{this,file,m.size,0};auto* c=curl.get();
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
  if(result!=CURLE_OK||status!=200||!closed||t.file_bytes!=m.size)return fail("Download failed or returned unexpected bytes");
  if(!verified(tmp.data(),m,cancel_))return fail("Model checksum did not match");
  if(cancel_)return fail("Cancelled");
  // Linux atomic no-replace publication: another filter/download may win.
  if(syscall(SYS_renameat2,AT_FDCWD,tmp.data(),AT_FDCWD,dest.c_str(),RENAME_NOREPLACE)!=0){
   if(!verified(dest,m,cancel_))return fail("Cannot publish model without replacing an existing file");
  }
  out_dest=dest;
  return true;
 }
 void run(Model m,fs::path dir){
  fs::path dest;
  if(run_one(m,dir,dest))finish(Phase::Ready,"",dest.string());
 }
 void run_all(std::vector<Model> models,fs::path dir){
  for(const auto& m:models){
   fs::path dest;
   if(!run_one(m,dir,dest))return;
  }
  finish(Phase::Ready,"",dir.string());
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
 bool start_all(std::vector<Model> models,fs::path dir){
  if(models.empty())return false;
  uint64_t total=0;for(const auto& m:models)total+=m.size;
  std::lock_guard control(control_);
  {std::lock_guard lock(mutex_);if(result_.phase==Phase::Running)return false;}
  if(worker_.joinable())worker_.join();
  cancel_=false;bytes_=0;
  {std::lock_guard lock(mutex_);result_={Phase::Running,"","",0,total};}
  if(!initialize()){finish(Phase::Error,"HTTPS initialization failed");return false;}
  try{worker_=std::thread([this,models=std::move(models),dir=std::move(dir)]{try{run_all(models,dir);}catch(...){finish(cancel_?Phase::Cancelled:Phase::Error,"Model library or transfer error");}});}
  catch(...){finish(Phase::Error,"Cannot start download worker");return false;}
  return true;
 }
};
}
