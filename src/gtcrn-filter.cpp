#include <obs-module.h>
#include "framework/model_links.hpp"
#include "framework/model_install_obs.hpp"
#include <callback/proc.h>
#include "engines/gtcrn.hpp"
#include "framework/fixed_delay_mono_pipeline.hpp"
#include "framework/rvc_streaming_resampler.hpp"
#include "framework/rt_wake.hpp"
#include "interop/sound_signal_client.hpp"
#include <thread>
#include <mutex>
#include <chrono>
namespace {
using namespace sound_gtcrn;
enum Status{Loading,Ready,Error};
struct State {
 const uint32_t rate;
 const bool stereo_host;
 const size_t block,model_block;
 stts::FixedDelayMonoPipeline pipeline;
 explicit State(uint32_t hz,bool stereo):rate(hz),stereo_host(stereo),block(hz==48000?host_hop:882),
  model_block(hz==48000?model_hop:320),
  pipeline(block,hz*120/1000,block,hz,hz,100.f/hz,stereo){}
 stts::RtWake wake;
 std::atomic<bool> stop{false},enabled{true},clear_dry{false};
 obs_source_t* source=nullptr;
 sound_model_install::Controls install{sound_model_install::gtcrn,"gtcrn","GTCRN"};
 std::atomic<int> status{Loading};
 std::atomic<float> mix{1},ms{0};
 std::atomic<uint64_t> revision{0},hops{0};
 std::mutex mutex;
 std::string model;
 bool independent_stereo=false;
 std::filesystem::path library;
 std::thread worker;
 bool started=false;
 uint64_t expected=0;
};
// Each channel owns all recurrent state and both rational resamplers.
// At 44.1 kHz, 320 model samples per host block are bridged to 256
// sample neural hops. A host block can yield up to two output blocks.
class Channel {
 Engine engine_;
 rvc_stream::BlockResampler down_,up_;
 const size_t block_,model_block_;
 std::array<float,640> pending_in_{},pending_out_{};
 std::array<float,model_hop> decoded_{};
 std::array<float,2*882> wet_{};
 size_t in_count_=0,out_count_=0;
public:
 Channel(const State& s):down_(s.block,s.model_block),up_(s.model_block,s.block),
  block_(s.block),model_block_(s.model_block){}
 bool open(const std::filesystem::path& library,const std::string& model){return engine_.open(library,model);}
 void warm(){
  std::array<float,model_hop> input{};
  for(int i=0;i<6;++i)engine_.feed(input.data(),decoded_.data());
  engine_.reset();
 }
 const float* output()const{return wet_.data();}
 size_t process(const float* input,size_t& hops){
  size_t produced=0;
  const auto& pcm=down_.run(input,block_);
  if(pcm.size()>pending_in_.size()-in_count_)throw std::runtime_error("GTCRN input accumulator overflow");
  std::copy(pcm.begin(),pcm.end(),pending_in_.begin()+in_count_);in_count_+=pcm.size();
  while(in_count_>=model_hop){
   const auto n=engine_.feed(pending_in_.data(),decoded_.data());
   in_count_-=model_hop;
   std::move(pending_in_.begin()+model_hop,pending_in_.begin()+model_hop+in_count_,pending_in_.begin());
   if(n){
    if(n>pending_out_.size()-out_count_)throw std::runtime_error("GTCRN output accumulator overflow");
    std::copy_n(decoded_.data(),n,pending_out_.data()+out_count_);out_count_+=n;
    ++hops;
    if(out_count_>=model_block_){
     if(block_>wet_.size()-produced)throw std::runtime_error("GTCRN host block overflow");
     const auto& wet=up_.run(pending_out_.data(),model_block_);
     std::copy(wet.begin(),wet.end(),wet_.begin()+produced);produced+=block_;
     out_count_-=model_block_;
     std::move(pending_out_.begin()+model_block_,pending_out_.begin()+model_block_+out_count_,pending_out_.begin());
    }
   }
  }
  return produced;
 }
};
void run(State*s){
 while(!s->stop.load()){
  std::string model;uint64_t rev;bool stereo;
  {std::lock_guard lock(s->mutex);model=s->model;stereo=s->independent_stereo;rev=s->revision.load();s->status=Loading;}
  auto current=[&]{return !s->stop.load()&&s->revision.load()==rev;};
  if(!s->enabled.load()){
   while(current()&&!s->enabled.load()){auto ticket=s->wake.sequence();if(current()&&!s->enabled.load())s->wake.wait(ticket,100);}
   continue;
  }
  try{
   Channel left(*s);
   std::unique_ptr<Channel> right=stereo?std::make_unique<Channel>(*s):nullptr;
   if(!left.open(s->library,model)||(right&&!right->open(s->library,model)))
    throw std::runtime_error("Select the verified GTCRN model and Sherpa 2.0.4 runtime");
   // Both engines must meet the same aggregate six-hop admission budget.
   const auto t=std::chrono::steady_clock::now();
   left.warm();if(right)right->warm();
   if(std::chrono::steady_clock::now()-t>std::chrono::milliseconds(48))
    throw std::runtime_error("GTCRN warm inference exceeds processing budget");
   std::array<float,882> l{},r{},mono{};
   {std::lock_guard lock(s->mutex);
    if(!current())continue;
    if(!s->pipeline.restart())throw std::runtime_error("GTCRN restart failed");
    s->status=Ready;
   }
   while(current()&&!s->pipeline.failed()){
    auto ticket=s->wake.sequence();
    if(!s->pipeline.worker_prepare()||!s->pipeline.read(l.data(),r.data(),s->block)){s->wake.wait(ticket,50);continue;}
    const auto begin=std::chrono::steady_clock::now();
    for(size_t i=0;i<s->block;++i){
     if(!std::isfinite(l[i])||!std::isfinite(r[i]))throw std::runtime_error("Invalid input PCM");
     mono[i]=std::clamp(.5f*l[i]+.5f*r[i],-1.f,1.f);
     l[i]=std::clamp(l[i],-1.f,1.f);r[i]=std::clamp(r[i],-1.f,1.f);
    }
    size_t lh=0,rh=0;
    const size_t frames=left.process(stereo?l.data():mono.data(),lh);
    if(right){
     const size_t other=right->process(r.data(),rh);
     if(lh!=rh||frames!=other)throw std::runtime_error("GTCRN channel geometry mismatch");
    }
    bool published=true;
    for(size_t offset=0;offset<frames;offset+=s->block){
     published=right?s->pipeline.write_stereo(left.output()+offset,right->output()+offset):
                     s->pipeline.write(left.output()+offset);
     if(!published)break;
    }
    if(!published)break;
    s->hops+=lh;
    s->ms=float(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
   }
  }catch(const std::exception&e){if(current())blog(LOG_WARNING,"[Sound/GTCRN] %s",e.what());}
  {std::lock_guard lock(s->mutex);if(!current())continue;s->pipeline.fail();s->status=Error;}
  while(current()){auto ticket=s->wake.sequence();if(current())s->wake.wait(ticket,100);}
 }
}
void set_enabled(State*s,bool enabled){
 std::lock_guard lock(s->mutex);
 s->enabled=enabled;s->pipeline.fail();s->clear_dry=true;
 ++s->revision;s->status=Loading;s->wake.notify();
}
void enabled_changed(void*p,calldata_t*d){set_enabled(static_cast<State*>(p),calldata_bool(d,"enabled"));}
void attached(void*p,obs_source_t*){auto*s=static_cast<State*>(p);set_enabled(s,obs_source_enabled(s->source));}
void detached(void*p,obs_source_t*){set_enabled(static_cast<State*>(p),false);}
const char* name(void*){return "lll.sound GTCRN Speech Enhancement (experimental)";}
void defaults(obs_data_t*d){obs_data_set_default_double(d,"mix",1);obs_data_set_default_bool(d,"independent_stereo",false);}
void update(void*p,obs_data_t*d){
 auto*s=static_cast<State*>(p);
 const auto m=obs_data_get_double(d,"mix");s->mix=std::isfinite(m)?float(std::clamp(m,0.,1.)):0;
 std::string model=obs_data_get_string(d,"model");
 const bool stereo=s->stereo_host&&obs_data_get_bool(d,"independent_stereo");
 std::lock_guard lock(s->mutex);
 if(!s->revision.load()||s->model!=model||s->independent_stereo!=stereo){s->independent_stereo=stereo;s->pipeline.fail();s->model=std::move(model);++s->revision;s->status=Loading;s->wake.notify();}
}
bool retry(obs_properties_t*,obs_property_t*,void*p){
 auto*s=static_cast<State*>(p);if(!s)return false;
 std::lock_guard lock(s->mutex);s->pipeline.fail();++s->revision;s->status=Loading;s->wake.notify();return true;
}
void snapshot(void*p,calldata_t*d){
 auto*s=static_cast<State*>(p);const auto status=s->status.load();
 calldata_set_string(d,"status",!s->enabled.load()?"disabled":status==Loading?"loading":status==Ready&&!s->pipeline.failed()?"ready":"error");
 calldata_set_int(d,"hops",s->hops.load());calldata_set_int(d,"delay_ms",120);
 calldata_set_float(d,"processing_ms",s->ms.load());
 calldata_set_int(d,"underruns",s->pipeline.wet_underruns());
}
bool refresh(obs_properties_t*p,obs_property_t*,void*ptr){
 auto*s=static_cast<State*>(ptr);if(!s)return false;
 const auto state=s->status.load();const char*status=!s->enabled.load()?"disabled":state==Loading?"loading":state==Ready&&!s->pipeline.failed()?"ready":"error — dry bypass; retry or choose model";
 std::string label=std::string("Status: ")+status;
 obs_property_set_description(obs_properties_get(p,"status"),label.c_str());return true;
}
obs_properties_t*props(void*p){
 auto*pr=obs_properties_create();
 obs_properties_add_text(pr,"note","Local CPU, verified GTCRN model only. 44.1/48 kHz mono/stereo host, mono or independent stereo wet. 120 ms buffered dry delay once ready, plus a small resampling phase offset on wet. Failure uses dry, not a cloud service.",OBS_TEXT_INFO);
 sound_model_links::responsibility(pr);
 sound_model_links::add(pr,"download_model","Download verified GTCRN model (523 KiB)",
  "https://github.com/k2-fsa/sherpa-onnx/releases/download/speech-enhancement-models/gtcrn_simple.onnx");
 obs_properties_add_text(pr,"model_note","Select the downloaded gtcrn_simple.onnx below. The filter verifies its exact SHA-256 before loading.",OBS_TEXT_INFO);
 sound_model_install::Controls::properties(pr,p?&static_cast<State*>(p)->install:nullptr);
 obs_properties_add_path(pr,"model","GTCRN ONNX model",OBS_PATH_FILE,"ONNX (*.onnx)",sound_preferences::model_directory("gtcrn","GTCRN").c_str());
 auto* stereo=obs_properties_add_bool(pr,"independent_stereo","Independent stereo (two models)");
 if(p&&!static_cast<State*>(p)->stereo_host)obs_property_set_enabled(stereo,false);
 obs_properties_add_float_slider(pr,"mix","Wet / dry",0,1,.01);
 obs_properties_add_text(pr,"status","Status: choose verified model",OBS_TEXT_INFO);
 obs_properties_add_button2(pr,"refresh","Refresh status",refresh,p);
 obs_properties_add_button2(pr,"retry","Retry model",retry,p);
 if(p)refresh(pr,nullptr,p);
 return pr;
}
void*create(obs_data_t*d,obs_source_t*source){
 auto*a=obs_get_audio();if(!a)return nullptr;
 const auto rate=audio_output_get_sample_rate(a);if(rate!=48000&&rate!=44100)return nullptr;
 const auto ch=audio_output_get_channels(a);if(ch!=1&&ch!=2)return nullptr;
 try{
  auto s=std::make_unique<State>(rate,ch==2);
  s->source=source;s->install.source=source;s->enabled=obs_source_enabled(source);
  s->library=std::filesystem::path(obs_get_module_binary_path(obs_current_module())).parent_path()/"stt-runtime/zipformer/libsound-zipformer-sherpa.so";
  update(s.get(),d);
  proc_handler_add(obs_source_get_proc_handler(source),"void sound_gtcrn_read_v1(out string status, out int hops, out int delay_ms, out float processing_ms, out int underruns)",snapshot,s.get());
  sound_signals::register_filter_telemetry(source,[](void*p,calldata_t*c){
   auto*s=static_cast<State*>(p);const auto status=s->status.load();
   const char* label=!s->enabled.load()?"disabled":status==Loading?"loading":status==Ready&&!s->pipeline.failed()?"ready":"error";
   sound_signals::write_filter_telemetry(c,{label,static_cast<int64_t>(s->hops.load()),s->ms.load(),120,
    static_cast<int64_t>(s->pipeline.input_overflows()),static_cast<int64_t>(s->pipeline.wet_underruns()),
    static_cast<int64_t>(s->pipeline.wet_overflows()),0});
  },s.get());
  signal_handler_connect(obs_source_get_signal_handler(source),"enable",enabled_changed,s.get());
  try{s->worker=std::thread(run,s.get());}
  catch(...){signal_handler_disconnect(obs_source_get_signal_handler(source),"enable",enabled_changed,s.get());throw;}
  return s.release();
 }catch(...){return nullptr;}
}
void destroy(void*p){auto*s=static_cast<State*>(p);signal_handler_disconnect(obs_source_get_signal_handler(s->source),"enable",enabled_changed,s);s->stop=true;s->pipeline.fail();s->wake.notify();if(s->worker.joinable())s->worker.join();delete s;}
obs_audio_data*audio(void*p,obs_audio_data*a){
 auto*s=static_cast<State*>(p);
 if(!a||!a->data[0]||!a->frames||!s->enabled.load())return a;
 if(s->clear_dry.exchange(false)){s->pipeline.clear_dry_history();s->expected=0;}
 if(!s->started){if(s->status.load()!=Ready)return a;s->started=true;}
 if(s->expected&&(a->timestamp>s->expected?a->timestamp-s->expected:s->expected-a->timestamp)>50000000){
  s->pipeline.fail();s->pipeline.clear_dry_history();s->wake.notify();
 }
 s->expected=a->timestamp+uint64_t(a->frames)*1000000000/s->rate;
 const auto failed=s->pipeline.failed();
 s->pipeline.process(reinterpret_cast<float*>(a->data[0]),reinterpret_cast<float*>(a->data[1]),a->frames,s->mix.load());
 if((!failed&&s->pipeline.failed())||s->pipeline.input_ready())s->wake.notify();
 return a;
}
}
void register_sound_gtcrn(){
 sound_model_install::initialize();
 obs_source_info x{};x.id="lll.sound.gtcrn";x.type=OBS_SOURCE_TYPE_FILTER;x.output_flags=OBS_SOURCE_AUDIO;
 x.get_name=name;x.create=create;x.destroy=destroy;x.get_defaults=defaults;x.get_properties=props;x.update=update;x.filter_audio=audio;x.filter_add=attached;x.filter_remove=detached;
 obs_register_source(&x);
}
