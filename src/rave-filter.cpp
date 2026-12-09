#include <obs-module.h>
#include <media-io/audio-io.h>
#include <array>
#include <chrono>
#include <cstdlib>
#include <thread>
#include "framework/rave_pipeline.hpp"
#include "framework/rave_client.hpp"
namespace {
using namespace sound_rave;
struct Filter {
 Pipeline pipeline;
 uint32_t sample_rate=rate;
 std::atomic<bool> stop{false};
 Client client{stop};
 std::atomic<float> mix{1},width{0};
 std::array<std::atomic<float>,8> latent{};
 std::string path;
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
 if(const char* dir=std::getenv("XDG_RUNTIME_DIR")){
  std::string path=std::string(dir)+"/lll-sound-rave.sock";obs_data_set_default_string(s,"socket_path",path.c_str());
 }
 for(size_t i=0;i<8;++i)obs_data_set_default_double(s,key(i).c_str(),0);
}
void update(void* p,obs_data_t* s){
 auto& f=*static_cast<Filter*>(p);f.mix=setting(s,"mix",0,1,1);f.width=setting(s,"width",0,1,0);
 for(size_t i=0;i<8;++i)f.latent[i]=setting(s,key(i).c_str(),-3,3,0);
}
obs_properties_t* properties(void*){
 auto* p=obs_properties_create();
 obs_properties_add_text(p,"socket_path","Private worker socket (recreate filter to change)",OBS_TEXT_DEFAULT);
 obs_properties_add_float_slider(p,"mix","Wet mix",0,1,0.01);
 obs_properties_add_float_slider(p,"width","Stereo width",0,1,0.01);
 for(size_t i=0;i<8;++i){auto label="Latent "+std::to_string(i+1);obs_properties_add_float_slider(p,key(i).c_str(),label.c_str(),-3,3,0.01);}
 obs_properties_add_text(p,"info","44.1 or 48 kHz stereo. Fixed 24576-sample delay (557/512 ms); worker/model must be running. Failure mutes until recreated. Wet signal uses mono analysis and synthesized stereo.",OBS_TEXT_INFO);
 return p;
}
void run(Filter* f){
 std::vector<float> l(window),r(window),a(window),b(window);uint32_t seq=0;
 while(!f->stop.load()&&f->pipeline.ok()){
  if(!f->pipeline.next(l.data(),r.data())){std::this_thread::sleep_for(std::chrono::milliseconds(2));continue;}
  Request req;req.sequence=seq++;req.sample_rate=f->sample_rate;req.mix=f->mix.load();req.width=f->width.load();
  for(size_t i=0;i<8;++i)req.latent[i]=f->latent[i].load();
  if(!f->client.exchange(f->path,req,l.data(),r.data(),a.data(),b.data())||!f->pipeline.publish(a.data(),b.data())){
   f->pipeline.invalidate();if(!f->stop.load())blog(LOG_WARNING,"[Sound RAVE] Worker failure; muted until recreated");break;
  }
 }
}
void* create(obs_data_t* s,obs_source_t*){
 auto* audio=obs_get_audio();
 if(!audio||!supported_rate(audio_output_get_sample_rate(audio))||audio_output_get_channels(audio)!=2){blog(LOG_WARNING,"[Sound RAVE] Requires 44.1 or 48 kHz stereo");return nullptr;}
 auto f=std::make_unique<Filter>();f->sample_rate=audio_output_get_sample_rate(audio);f->path=obs_data_get_string(s,"socket_path");
 if(f->path.empty()||f->path.size()>=sizeof(sockaddr_un{}.sun_path))return nullptr;
 update(f.get(),s);
 try{f->worker=std::thread(run,f.get());}catch(...){return nullptr;}
 blog(LOG_INFO,"SOUND_RAVE_BUFFERED_V2 delay_frames=24576 rate=%u",f->sample_rate);
 return f.release();
}
void destroy(void* p){auto* f=static_cast<Filter*>(p);if(!f)return;f->stop=true;f->client.cancel();if(f->worker.joinable())f->worker.join();delete f;}
obs_audio_data* process(void* p,obs_audio_data* a){
 if(!p||!a||!a->frames)return a;
 auto& f=*static_cast<Filter*>(p);
 if(!a->data[0]||!a->data[1]){f.pipeline.invalidate();for(auto* ch:a->data)if(ch)std::fill_n(reinterpret_cast<float*>(ch),a->frames,0.f);return a;}
 f.pipeline.process(reinterpret_cast<float*>(a->data[0]),reinterpret_cast<float*>(a->data[1]),a->frames);
 for(size_t i=2;i<MAX_AUDIO_CHANNELS;++i)if(a->data[i])std::fill_n(reinterpret_cast<float*>(a->data[i]),a->frames,0.f);
 return a;
}
}
void register_sound_rave(){
 obs_source_info i{};i.id="lll.sound.rave_filter";i.type=OBS_SOURCE_TYPE_FILTER;i.output_flags=OBS_SOURCE_AUDIO;
 i.get_name=name;i.create=create;i.destroy=destroy;i.get_defaults=defaults;i.get_properties=properties;i.update=update;i.filter_audio=process;
 obs_register_source(&i);
}
