#include "framework/preferences.hpp"
#include <obs-module.h>
#include <util/bmem.h>
#include "framework/anira_stream.hpp"
#include "framework/fixed_delay_mono_pipeline.hpp"
#include "framework/stem-managed-worker.hpp"
#include "framework/live-stem-client.hpp"
#include "framework/rt_wake.hpp"
#include "interop/sound_signal_client.hpp"
#include <mutex>
#include <thread>
namespace {
using namespace sound_anira;
struct State{
    stts::FixedDelayMonoPipeline pipeline{frames,delay,frames,delay*4,delay*4,1.f/480,true};
    stts::RtWake wake;
    std::atomic<bool> stop{false};
    std::atomic<float> mix{1.f};
    std::atomic<uint64_t> revision{1},hops{0},timestamp_gaps{0};
    StreamClock clock; // audio thread only
    std::mutex control;
    std::string helper,model,status="Choose a trusted local model";
    std::thread thread;
};
static_assert(std::atomic<float>::is_always_lock_free);
bool exchange(const std::string& path,const Request& q,Reply& r){
    struct stat s{};if(path.empty()||path.size()>=sizeof(sockaddr_un{}.sun_path)||lstat(path.c_str(),&s)||!S_ISSOCK(s.st_mode)||s.st_uid!=geteuid()||(s.st_mode&077))return false;
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(fd<0)return false;
    timeval tv{0,100000};sockaddr_un addr{};addr.sun_family=AF_UNIX;std::memcpy(addr.sun_path,path.c_str(),path.size()+1);
    bool ok=!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv)&&!setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv)&&
        !connect(fd,reinterpret_cast<sockaddr*>(&addr),sizeof addr)&&stts::write_fully(fd,&q,sizeof q)&&stts::read_fully(fd,&r,sizeof r)&&valid(r,q.sequence);
    close(fd);return ok;
}
void run(State* s){
    uint64_t seen=0;
    while(!s->stop.load()){
        const auto ticket=s->wake.sequence();
        std::string model,helper;uint64_t rev;
        {std::lock_guard<std::mutex> l(s->control);rev=s->revision.load();model=s->model;helper=s->helper;}
        if(rev==seen){s->wake.wait(ticket,100);continue;}
        seen=rev;
        auto current=[&]{return !s->stop.load()&&s->revision.load()==rev;};
        stts::StemManagedWorker child;
        try{
            if(model.empty())continue;
            if(!std::filesystem::path(model).is_absolute()||!std::filesystem::path(helper).is_absolute()||
                !child.start_native(helper,model)||!child.wait_ready(current,std::chrono::seconds(20)))throw std::runtime_error("Worker preparation failed: "+child.error());
            {std::lock_guard<std::mutex> l(s->control);if(!current())continue;if(s->pipeline.failed()&&!s->pipeline.restart())throw std::runtime_error("Audio epoch unavailable");s->status="Ready: 48 kHz stereo; fixed 85.3 ms delay";}
            const auto gap_count=s->timestamp_gaps.load();
            Request q;Reply r;bool first=true;
            while(current()&&!s->pipeline.failed()){
                const auto tick=s->wake.sequence();
                if(!s->pipeline.worker_prepare()||!s->pipeline.read(q.audio[0].data(),q.audio[1].data(),frames)){s->wake.wait(tick,100);continue;}
                for(auto& plane:q.audio)for(auto& v:plane)v=std::isfinite(v)?std::clamp(v,-8.f,8.f):0.f;
                ++q.sequence;
                if(!exchange(child.path(),q,r))throw std::runtime_error("Inference worker failed or timed out");
                if(!current())break;
                // Anira emits one latency block before the first real result.
                // Strip it here: the host pipeline supplies one common delay.
                if(first){
                    first=false;
                    const auto log=child.error();
                    const char* engine=log.find("ANIRA_READY engine=libtorch provider=cpu")!=std::string::npos?"LibTorch":
                        log.find("ANIRA_READY engine=onnxruntime provider=cpu")!=std::string::npos?"ONNX Runtime":nullptr;
                    if(!engine)throw std::runtime_error("Worker did not report a qualified CPU backend");
                    {std::lock_guard<std::mutex> l(s->control);if(current())s->status=std::string("Ready: ")+engine+" CPU; 48 kHz stereo; fixed 85.3 ms delay";}
                    continue;
                }
                if(!s->pipeline.write_stereo(r.audio[0].data(),r.audio[1].data()))break;
                ++s->hops;
            }
            if(current())throw std::runtime_error(s->timestamp_gaps.load()!=gap_count?"Audio timestamp discontinuity; retry worker":"Audio queue deadline failed");
        }catch(const std::exception& e){
            std::lock_guard<std::mutex> l(s->control);
            if(current()){s->pipeline.fail();s->status=std::string("Bypassed (delayed dry): ")+e.what();}
        }
    }
}
void update(void* ptr,obs_data_t* cfg){
    auto* s=static_cast<State*>(ptr);if(!s)return;
    auto mix=obs_data_get_double(cfg,"mix");s->mix=std::isfinite(mix)?float(std::clamp(mix,0.,1.)):1.f;
    std::string helper=sound_preferences::runtime_value(cfg,"anira_helper","helper"),model=obs_data_get_string(cfg,"model");
    std::lock_guard<std::mutex> l(s->control);
    if(s->helper==helper&&s->model==model)return;
    s->pipeline.fail();s->helper=std::move(helper);s->model=std::move(model);
    s->status=s->model.empty()?"Choose a trusted local model":"Preparing private Anira worker";
    ++s->revision;s->wake.notify();
}
void status(void* p,calldata_t* d){auto* s=static_cast<State*>(p);std::lock_guard<std::mutex> l(s->control);calldata_set_string(d,"status",s->status.c_str());calldata_set_bool(d,"ready",!s->pipeline.failed()&&s->status.rfind("Ready",0)==0);calldata_set_int(d,"latency_samples",delay);calldata_set_int(d,"hops",s->hops.load());}
void faults(void* p,calldata_t* d){
    auto* s=static_cast<State*>(p);
    calldata_set_int(d,"timestamp_gaps",s->timestamp_gaps.load(std::memory_order_relaxed));
    calldata_set_int(d,"input_overflows",s->pipeline.input_overflows());
    calldata_set_int(d,"wet_underruns",s->pipeline.wet_underruns());
    calldata_set_int(d,"wet_overflows",s->pipeline.wet_overflows());
}
bool refresh(obs_properties_t* props,obs_property_t*,void* p){if(!p)return false;calldata_t d{};status(p,&d);obs_property_set_description(obs_properties_get(props,"status"),calldata_string(&d,"status"));calldata_free(&d);return true;}
bool retry(obs_properties_t*,obs_property_t*,void* p){if(!p)return false;auto* s=static_cast<State*>(p);std::lock_guard<std::mutex> l(s->control);s->pipeline.fail();s->status="Preparing private Anira worker";++s->revision;s->wake.notify();return false;}
void defaults(obs_data_t* cfg){obs_data_set_default_double(cfg,"mix",1);char* helper=obs_module_file("anira-worker/sound-anira-worker");if(helper&&access(helper,X_OK)==0)obs_data_set_default_string(cfg,"helper",helper);bfree(helper);}
obs_properties_t* properties(void* p){
    auto* props=obs_properties_create();
    obs_properties_add_text(props,"info","Experimental: trusted local stereo ONNX or TorchScript contract, 48 kHz / 256-frame model. Fixed 4096-sample delay on dry and wet paths; retry after worker fault.",OBS_TEXT_INFO);
    obs_properties_add_path(props,"model","Model manifest",OBS_PATH_FILE,"Anira model (*.model.json)",sound_preferences::model_directory("anira","Anira").c_str());
    obs_properties_add_path(props,"helper","Local Anira worker executable",OBS_PATH_FILE,nullptr,sound_preferences::directory(true).c_str());
    sound_preferences::hide_managed_runtime(props,"anira_helper","helper");
    obs_properties_add_float_slider(props,"mix","Wet mix",0,1,.01);
    obs_properties_add_text(props,"status","Choose a trusted local model",OBS_TEXT_INFO);
    obs_properties_add_button2(props,"refresh","Refresh status",refresh,p);
    obs_properties_add_button2(props,"retry","Retry worker",retry,p);
    if(p)refresh(props,nullptr,p);return props;
}
void* create(obs_data_t* cfg,obs_source_t* source){
    auto s=std::make_unique<State>();s->pipeline.fail();
    try{s->thread=std::thread(run,s.get());}catch(...){return nullptr;}
    proc_handler_add(obs_source_get_proc_handler(source),"void sound_anira_status_v1(out bool ready, out string status, out int latency_samples, out int hops)",status,s.get());
    proc_handler_add(obs_source_get_proc_handler(source),"void sound_anira_faults_v1(out int timestamp_gaps, out int input_overflows, out int wet_underruns, out int wet_overflows)",faults,s.get());
    sound_signals::register_filter_telemetry(source,[](void*p,calldata_t*c){
        auto*s=static_cast<State*>(p);
        std::string label;
        {std::lock_guard<std::mutex> l(s->control);label=s->status;}
        sound_signals::write_filter_telemetry(c,{label.c_str(),static_cast<int64_t>(s->hops.load()),0.0,
            static_cast<int64_t>(delay*1000/rate),static_cast<int64_t>(s->pipeline.input_overflows()),
            static_cast<int64_t>(s->pipeline.wet_underruns()),static_cast<int64_t>(s->pipeline.wet_overflows()),
            static_cast<int64_t>(s->timestamp_gaps.load(std::memory_order_relaxed))});
    },s.get());
    update(s.get(),cfg);return s.release();
}
void destroy(void* p){std::unique_ptr<State> s(static_cast<State*>(p));if(s){s->stop=true;s->wake.notify();if(s->thread.joinable())s->thread.join();}}
obs_audio_data* process(void* p,obs_audio_data* a){
    auto* s=static_cast<State*>(p);if(!s||!a||!a->frames||!a->data[0]||!a->data[1])return a;
    obs_audio_info ai{};if(!obs_get_audio_info(&ai)||ai.samples_per_sec!=rate||ai.speakers!=SPEAKERS_STEREO){
        s->clock.reset();s->pipeline.clear_dry_history();if(!s->pipeline.failed()){s->pipeline.fail();s->wake.notify();}return a;
    }
    const auto rev=s->revision.load(std::memory_order_acquire);
    const bool fault=s->clock.observe(a->timestamp,a->frames,rev);
    if(s->clock.gap()){
        s->timestamp_gaps.fetch_add(1,std::memory_order_relaxed);
        if(fault&&s->revision.load(std::memory_order_acquire)==rev)s->pipeline.fail();
        s->pipeline.clear_dry_history();s->wake.notify();
    }
    s->pipeline.process(reinterpret_cast<float*>(a->data[0]),reinterpret_cast<float*>(a->data[1]),a->frames,s->mix.load());
    if(s->pipeline.input_ready()||s->pipeline.failed())s->wake.notify();
    return a;
}
const char* name(void*){return "lll.sound Neural Inference (Anira)";}
obs_source_info info={.id="lll.sound.neural_inference",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy,.get_defaults=defaults,.get_properties=properties,.update=update,.filter_audio=process};
}
void register_sound_neural_inference(){obs_register_source(&info);}
