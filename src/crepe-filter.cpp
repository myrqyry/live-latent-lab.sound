#include "framework/preferences.hpp"
#include <obs-module.h>
#include <media-io/audio-resampler.h>
#include <callback/proc.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <thread>
#include "framework/crepe_client.hpp"
#include "framework/stem-managed-worker.hpp"
#include "framework/classifier_capture.hpp"
#include "framework/rt_wake.hpp"
#include "interop/sound_signal_client.hpp"

namespace {
using Clock=std::chrono::steady_clock;
struct Worker {
    Worker(uint32_t hz,uint32_t ch):rate(hz),channels(ch),capture(hz){}
    const uint32_t rate,channels;
    stts::ClassifierCapture capture;
    stts::RtWake wake;
    std::atomic<bool> stopping{false};
    std::atomic<int64_t> dropped{0};
    std::thread thread;
    std::mutex mutex;
    const char* status="loading";
    sound_crepe::Pitch pitch{};int64_t scores=0;
    std::string helper,model,device;uint64_t revision=0;
    sound_crepe::Client client{stopping};
    uint64_t epoch=0;
    Clock::time_point updated{};
    // Callback-owned continuity watermark.
    uint64_t last_timestamp=0,last_epoch=0;
    uint32_t last_frames=0;
};
void run(Worker* s){
    while(!s->stopping.load()){
        std::string helper,model,device;uint64_t revision;
        {std::lock_guard<std::mutex> lock(s->mutex);helper=s->helper;model=s->model;device=s->device;revision=s->revision;s->epoch=0;s->status=model.empty()?"choose model":"loading";}
        auto current=[&]{std::lock_guard<std::mutex> lock(s->mutex);return !s->stopping.load()&&s->revision==revision;};
        if(!model.empty())try{
            stts::StemManagedWorker child;
            if(!child.start_crepe(helper,model,device)||!child.wait_ready(current,std::chrono::seconds(20)))throw std::runtime_error("CREPE worker unavailable: "+child.error());
            while(current()&&child.alive()){
                const resample_info in={s->rate,AUDIO_FORMAT_FLOAT_PLANAR,SPEAKERS_MONO},out={16000,AUDIO_FORMAT_FLOAT_PLANAR,SPEAKERS_MONO};
                std::unique_ptr<audio_resampler_t,decltype(&audio_resampler_destroy)> rs(audio_resampler_create(&out,&in),audio_resampler_destroy);
                if(!rs)throw std::runtime_error("CREPE resampler failed");
                sound_crepe::Window window;
                uint64_t e=0;{std::lock_guard<std::mutex> lock(s->mutex);if(s->revision!=revision||s->stopping.load())break;e=s->capture.activate();s->status="ready";s->epoch=0;}
                if(!e)throw std::runtime_error("CREPE capture epoch");
                std::array<float,1024> input{};
                uint32_t sequence=0;
                while(current()&&s->capture.current(e)){
                    auto ticket=s->wake.sequence();
                    auto n=s->capture.prepare(e)?s->capture.read(e,input.data(),input.size()):0;
                    if(!n){if(!child.alive())throw std::runtime_error("CREPE worker exited");s->wake.wait(ticket,50);continue;}
                    const uint8_t* src[MAX_AUDIO_CHANNELS]{reinterpret_cast<const uint8_t*>(input.data())};
                    uint8_t* dst[MAX_AUDIO_CHANNELS]{};uint32_t frames=0;uint64_t offset=0;
                    if(!audio_resampler_resample(rs.get(),dst,&frames,&offset,src,uint32_t(n))||(frames&&!dst[0]))throw std::runtime_error("CREPE resample failed");
                    window.feed(reinterpret_cast<const float*>(dst[0]),frames,[&](const auto& frame){
                        if(!current()||!s->capture.current(e))return;
                        sound_crepe::Request req;req.sequence=++sequence;req.pcm=frame;sound_crepe::Reply reply;
                        if(!s->client.exchange(child.path(),req,reply)){if(current())throw std::runtime_error("CREPE worker exchange failed");return;}
                        std::lock_guard<std::mutex> lock(s->mutex);
                        if(s->revision==revision&&s->capture.current(e)){s->pitch=reply.pitch;++s->scores;s->epoch=e;s->updated=Clock::now();}
                    });
                }
            }
            if(current())throw std::runtime_error("CREPE worker stopped");
        }catch(const std::exception& ex){blog(LOG_WARNING,"[Sound/CREPE] %s",ex.what());std::lock_guard<std::mutex> lock(s->mutex);if(s->revision==revision){s->status="error";s->epoch=0;}}
        s->capture.pause();
        while(current()){auto ticket=s->wake.sequence();if(current())s->wake.wait(ticket,100);}
    }
}
void snapshot(void* ptr,calldata_t* d){
    auto* s=static_cast<Worker*>(ptr);std::lock_guard<std::mutex> lock(s->mutex);
    bool available=s->capture.current(s->epoch)&&Clock::now()-s->updated<std::chrono::milliseconds(250);
    calldata_set_bool(d,"available",available);calldata_set_bool(d,"voiced",available&&s->pitch.hz>0);
    calldata_set_float(d,"hz",available?s->pitch.hz:0);calldata_set_float(d,"confidence",available?s->pitch.confidence:0);
    calldata_set_int(d,"sequence",s->scores);calldata_set_int(d,"dropped_samples",s->dropped.load());
    calldata_set_string(d,"status",available?"ready":s->epoch&&s->capture.current(s->epoch)?"stale":s->status);
}
void update(void* ptr,obs_data_t* cfg){
    auto* s=static_cast<Worker*>(ptr);if(!s)return;
    {std::lock_guard<std::mutex> lock(s->mutex);s->helper=sound_preferences::runtime_value(cfg,"crepe_helper","helper");s->model=obs_data_get_string(cfg,"model");s->device=obs_data_get_string(cfg,"device");++s->revision;s->epoch=0;s->capture.pause();}
    s->client.cancel();s->wake.notify();
}
const char* name(void*){return "lll.sound CREPE Pitch (experimental)";}
void defaults(obs_data_t* cfg){
    obs_data_set_default_string(cfg,"device","cpu");
    char* path=obs_module_file("crepe-worker/sound-crepe-worker");if(path){if(access(path,X_OK)==0)obs_data_set_default_string(cfg,"helper",path);bfree(path);}
}
bool refresh_status(obs_properties_t* p,obs_property_t*,void* data){
    auto* s=static_cast<Worker*>(data);if(!s)return false;
    std::lock_guard<std::mutex> lock(s->mutex);
    auto* prop=obs_properties_get(p,"status");if(!prop)return false;
    const auto fresh=s->capture.current(s->epoch)&&Clock::now()-s->updated<std::chrono::milliseconds(250);
    auto label=std::string("Status: ")+(fresh?(s->pitch.hz>0?std::to_string(s->pitch.hz)+" Hz · confidence "+std::to_string(s->pitch.confidence):"unvoiced"):s->epoch?"stale":s->status);
    obs_property_set_description(prop,label.c_str());return true;
}
bool retry(obs_properties_t*,obs_property_t*,void* data){
    auto* s=static_cast<Worker*>(data);if(!s)return false;
    {std::lock_guard<std::mutex> lock(s->mutex);++s->revision;s->epoch=0;s->status="loading";s->capture.pause();}
    s->client.cancel();s->wake.notify();return false;
}
obs_properties_t* properties(void* data){
    auto* p=obs_properties_create();
    obs_properties_add_text(p,"note","Monophonic local pitch analysis. Audio passes through unchanged. Choose a trusted model; the packaged worker is automatic. 64 ms window, 10 ms hop; not end-to-end latency.",OBS_TEXT_INFO);
    obs_properties_add_path(p,"helper","Native worker override (development)",OBS_PATH_FILE,nullptr,sound_preferences::directory(true).c_str());
    sound_preferences::hide_managed_runtime(p,"crepe_helper","helper");
    obs_properties_add_path(p,"model","CREPE ONNX model",OBS_PATH_FILE,"ONNX (*.onnx)",sound_preferences::model_directory("crepe","CREPE").c_str());
    auto* dev=obs_properties_add_list(p,"device","Inference device",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(dev,"CPU","cpu");
#ifndef SOUND_CREPE_PACKAGED_CPU
    obs_property_list_add_string(dev,"CUDA hybrid (CPU graph ops allowed)","cuda-hybrid");
#endif
    obs_properties_add_text(p,"status","Status: choose a model",OBS_TEXT_INFO);
    obs_properties_add_button2(p,"refresh_status","Refresh pitch status",refresh_status,data);
    obs_properties_add_button2(p,"retry","Retry worker",retry,data);
    if(data)refresh_status(p,nullptr,data);
    return p;
}
void* create(obs_data_t* cfg,obs_source_t* source){
    auto* audio=obs_get_audio();if(!audio)return nullptr;
    const auto hz=audio_output_get_sample_rate(audio);const auto ch=audio_output_get_channels(audio);
    if((hz!=44100&&hz!=48000)||!ch||ch>MAX_AUDIO_CHANNELS)return nullptr;
    try{
        auto s=std::make_unique<Worker>(hz,ch);
        auto* handler=obs_source_get_proc_handler(source);if(!handler)return nullptr;
        update(s.get(),cfg);s->thread=std::thread(run,s.get());
        proc_handler_add(handler,"void sound_crepe_read_v1(out bool available, out bool voiced, out float hz, out float confidence, out int sequence, out int dropped_samples, out string status)",snapshot,s.get());
        sound_signals::register_broker(source);
        return s.release();
    }catch(...){return nullptr;}
}
void destroy(void* ptr){
    std::unique_ptr<Worker> s(static_cast<Worker*>(ptr));if(!s)return;
    s->stopping=true;s->capture.pause();s->client.cancel();s->wake.notify();if(s->thread.joinable())s->thread.join();
}
obs_audio_data* filter_audio(void* ptr,obs_audio_data* packet){
    auto* s=static_cast<Worker*>(ptr);
    if(!s||!packet||!packet->frames)return packet;
    const auto e=s->capture.begin_packet();
    if(!e){if(s->capture.worker_ready())s->wake.notify();return packet;}
    if(s->last_epoch==e){
        const auto expected=s->last_timestamp+uint64_t(s->last_frames)*1000000000ULL/s->rate;
        const auto diff=expected>packet->timestamp?expected-packet->timestamp:packet->timestamp-expected;
        if(diff>50000000ULL){s->capture.fault(e);s->wake.notify();return packet;}
    }
    s->last_epoch=e;s->last_timestamp=packet->timestamp;s->last_frames=packet->frames;
    std::array<const float*,MAX_AUDIO_CHANNELS> ch{};
    for(size_t i=0;i<s->channels;++i){
        if(!packet->data[i]){s->capture.fault(e);s->wake.notify();return packet;}
        ch[i]=reinterpret_cast<const float*>(packet->data[i]);
    }
    std::array<float,1024> mono{};
    for(size_t off=0;off<packet->frames;){
        const auto n=std::min(mono.size(),size_t(packet->frames)-off);
        for(size_t i=0;i<n;++i){float v=0;for(size_t j=0;j<s->channels;++j)v+=ch[j][off+i];mono[i]=v/float(s->channels);}
        auto written=s->capture.write(e,mono.data(),n);
        if(written!=n){s->dropped+=packet->frames-off-written;break;}
        off+=n;
    }
    s->wake.notify();return packet;
}
obs_source_info info={
    .id="lll.sound.crepe_pitch",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_AUDIO,
    .get_name=name,.create=create,.destroy=destroy,.get_defaults=defaults,.get_properties=properties,.update=update,.filter_audio=filter_audio
};
}
void register_sound_crepe(){obs_register_source(&info);}
