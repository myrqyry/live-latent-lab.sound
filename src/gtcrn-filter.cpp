#include <obs-module.h>
#include <callback/proc.h>
#include "engines/gtcrn.hpp"
#include "framework/fixed_delay_mono_pipeline.hpp"
#include "framework/rvc_streaming_resampler.hpp"
#include "framework/rt_wake.hpp"
#include <thread>
#include <mutex>
#include <chrono>
namespace {
using namespace sound_gtcrn;
enum Status{Loading,Ready,Error};
struct State {
 const uint32_t rate;
 const size_t block,model_block;
 stts::FixedDelayMonoPipeline pipeline;
 explicit State(uint32_t hz):rate(hz),block(hz==48000?host_hop:882),
  model_block(hz==48000?model_hop:320),
  pipeline(block,hz*120/1000,block,hz,hz,100.f/hz){}
 stts::RtWake wake;
 std::atomic<bool> stop{false},enabled{true},clear_dry{false};
 obs_source_t* source=nullptr;
 std::atomic<int> status{Loading};
 std::atomic<float> mix{1},ms{0};
 std::atomic<uint64_t> revision{0},hops{0};
 std::mutex mutex;
 std::string model;
 std::filesystem::path library;
 std::thread worker;
 bool started=false;
 uint64_t expected=0;
};
void run(State*s){
 while(!s->stop.load()){
  std::string model;uint64_t rev;
  {std::lock_guard lock(s->mutex);model=s->model;rev=s->revision.load();s->status=Loading;}
  auto current=[&]{return !s->stop.load()&&s->revision.load()==rev;};
  if(!s->enabled.load()){
   while(current()&&!s->enabled.load()){auto ticket=s->wake.sequence();if(current()&&!s->enabled.load())s->wake.wait(ticket,100);}
   continue;
  }
  try{
   Engine engine;
   if(!engine.open(s->library,model))throw std::runtime_error("Select the verified GTCRN model and Sherpa 2.0.4 runtime");
   rvc_stream::BlockResampler down(s->block,s->model_block),up(s->model_block,s->block);
   std::array<float,model_hop> input{},decoded{};
   // Admission exercises the exact recurrent path before capturing live PCM.
   const auto t=std::chrono::steady_clock::now();
   for(int i=0;i<6;++i)engine.feed(input.data(),decoded.data());
   if(std::chrono::steady_clock::now()-t>std::chrono::milliseconds(48))throw std::runtime_error("GTCRN warm inference exceeds processing budget");
   engine.reset();
   std::array<float,882> l{},r{},mono{};
   // 44.1 kHz: 882 host samples exactly equal 320 model samples.
   // Accumulate 256-sample neural hops independently of the rational
   // resampler block. Never round 705.6 host samples per neural hop.
   std::array<float,640> pending_in{},pending_out{};
   size_t in_count=0,out_count=0;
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
    }
    const auto& pcm=down.run(mono.data(),s->block);
    std::copy(pcm.begin(),pcm.end(),pending_in.begin()+in_count);in_count+=pcm.size();
    while(in_count>=model_hop){
     const auto n=engine.feed(pending_in.data(),decoded.data());
     in_count-=model_hop;
     std::move(pending_in.begin()+model_hop,pending_in.begin()+model_hop+in_count,pending_in.begin());
     if(n){
      std::copy_n(decoded.data(),n,pending_out.data()+out_count);out_count+=n;
      ++s->hops;
      if(out_count>=s->model_block){
       const auto& wet=up.run(pending_out.data(),s->model_block);
       if(!s->pipeline.write(wet.data()))break;
       out_count-=s->model_block;
       std::move(pending_out.begin()+s->model_block,pending_out.begin()+s->model_block+out_count,pending_out.begin());
      }
     }
    }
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
void defaults(obs_data_t*d){obs_data_set_default_double(d,"mix",1);}
void update(void*p,obs_data_t*d){
 auto*s=static_cast<State*>(p);
 const auto m=obs_data_get_double(d,"mix");s->mix=std::isfinite(m)?float(std::clamp(m,0.,1.)):0;
 std::string model=obs_data_get_string(d,"model");
 std::lock_guard lock(s->mutex);
 if(!s->revision.load()||s->model!=model){s->pipeline.fail();s->model=std::move(model);++s->revision;s->status=Loading;s->wake.notify();}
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
 obs_properties_add_text(pr,"note","Local CPU, verified GTCRN model only. 44.1/48 kHz mono/stereo host, mono wet. 120 ms buffered dry delay once ready, plus a small resampling phase offset on wet. Failure uses dry, not a cloud service.",OBS_TEXT_INFO);
 obs_properties_add_path(pr,"model","GTCRN ONNX model",OBS_PATH_FILE,"ONNX (*.onnx)",nullptr);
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
  auto s=std::make_unique<State>(rate);
  s->source=source;s->enabled=obs_source_enabled(source);
  s->library=std::filesystem::path(obs_get_module_binary_path(obs_current_module())).parent_path()/"stt-runtime/zipformer/libsound-zipformer-sherpa.so";
  update(s.get(),d);
  proc_handler_add(obs_source_get_proc_handler(source),"void sound_gtcrn_read_v1(out string status, out int hops, out int delay_ms, out float processing_ms, out int underruns)",snapshot,s.get());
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
 obs_source_info x{};x.id="lll.sound.gtcrn";x.type=OBS_SOURCE_TYPE_FILTER;x.output_flags=OBS_SOURCE_AUDIO;
 x.get_name=name;x.create=create;x.destroy=destroy;x.get_defaults=defaults;x.get_properties=props;x.update=update;x.filter_audio=audio;x.filter_add=attached;x.filter_remove=detached;
 obs_register_source(&x);
}
