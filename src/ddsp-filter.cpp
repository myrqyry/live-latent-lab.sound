#include "framework/preferences.hpp"
// Optional monophonic neural timbre transfer. All model loading and synthesis
// occur on the worker. OBS receives a fixed-delay dry/wet stream.
#include <obs-module.h>
#include <media-io/audio-io.h>
#include <atomic>
#include <thread>
#include <chrono>
#include <memory>
#include <fstream>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include "framework/model_verify.hpp"
#include "framework/model_install_obs.hpp"
#include "interop/sound_signal_client.hpp"
#include "framework/ddsp_pipeline.hpp"
#include "framework/rt_wake.hpp"
#include "framework/worker_recovery.hpp"
#include "engines/ddsp_litert.hpp"
#include "engines/ddsp_manifest.hpp"

namespace {
enum Status{Loading,Ready,Error};
struct Filter{
    explicit Filter(size_t rate):pipeline(rate){}
    ddsp::Pipeline pipeline;
    stts::RtWake wake;
    std::atomic<bool> stop{false};
    std::atomic<int> status{Loading};
    std::atomic<float> mix{1},morph{0},pitch{0},harmonics{1},noise{1},expression{1},gate{-60},gain{1};
    std::atomic<float> hz{0},db{-80},inference_ms{0};
    std::atomic<uint64_t> hops{0}, retries{0};
    bool started=false; // audio thread only
    std::mutex config_mutex; // settings and worker only
    std::string lib,models;
    uint64_t config_revision=0;
    std::atomic<int> a{9},b{2};
    sound_model_install::Controls install{sound_model_install::ddsp_set.data(),sound_model_install::ddsp_set.size(),"ddsp","ddsp-vst-2022","models"};
    std::thread worker;
};
std::string verified(const std::filesystem::path& path,const ddsp::Asset& asset){
    if(!asset.sha||!sound_crypto::verify_sha256(path,asset.bytes,asset.sha))
        throw std::runtime_error("Unqualified DDSP asset checksum");
    return path.string();
}
int instrument(const std::string& name){
    for(size_t i=0;i<std::size(ddsp::instruments);++i)if(name==ddsp::instruments[i].name)return int(i);
    return -1;
}
void run(Filter* f){
    // Each attempt owns its models and recurrent state. Never reuse a
    // decoder, synthesis phase or analysis history across a transport epoch.
    stts::WorkerRecovery budget(1500); // 30 seconds of successful 20 ms hops
    uint64_t attempt_revision=0;
    while(!f->stop.load(std::memory_order_acquire)){
        std::string lib,models;uint64_t revision;
        {
            std::lock_guard<std::mutex> lock(f->config_mutex);
            lib=f->lib;models=f->models;revision=f->config_revision;
        }
        if(attempt_revision!=revision){attempt_revision=revision;budget.reset();}
        bool initialized=false;
        try{
            {
                std::lock_guard<std::mutex> lock(f->config_mutex);
                if(revision!=f->config_revision)continue;
                f->status.store(Loading,std::memory_order_release);
            }
            auto path=verified(lib,ddsp::runtime_asset);
            auto root=std::filesystem::path(models);
            auto pf=verified(root/ddsp::feature_asset.filename,ddsp::feature_asset);
            ddsp::Runtime runtime(path);
            ddsp::Features features(runtime,pf);
            std::array<std::unique_ptr<ddsp::Decoder>,std::size(ddsp::instruments)> decoders;
            std::array<float,1024> zero{};auto first=features.run(zero);
            for(size_t i=0;i<decoders.size();++i){
                if(f->stop.load())return;
                {std::lock_guard<std::mutex> lock(f->config_mutex);if(revision!=f->config_revision)break;}
                auto& asset=ddsp::instruments[i];
                auto p=verified(root/asset.filename,asset);
                decoders[i]=std::make_unique<ddsp::Decoder>(runtime,p);
                decoders[i]->run(first);decoders[i]->reset();
            }
            ddsp::Synth synth;ddsp::Analysis analysis(f->pipeline.hop()*50);ddsp::Upsample up;
            std::vector<float> l(f->pipeline.hop()),r(l.size()),out(l.size());
            std::array<float,320> rendered{};
            {
                std::lock_guard<std::mutex> lock(f->config_mutex);
                if(revision!=f->config_revision)continue;
                if(f->pipeline.failed()&&!f->pipeline.restart())
                    throw std::runtime_error("DDSP recovery epoch unavailable");
                initialized=true;
                f->status.store(Ready,std::memory_order_release);
            }
            int old_a=-1,old_b=-1;
            while(!f->stop.load(std::memory_order_acquire)&&!f->pipeline.failed()){
                const auto ticket=f->wake.sequence();
                if(!f->pipeline.worker_prepare()||!f->pipeline.read(l.data(),r.data())){
                    if(!f->stop.load()&&!f->pipeline.failed())f->wake.wait(ticket,100);
                    continue;
                }
                auto start=std::chrono::steady_clock::now();
                auto feature=features.run(analysis.push(l.data(),r.data()));
                f->hz.store(feature.db>f->gate.load()?feature.hz:0);
                f->db.store(feature.db);
                feature.hz=std::clamp(feature.hz*std::pow(2.f,f->pitch.load()/12.f),20.f,4000.f);
                feature.scaled=std::clamp(float(69.+12.*std::log2(feature.hz/440.))/127.f,0.f,1.f);
                feature.power=std::clamp(.65f+(feature.power-.65f)*f->expression.load(),0.f,1.f);
                int a=f->a.load(),b=f->b.load();
                if(a!=old_a&&a!=old_b)decoders[a]->reset();
                if(b!=a&&b!=old_a&&b!=old_b)decoders[b]->reset();
                auto ca=decoders[a]->run(feature);
                auto c=a==b?ca:ddsp::blend(ca,decoders[b]->run(feature),f->morph.load());
                old_a=a;old_b=b;
                if(feature.db<f->gate.load())c={};
                synth.render(c,feature.hz,f->harmonics.load(),f->noise.load(),rendered);
                up.run(rendered,out.data(),out.size());float gain=f->gain.load();
                for(auto& v:out)v=std::clamp(v*gain,-.95f,.95f);
                f->inference_ms.store(float(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()));
                if(!f->pipeline.write(out.data()))break;
                ++f->hops;budget.on_success();
            }
            if(f->stop.load())return;
        }catch(const std::exception& e){
            blog(LOG_WARNING,"[Sound DDSP] %s",e.what());
        }catch(...){
            blog(LOG_WARNING,"[Sound DDSP] Unknown worker failure");
        }
        bool retry=false;
        {
            std::lock_guard<std::mutex> lock(f->config_mutex);
            if(revision!=f->config_revision)continue;
            f->pipeline.fail();
            f->hz=0;f->db=-80;
            f->status.store(Error,std::memory_order_release);
            // Bad initial configuration waits for correction. A running
            // model fault gets a bounded burst of retries, including a
            // failed reload during that burst. Explicit retry resets it.
            budget.on_fault();
            retry=budget.can_retry(initialized);
        }
        const auto until=std::chrono::steady_clock::now()+
            std::chrono::milliseconds(retry?budget.delay_ms():0);
        while(!f->stop.load()){
            const auto ticket=f->wake.sequence();
            {
                std::lock_guard<std::mutex> lock(f->config_mutex);
                if(revision!=f->config_revision)break;
                if(retry&&std::chrono::steady_clock::now()>=until){
                    budget.on_retry();++f->retries;break;
                }
            }
            if(!f->stop.load())f->wake.wait(ticket,100);
        }
    }
}
const char* name(void*){return "lll.sound Neural Timbre (DDSP)";}
float number(obs_data_t* d,const char* k,float fallback,float low,float high){
    double v=obs_data_get_double(d,k);return std::isfinite(v)?std::clamp(float(v),low,high):fallback;
}
void defaults(obs_data_t* d){
    obs_data_set_default_string(d,"instrument_a","Violin");obs_data_set_default_string(d,"instrument_b","Flute");
    obs_data_set_default_double(d,"mix",1);obs_data_set_default_double(d,"morph",0);obs_data_set_default_double(d,"pitch",0);
    obs_data_set_default_double(d,"harmonics",1);obs_data_set_default_double(d,"noise",1);obs_data_set_default_double(d,"expression",1);
    obs_data_set_default_double(d,"gate",-60);obs_data_set_default_double(d,"gain",1);
    if(const char* home=std::getenv("HOME")){
        const std::string root=std::string(home)+"/.local/share/live-latent-lab-sound/ddsp";
        obs_data_set_default_string(d,"runtime",(root+"/libLiteRt.so").c_str());
        std::error_code ec;
        if(std::filesystem::is_directory(std::filesystem::u8path(root+"/models"),ec))
            obs_data_set_default_string(d,"models",(root+"/models").c_str());
    }
    if(const char* path=std::getenv("SOUND_DDSP_LIBRARY"))obs_data_set_default_string(d,"runtime",path);
    if(const char* path=std::getenv("SOUND_DDSP_MODELS"))obs_data_set_default_string(d,"models",path);
}
void update(void* data,obs_data_t* d){
    auto* f=static_cast<Filter*>(data);if(!f)return;
    f->mix=number(d,"mix",1,0,1);f->morph=number(d,"morph",0,0,1);f->pitch=number(d,"pitch",0,-24,24);
    f->harmonics=number(d,"harmonics",1,0,2);f->noise=number(d,"noise",1,0,2);f->expression=number(d,"expression",1,0,1);
    f->gate=number(d,"gate",-60,-80,-20);f->gain=number(d,"gain",1,0,3);
    int a=instrument(obs_data_get_string(d,"instrument_a")),b=instrument(obs_data_get_string(d,"instrument_b"));
    if(a>=0)f->a.store(a);if(b>=0)f->b.store(b);
    std::lock_guard<std::mutex> lock(f->config_mutex);
    std::string lib=sound_preferences::runtime_value(d,"ddsp_runtime","runtime"),models=obs_data_get_string(d,"models");
    if(lib!=f->lib||models!=f->models){
        if(f->config_revision)f->pipeline.fail();
        f->lib=std::move(lib);f->models=std::move(models);++f->config_revision;
        f->status.store(Loading,std::memory_order_release);f->wake.notify();
    }
}
bool retry_models(obs_properties_t*,obs_property_t*,void* data){
    auto* f=static_cast<Filter*>(data);if(!f)return false;
    std::lock_guard<std::mutex> lock(f->config_mutex);
    f->pipeline.fail();++f->config_revision;
    f->status.store(Loading,std::memory_order_release);f->wake.notify();
    return true;
}
obs_properties_t* properties(void* data){
    auto* p=obs_properties_create();
    obs_properties_add_path(p,"runtime","LiteRT CPU library",OBS_PATH_FILE,"Shared library (*.so)",sound_preferences::directory(true).c_str());
    sound_preferences::hide_managed_runtime(p,"ddsp_runtime","runtime");
    obs_properties_add_path(p,"models","DDSP model directory",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("ddsp","ddsp-vst-2022").c_str());
    obs_properties_add_text(p,"ddsp_install_note","Select the directory containing the 11 instrument .tflite files from DDSP-VST-Models.zip (see docs/ddsp.md). Download & install checks the entire pack and obtains the pinned feature extractor if needed. Use installed model is available only after all 12 files pass verification.",OBS_TEXT_INFO);
    sound_model_install::Controls::properties(p,data?&static_cast<Filter*>(data)->install:nullptr);
    for(auto key:{"instrument_a","instrument_b"}){
        auto* list=obs_properties_add_list(p,key,std::strcmp(key,"instrument_a")==0?"Timbre A":"Timbre B",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
        for(auto& a:ddsp::instruments)obs_property_list_add_string(list,a.name,a.name);
    }
    obs_properties_add_text(p,"note","Monophonic input; 200 ms fixed delay after loading. Timbres and model paths can change live. Worker faults fall back to aligned delayed dry and retry up to three times. Retry models to reset the retry limit.",OBS_TEXT_INFO);
    obs_properties_add_button2(p,"retry_models","Retry models",retry_models,data);
    if(auto* f=static_cast<Filter*>(data)){
        auto status=f->status.load();
        obs_properties_add_text(p,"status",status==Loading?"Loading models; dry audio":status==Ready&&!f->pipeline.failed()?"Ready: CPU / 11 timbres":"Model error or worker fault; dry audio (retry models)",OBS_TEXT_INFO);
    }
    obs_properties_add_float_slider(p,"morph","Timbre morph (A → B)",0,1,.01);
    obs_properties_add_float_slider(p,"pitch","Pitch (semitones)",-24,24,1);
    obs_properties_add_float_slider(p,"harmonics","Harmonic gain",0,2,.01);
    obs_properties_add_float_slider(p,"noise","Noise texture",0,2,.01);
    obs_properties_add_float_slider(p,"expression","Expression tracking",0,1,.01);
    obs_properties_add_float_slider(p,"gate","Silence gate (dB)",-80,-20,1);
    obs_properties_add_float_slider(p,"gain","Wet output gain",0,3,.01);
    obs_properties_add_float_slider(p,"mix","Wet / dry",0,1,.01);
    return p;
}
void snapshot(void* data,calldata_t* out){
    auto* f=static_cast<Filter*>(data);int status=f->status.load();
    if(status==Ready&&f->pipeline.failed())status=Error;
    calldata_set_string(out,"status",status==Ready?"ready":status==Loading?"loading":"error");
    calldata_set_int(out,"hops",f->hops.load());calldata_set_float(out,"pitch_hz",f->hz.load());calldata_set_float(out,"power_db",f->db.load());
    calldata_set_float(out,"inference_ms",f->inference_ms.load());calldata_set_int(out,"delay_ms",200);
}
void recovery_snapshot(void* data,calldata_t* out){
    auto* f=static_cast<Filter*>(data);
    calldata_set_int(out,"automatic_retries",f->retries.load());
}
void* create(obs_data_t* d,obs_source_t* source){
    auto* audio=obs_get_audio();if(!audio)return nullptr;
    auto rate=audio_output_get_sample_rate(audio);auto channels=audio_output_get_channels(audio);
    if((rate!=44100&&rate!=48000)||(channels!=1&&channels!=2))return nullptr;
    try{
        auto f=std::make_unique<Filter>(rate);
        f->install.source=source;
        update(f.get(),d);
        f->worker=std::thread(run,f.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void mqr_inference_recovery_v1(in bool execute, in int revision, in bool confirm, out bool available, out bool clear_required, out int current_revision, out bool accepted)",[](void*data,calldata_t*c){
            auto*s=static_cast<Filter*>(data);std::lock_guard lock(s->config_mutex);
            const auto rev=s->config_revision;
            const bool available=!s->stop.load()&&s->status.load()==Error;
            const bool accepted=available&&calldata_bool(c,"execute")&&calldata_int(c,"revision")==static_cast<long long>(rev);
            calldata_set_bool(c,"available",available);calldata_set_bool(c,"clear_required",false);calldata_set_int(c,"current_revision",rev);calldata_set_bool(c,"accepted",accepted);
            if(accepted){s->pipeline.fail();++s->config_revision;s->status=Loading;s->wake.notify();}
        },f.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_ddsp_status_v1(out string status, out int hops, out float pitch_hz, out float power_db, out float inference_ms, out int delay_ms)",snapshot,f.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_ddsp_recovery_v1(out int automatic_retries)",recovery_snapshot,f.get());
        sound_signals::register_filter_telemetry(source,[](void*data,calldata_t*c){
            auto*f=static_cast<Filter*>(data);int status=f->status.load();
            if(status==Ready&&f->pipeline.failed())status=Error;
            const char* label=status==Ready?"ready":status==Loading?"loading":"error";
            sound_signals::write_filter_telemetry(c,{label,static_cast<int64_t>(f->hops.load()),f->inference_ms.load(),200,
                static_cast<int64_t>(f->pipeline.input_overflows()),static_cast<int64_t>(f->pipeline.wet_underruns()),
                static_cast<int64_t>(f->pipeline.wet_overflows()),0});
        },f.get());
        return f.release();
    }catch(...){return nullptr;}
}
void destroy(void* data){auto* f=static_cast<Filter*>(data);if(!f)return;f->stop=true;f->wake.notify();if(f->worker.joinable())f->worker.join();delete f;}
obs_audio_data* filter_audio(void* data,obs_audio_data* p){
    auto* f=static_cast<Filter*>(data);if(!f||!p||!p->data[0]||!p->frames)return p;
    // Stay dry before successful model initialization. Once latency begins,
    // preserve it even on worker failure. No model or filesystem work here.
    if(!f->started){if(f->status.load(std::memory_order_acquire)!=Ready)return p;f->started=true;}
    const bool was_failed=f->pipeline.failed();
    f->pipeline.process(reinterpret_cast<float*>(p->data[0]),reinterpret_cast<float*>(p->data[1]),p->frames,f->mix.load());
    if((!was_failed&&f->pipeline.failed())||f->pipeline.input_ready())f->wake.notify();
    return p;
}
}
void register_sound_ddsp(){
    sound_model_install::initialize();
    obs_source_info info{};info.id="lll.sound.ddsp_filter";info.type=OBS_SOURCE_TYPE_FILTER;info.output_flags=OBS_SOURCE_AUDIO;
    info.get_name=name;info.create=create;info.destroy=destroy;info.get_defaults=defaults;info.get_properties=properties;info.update=update;info.filter_audio=filter_audio;obs_register_source(&info);
}
