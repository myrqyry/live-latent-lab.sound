#include <obs-module.h>
#include "framework/model_links.hpp"
#include <media-io/audio-io.h>
#include <array>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <memory>
#include "framework/rave_pipeline.hpp"
#include "framework/rave_client.hpp"
#include "framework/rave_modulation.hpp"
#include "framework/rave_midi.hpp"
#include "framework/stem-managed-worker.hpp"
#include "framework/preferences.hpp"
#include "framework/rt_wake.hpp"
namespace {
using namespace sound_rave;
enum class Status { Waiting, Loading, Ready, Failed };
struct Config {
 bool managed=false,context=false;
 std::string path,helper,model;
 bool operator==(const Config& o)const{return managed==o.managed&&context==o.context&&path==o.path&&helper==o.helper&&model==o.model;}
};
struct Filter {
 std::unique_ptr<Pipeline> pipeline=std::make_unique<Pipeline>();
 uint32_t sample_rate=rate;
 std::atomic<bool> stop{false},ready{false};
 stts::RtWake wake;
 // Sequentially consistent entry guard: after ready=false, new callbacks
 // cannot access the pipeline; the worker waits out callbacks already inside.
 std::atomic<unsigned> callbacks{0};
 Client client{stop};
 std::atomic<float> mix{1},width{0},lfo_rate{.25f},lfo_depth{0};
 std::atomic<int> lfo_shape{0},lfo_axis{0};
 std::atomic<bool> midi_enabled{false};
 std::atomic<int> midi_channel{0},midi_base{20};
 std::atomic<float> midi_depth{3};
 std::array<std::atomic<float>,8> latent{};
 std::mutex control;
 Config config;
 std::atomic<uint64_t> revision{0};
 std::atomic<Status> status{Status::Waiting};
 std::thread worker;
};
const char* name(void*){return "lll.sound RAVE Latent Morph (experimental)";}
std::string key(size_t i){return "latent_"+std::to_string(i);}
float setting(obs_data_t* s,const char* k,float lo,float hi,float fallback){
 double x=obs_data_get_double(s,k);return std::isfinite(x)?float(std::clamp(x,double(lo),double(hi))):fallback;
}
void defaults(obs_data_t* s){
 obs_data_set_default_double(s,"mix",1);
 obs_data_set_default_double(s,"width",0);
 obs_data_set_default_double(s,"lfo_rate",.25);
 obs_data_set_default_bool(s,"managed",true);
 obs_data_set_default_int(s,"midi_channel",1);
 obs_data_set_default_int(s,"midi_base",20);
 obs_data_set_default_double(s,"midi_depth",3);
 // Installed private worker is optional; never assume a model path.
 char* helper=obs_module_file("rave-worker/sound-rave-worker");
 if(helper&&access(helper,X_OK)==0)obs_data_set_default_string(s,"helper",helper);
 bfree(helper);
#ifdef SOUND_RAVE_CONTEXT
 char* context_helper=obs_module_file("rave-worker/sound-rave-context-worker");
 if(context_helper&&access(context_helper,X_OK)==0)obs_data_set_default_string(s,"context_helper",context_helper);
 bfree(context_helper);
#endif
 if(const char* dir=std::getenv("XDG_RUNTIME_DIR")){
  std::string path=std::string(dir)+"/lll-sound-rave.sock";obs_data_set_default_string(s,"socket_path",path.c_str());
 }
 for(size_t i=0;i<8;++i)obs_data_set_default_double(s,key(i).c_str(),0);
}
void restart_locked(Filter& f){
 f.ready=false;
 f.status=Status::Waiting;
 ++f.revision;
 f.client.cancel();
 f.wake.notify();
}
void update(void* p,obs_data_t* s){
 auto& f=*static_cast<Filter*>(p);f.mix=setting(s,"mix",0,1,1);f.width=setting(s,"width",0,1,0);
 f.lfo_rate=setting(s,"lfo_rate",.01f,1,.25f);f.lfo_depth=setting(s,"lfo_depth",0,3,0);
 f.lfo_shape=int(std::clamp<int64_t>(obs_data_get_int(s,"lfo_shape"),0,2));
 f.lfo_axis=int(std::clamp<int64_t>(obs_data_get_int(s,"lfo_axis"),0,7));
 f.midi_enabled=obs_data_get_bool(s,"midi_enabled");
 f.midi_channel=int(std::clamp<int64_t>(obs_data_get_int(s,"midi_channel"),1,16))-1;
 f.midi_base=int(std::clamp<int64_t>(obs_data_get_int(s,"midi_base"),0,120));
 f.midi_depth=setting(s,"midi_depth",0,3,3);
 for(size_t i=0;i<8;++i)f.latent[i]=setting(s,key(i).c_str(),-3,3,0);
 // Keep legacy manually configured sockets in external mode, while new
 // filters default to the packaged, automatically started private worker.
 if(!obs_data_has_user_value(s,"managed")&&obs_data_has_user_value(s,"socket_path")&&*obs_data_get_string(s,"socket_path"))
  obs_data_set_bool(s,"managed",false);
 Config c{obs_data_get_bool(s,"managed"),obs_data_get_bool(s,"context_mode"),obs_data_get_string(s,"socket_path"),sound_preferences::runtime_value(s,obs_data_get_bool(s,"context_mode")?"rave_context_helper":"rave_helper",obs_data_get_bool(s,"context_mode")?"context_helper":"helper"),obs_data_get_string(s,"model")};
 std::lock_guard<std::mutex> lock(f.control);
 if(!(f.config==c)){f.config=std::move(c);restart_locked(f);}
 else f.wake.notify();
}
bool retry(obs_properties_t*,obs_property_t*,void* data){
 if(!data)return false;
 auto& f=*static_cast<Filter*>(data);std::lock_guard<std::mutex> lock(f.control);restart_locked(f);return true;
}
const char* status_text(Status s){
 switch(s){
 case Status::Waiting:return "Waiting for local configuration";
 case Status::Loading:return "Loading local CUDA model";
 case Status::Ready:return "Worker ready (buffering / processing)";
 case Status::Failed:return "Worker or audio deadline failed; check OBS log and retry";
 }
 return "";
}
bool refresh_status(obs_properties_t* p,obs_property_t*,void* data){
 if(!data)return false;
 obs_property_set_description(obs_properties_get(p,"status"),status_text(static_cast<Filter*>(data)->status.load()));
 return true;
}
bool mode_changed(obs_properties_t* p,obs_property_t*,obs_data_t* s){
 const bool managed=obs_data_get_bool(s,"managed");
#ifdef SOUND_RAVE_CONTEXT
 const bool context=managed&&obs_data_get_bool(s,"context_mode");
 obs_property_set_visible(obs_properties_get(p,"context_mode"),managed);
 obs_property_set_visible(obs_properties_get(p,"context_helper"),context);
 obs_property_set_enabled(obs_properties_get(p,"width"),!managed||!obs_data_get_bool(s,"context_mode"));
#else
 obs_property_set_visible(obs_properties_get(p,"context_mode"),false);
 obs_property_set_visible(obs_properties_get(p,"context_helper"),false);
#endif
 obs_property_set_visible(obs_properties_get(p,"helper"),managed&&!obs_data_get_bool(s,"context_mode"));
 obs_property_set_visible(obs_properties_get(p,"model"),managed);
 obs_property_set_visible(obs_properties_get(p,"socket_path"),!managed);
 const auto shared=sound_preferences::RuntimeOverrides::read();
 shared.hide(p,"rave_helper","helper");shared.hide(p,"rave_context_helper","context_helper");
 return true;
}
obs_properties_t* properties(void* data){
 auto* p=obs_properties_create();
 obs_properties_add_text(p,"status",status_text(data?static_cast<Filter*>(data)->status.load():Status::Waiting),OBS_TEXT_INFO);
 auto* managed=obs_properties_add_bool(p,"managed","Start private worker automatically");
 obs_property_set_modified_callback(managed,mode_changed);
 auto* context=obs_properties_add_bool(p,"context_mode","Experimental low latency context (48 kHz, magnets_z8 only; wet mono)");
#ifdef SOUND_RAVE_CONTEXT
 obs_property_set_modified_callback(context,mode_changed);
#else
 obs_property_set_visible(context,false);
#endif
 obs_properties_add_path(p,"helper","Local RAVE worker executable",OBS_PATH_FILE,"All files (*.*)",sound_preferences::directory(true).c_str());
 auto* context_path=obs_properties_add_path(p,"context_helper","Shape-stable CUDA context worker",OBS_PATH_FILE,"All files (*.*)",sound_preferences::directory(true).c_str());
#ifndef SOUND_RAVE_CONTEXT
 obs_property_set_visible(context_path,false);
#else
 (void)context_path;
#endif
 const auto shared=sound_preferences::RuntimeOverrides::read();
 shared.hide(p,"rave_helper","helper");shared.hide(p,"rave_context_helper","context_helper");
 sound_model_links::responsibility(p);
 sound_model_links::add(p,"download_models","Browse upstream RAVE models (noncommercial)",
  "https://huggingface.co/Intelligent-Instruments-Lab/rave-models/tree/c25a03d625840c40cd3a48779ed72f2a1947d7b4");
 sound_model_links::add(p,"model_setup","RAVE model conversion and setup",
  "https://github.com/myrqyry/live-latent-lab.sound/blob/main/docs/rave.md");
 obs_properties_add_text(p,"model_download_note","Choose trusted weights only. The qualified magnets_b2048_r48000_z8.ts requires conversion to config.json and model.safetensors. CC-BY-NC-4.0: not for commercial broadcasts.",OBS_TEXT_INFO);
 obs_properties_add_path(p,"model","Converted RAVE model directory",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("rave","RAVE").c_str());
 obs_properties_add_text(p,"socket_path","External worker socket (manual mode)",OBS_TEXT_DEFAULT);
 obs_properties_add_button2(p,"retry","Retry / restart worker",retry,data);
 obs_properties_add_button2(p,"refresh_status","Refresh worker status",refresh_status,data);
 obs_properties_add_float_slider(p,"mix","Wet mix",0,1,0.01);
 obs_properties_add_float_slider(p,"width","Stereo width",0,1,0.01);
 for(size_t i=0;i<8;++i){auto label="Latent "+std::to_string(i+1);obs_properties_add_float_slider(p,key(i).c_str(),label.c_str(),-3,3,0.01);}
 auto* shape=obs_properties_add_list(p,"lfo_shape","LFO shape",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
 obs_property_list_add_int(shape,"Off",0);obs_property_list_add_int(shape,"Sine",1);obs_property_list_add_int(shape,"Triangle",2);
 auto* axis=obs_properties_add_list(p,"lfo_axis","LFO destination",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
 for(size_t i=0;i<8;++i){auto label="Latent "+std::to_string(i+1);obs_property_list_add_int(axis,label.c_str(),i);}
 obs_properties_add_float_slider(p,"lfo_rate","LFO frequency (Hz)",.01,1,.01);
 obs_properties_add_float_slider(p,"lfo_depth","LFO depth",0,3,.01);
 auto* midi=obs_properties_add_bool(p,"midi_enabled","Enable ALSA MIDI CC input");
#ifndef SOUND_RAVE_WITH_ALSA
 obs_property_set_enabled(midi,false);
 obs_properties_add_text(p,"midi_note","ALSA MIDI unavailable in this build",OBS_TEXT_INFO);
#else
 (void)midi;
 obs_properties_add_text(p,"midi_note","Connect a controller to lll.sound RAVE / Latent CC in your MIDI patchbay. Eight consecutive CCs add bipolar latent offsets (64 = centre).",OBS_TEXT_INFO);
#endif
 obs_properties_add_int(p,"midi_channel","MIDI channel",1,16,1);
 obs_properties_add_int(p,"midi_base","First CC (8 consecutive controls)",0,120,1);
 obs_properties_add_float_slider(p,"midi_depth","MIDI modulation depth",0,3,.01);
#ifdef SOUND_RAVE_CONTEXT
 obs_properties_add_text(p,"info","Buffered delay 24576 samples (557/512 ms); experimental context 4096 samples (85.3 ms) at 48 kHz only, wet mono. Model loading and failure are silent. Use only weights licensed for your intended use.",OBS_TEXT_INFO);
#else
 obs_properties_add_text(p,"info","44.1 or 48 kHz stereo. Fixed 24576-sample delay (557/512 ms) after worker readiness. Model loading and failure are silent. Use only model weights licensed for your intended use. Wet signal uses mono analysis and synthesized stereo.",OBS_TEXT_INFO);
#endif
 return p;
}
void run(Filter* f){
 std::vector<float> l(window),r(window),a(window),b(window);
 uint64_t handled=0;bool first=true;
 while(!f->stop.load()){
  const uint64_t ticket=f->wake.sequence();
  Config c;uint64_t rev;
  {std::lock_guard<std::mutex> lock(f->control);rev=f->revision.load();c=f->config;}
  if(!first&&rev==handled){if(!f->stop.load())f->wake.wait(ticket,100);continue;}
  bool initial=first;first=false;handled=rev;
  auto current=[&]{return !f->stop.load()&&f->revision.load()==rev;};
  auto set_status=[&](Status s){std::lock_guard<std::mutex> lock(f->control);if(current())f->status=s;};
  stts::StemManagedWorker child;
  std::string path=c.path;
#ifndef SOUND_RAVE_CONTEXT
  if(c.context){set_status(Status::Failed);blog(LOG_WARNING,"[Sound RAVE] Context experiment not enabled in this build");continue;}
#endif
  if(c.context&&(!c.managed||f->sample_rate!=rate)){set_status(Status::Failed);blog(LOG_WARNING,"[Sound RAVE] Context requires managed worker and 48 kHz");continue;}
  if(c.managed){
   if(c.model.empty()||c.helper.empty())continue;
   set_status(Status::Loading);
   if(!child.start_rave(c.helper,c.model,c.context)||!child.wait_ready(current,std::chrono::seconds(20))){
    if(current()){set_status(Status::Failed);blog(LOG_WARNING,"[Sound RAVE] Worker could not start; check executable, model files and CUDA: %s",child.error().c_str());}
    continue;
   }
   path=child.path();
   blog(LOG_INFO,"SOUND_RAVE_MANAGED_READY pid=%ld",long(child.pid()));
  }else if(path.empty()||path.size()>=sizeof(sockaddr_un{}.sun_path)){set_status(Status::Failed);continue;}
  {
   std::lock_guard<std::mutex> lock(f->control);
   if(!current())continue;
   // The initial external-mode pipeline already accepts audio at creation.
   if(!initial||c.managed||!f->ready.load()){
    f->ready=false;
    while(f->callbacks.load()!=0)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    f->pipeline=std::make_unique<Pipeline>(c.context);
   }
   f->ready=true;f->status=Status::Ready;
   blog(LOG_INFO,"SOUND_RAVE_ACTIVE delay_frames=%zu context=%d rate=%u",f->pipeline->delay_frames(),int(c.context),f->sample_rate);
  }
  uint32_t seq=0;Lfo lfo;
#ifdef SOUND_RAVE_WITH_ALSA
  MidiPort midi;MidiMapping midi_mapping;
  bool last_enabled=false;int last_channel=-1,last_base=-1;
#endif
  while(current()&&f->pipeline->ok()){
   if(c.managed&&!child.alive())break;
#ifdef SOUND_RAVE_WITH_ALSA
   const bool enabled=f->midi_enabled.load();
   const int channel=f->midi_channel.load(),base=f->midi_base.load();
   if(enabled!=last_enabled){
    midi_mapping.reset();
    if(enabled){
     if(midi.open())blog(LOG_INFO,"SOUND_RAVE_MIDI_PORT client=%d port=%d",midi.client(),midi.port());
     else blog(LOG_WARNING,"[Sound RAVE] ALSA MIDI input unavailable; toggle MIDI to retry");
    }else midi.close();
    last_enabled=enabled;
   }
   if(channel!=last_channel||base!=last_base){midi_mapping.reset();last_channel=channel;last_base=base;}
   if(enabled)midi.drain(midi_mapping,channel,base);
#endif
   const uint64_t ticket=f->wake.sequence();
   if(!f->pipeline->next(l.data(),r.data())){if(current()&&f->pipeline->ok())f->wake.wait(ticket,100);continue;}
   Request req;req.sequence=seq++;req.sample_rate=f->sample_rate;req.mix=f->mix.load();req.width=c.context?0:f->width.load();req.count=c.context?context_frames:frames;
   for(size_t i=0;i<8;++i){
    req.latent[i]=f->latent[i].load();
#ifdef SOUND_RAVE_WITH_ALSA
    if(enabled)req.latent[i]+=midi_mapping.offset(i,f->midi_depth.load());
#endif
   }
   const int axis=f->lfo_axis.load();
   req.latent[axis]+=lfo.offset(f->lfo_shape.load(),f->lfo_rate.load(),f->lfo_depth.load(),f->sample_rate,f->pipeline->hop_frames());
   for(float& x:req.latent)x=modulated_latent(x,0);
   if(!f->client.exchange(path,req,l.data(),r.data(),a.data(),b.data())||!current()||!f->pipeline->publish(a.data(),b.data()))break;
  }
  {std::lock_guard<std::mutex> lock(f->control);if(current()){
   f->ready=false;f->status=Status::Failed;blog(LOG_WARNING,"[Sound RAVE] Worker or deadline failure; retry available");
  }}
 }
}
void* create(obs_data_t* s,obs_source_t*){
 auto* audio=obs_get_audio();
 if(!audio||!supported_rate(audio_output_get_sample_rate(audio))||audio_output_get_channels(audio)!=2){blog(LOG_WARNING,"[Sound RAVE] Requires 44.1 or 48 kHz stereo");return nullptr;}
 try{
  auto f=std::make_unique<Filter>();f->sample_rate=audio_output_get_sample_rate(audio);
  update(f.get(),s);
  f->ready=!f->config.context&&!f->config.managed&&!f->config.path.empty()&&f->config.path.size()<sizeof(sockaddr_un{}.sun_path);
  f->worker=std::thread([](Filter* f){try{run(f);}catch(const std::exception& e){f->ready=false;f->status=Status::Failed;blog(LOG_ERROR,"[Sound RAVE] %s",e.what());}},f.get());
  blog(LOG_INFO,"SOUND_RAVE_FILTER rate=%u",f->sample_rate);
  return f.release();
 }catch(...){return nullptr;}
}
void destroy(void* p){auto* f=static_cast<Filter*>(p);if(!f)return;f->stop=true;f->ready=false;f->client.cancel();f->wake.notify();if(f->worker.joinable())f->worker.join();delete f;}
obs_audio_data* process(void* p,obs_audio_data* a){
 if(!p||!a||!a->frames)return a;
 auto& f=*static_cast<Filter*>(p);
 struct Guard{std::atomic<unsigned>& n;Guard(std::atomic<unsigned>& c):n(c){++n;}~Guard(){--n;}} guard(f.callbacks);
 const bool ready=f.ready.load();
 if(!ready||!a->data[0]||!a->data[1]){
  if(ready&&(!a->data[0]||!a->data[1])){f.pipeline->invalidate();f.wake.notify();}
  for(auto* ch:a->data)if(ch)std::fill_n(reinterpret_cast<float*>(ch),a->frames,0.f);
  return a;
 }
 f.pipeline->process(reinterpret_cast<float*>(a->data[0]),reinterpret_cast<float*>(a->data[1]),a->frames);
 f.wake.notify();
 for(size_t i=2;i<MAX_AUDIO_CHANNELS;++i)if(a->data[i])std::fill_n(reinterpret_cast<float*>(a->data[i]),a->frames,0.f);
 return a;
}
}
void register_sound_rave(){
 obs_source_info i{};i.id="lll.sound.rave_filter";i.type=OBS_SOURCE_TYPE_FILTER;i.output_flags=OBS_SOURCE_AUDIO;
 i.get_name=name;i.create=create;i.destroy=destroy;i.get_defaults=defaults;i.get_properties=properties;i.update=update;i.filter_audio=process;
 obs_register_source(&i);
}
