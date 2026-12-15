#include "framework/preferences.hpp"
#include <obs-module.h>
#include <callback/proc.h>
#include "framework/nam_capture.hpp"
#include "framework/nam_handoff.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <atomic>
#include <string>

namespace {
using namespace sound_nam;
struct Config {std::string path;unsigned rate=0,channels=0;};
struct Prepared {uint64_t generation=0;std::unique_ptr<Capture> capture;};
struct State {
    std::mutex mutex;
    std::condition_variable wake;
    Config config;
    uint64_t revision=0;
    bool stopping=false;
    std::string status="Choose a local LSTM capture";
    std::thread loader;
    Handoff<Prepared> handoff;
    std::atomic<uint64_t> wanted{0},fault{0};
    std::atomic<float> input{1},output{1},mix{1};
};
static_assert(std::atomic<float>::is_always_lock_free);
static_assert(std::atomic<uint64_t>::is_always_lock_free);
void load(State* s){
    uint64_t seen=0;
    for(;;){
        Config cfg;uint64_t revision;
        {std::unique_lock<std::mutex> l(s->mutex);s->wake.wait(l,[&]{return s->stopping||s->revision!=seen;});
         if(s->stopping)return;cfg=s->config;revision=seen=s->revision;}
        auto next=std::make_unique<Prepared>();next->generation=revision;
        std::string status="Choose a local LSTM capture";
        try{
            if(!cfg.path.empty()){
                next->capture=std::make_unique<Capture>(cfg.path,cfg.rate,cfg.channels);
                status="Ready · admission peak "+std::to_string(next->capture->budget()*100)+"% of block time";
            }
        }catch(const std::exception& e){status=std::string("Bypassed · ")+e.what();blog(LOG_WARNING,"[Sound/Neural Capture] %s",e.what());}
        {std::lock_guard<std::mutex> l(s->mutex);if(s->stopping)return;if(s->revision!=revision)continue;
         s->status=std::move(status);s->handoff.publish(std::move(next));}
    }
}
float setting(obs_data_t* cfg,const char* name,float fallback,float lo,float hi){
    auto v=obs_data_get_double(cfg,name);return std::isfinite(v)?float(std::clamp(v,double(lo),double(hi))):fallback;
}
void update(void* ptr,obs_data_t* cfg){
    auto* s=static_cast<State*>(ptr);if(!s)return;
    s->input.store(std::pow(10.f,setting(cfg,"input_db",0,-24,24)/20.f));
    s->output.store(std::pow(10.f,setting(cfg,"output_db",0,-24,24)/20.f));
    s->mix.store(setting(cfg,"mix",100,0,100)/100.f);
    obs_audio_info ai{};if(!obs_get_audio_info(&ai))return;
    Config next{obs_data_get_string(cfg,"model"),ai.samples_per_sec,get_audio_channels(ai.speakers)};
    {std::lock_guard<std::mutex> l(s->mutex);
      if(s->revision&&next.path==s->config.path&&next.rate==s->config.rate&&next.channels==s->config.channels)return;
      s->config=std::move(next);s->status="Loading · dry passthrough";
      s->wanted.store(++s->revision,std::memory_order_release);}
    s->wake.notify_one();
}
void status_proc(void* ptr,calldata_t* d){
    auto* s=static_cast<State*>(ptr);std::lock_guard<std::mutex> l(s->mutex);
    auto status=s->fault.load()==s->revision&&s->revision?"Bypassed · processing fault, reload capture":s->status.c_str();
    calldata_set_string(d,"status",status);
    calldata_set_bool(d,"ready",std::string_view(status).rfind("Ready",0)==0);
}
bool refresh(obs_properties_t* props,obs_property_t*,void* ptr){
    if(!ptr)return false;calldata_t d{};status_proc(ptr,&d);
    obs_property_set_description(obs_properties_get(props,"status"),calldata_string(&d,"status"));calldata_free(&d);return true;
}
bool reload(obs_properties_t*,obs_property_t*,void* ptr){
    auto* s=static_cast<State*>(ptr);if(!s)return false;
    {std::lock_guard<std::mutex> l(s->mutex);s->status="Loading · dry passthrough";s->wanted.store(++s->revision,std::memory_order_release);}
    s->wake.notify_one();return false;
}
const char* name(void*){return "lll.sound Neural Capture (NAM)";}
void defaults(obs_data_t* cfg){obs_data_set_default_double(cfg,"mix",100);obs_data_set_default_double(cfg,"input_db",0);obs_data_set_default_double(cfg,"output_db",0);}
obs_properties_t* properties(void* ptr){
    auto* p=obs_properties_create();
    obs_properties_add_text(p,"info","Native CPU LSTM captures. Mono/stereo, matching 44.1/48 kHz model rate. Local file only; unsupported models bypass.",OBS_TEXT_INFO);
    obs_properties_add_path(p,"model","Neural capture",OBS_PATH_FILE,"NAM captures (*.nam)",sound_preferences::model_directory("nam","NAM").c_str());
    obs_properties_add_float_slider(p,"input_db","Input gain (dB)",-24,24,.1);
    obs_properties_add_float_slider(p,"output_db","Output gain (dB)",-24,24,.1);
    obs_properties_add_float_slider(p,"mix","Wet mix (%)",0,100,1);
    obs_properties_add_text(p,"status","Choose a local LSTM capture",OBS_TEXT_INFO);
    obs_properties_add_button2(p,"refresh","Refresh status",refresh,ptr);
    obs_properties_add_button2(p,"reload","Reload capture",reload,ptr);
    if(ptr)refresh(p,nullptr,ptr);return p;
}
void* create(obs_data_t* cfg,obs_source_t* source){
    auto s=std::make_unique<State>();
    try{s->loader=std::thread(load,s.get());}catch(...){return nullptr;}
    proc_handler_add(obs_source_get_proc_handler(source),"void sound_nam_status_v1(out bool ready, out string status)",status_proc,s.get());
    update(s.get(),cfg);return s.release();
}
void destroy(void* ptr){
    std::unique_ptr<State> s(static_cast<State*>(ptr));if(!s)return;
    {std::lock_guard<std::mutex> l(s->mutex);s->stopping=true;}
    s->wake.notify_one();if(s->loader.joinable())s->loader.join();
}
obs_audio_data* process(void* ptr,obs_audio_data* packet){
    auto* s=static_cast<State*>(ptr);if(!s||!packet||!packet->frames)return packet;
    auto* p=s->handoff.consume();
    if(!p||!p->capture||p->generation!=s->wanted.load(std::memory_order_acquire))return packet;
    if(s->fault.load()==p->generation)return packet;
    obs_audio_info ai{};if(!obs_get_audio_info(&ai)||ai.samples_per_sec!=p->capture->rate()||get_audio_channels(ai.speakers)!=p->capture->channels())return packet;
    float* channels[2]={reinterpret_cast<float*>(packet->data[0]),reinterpret_cast<float*>(packet->data[1])};
    if(!p->capture->process(channels,packet->frames,s->input.load(),s->output.load(),s->mix.load()))s->fault.store(p->generation);
    return packet;
}
obs_source_info info={.id="lll.sound.neural_capture",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_AUDIO,
    .get_name=name,.create=create,.destroy=destroy,.get_defaults=defaults,.get_properties=properties,.update=update,.filter_audio=process};
}
void register_sound_neural_capture(){obs_register_source(&info);}
