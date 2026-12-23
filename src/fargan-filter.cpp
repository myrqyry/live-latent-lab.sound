// Experimental native speech resynthesis. No model download and no inference
// on the audio callback. Reuse the established recoverable mono-wet pipeline.
#include <obs-module.h>
#include <media-io/audio-io.h>
#include "framework/ddsp_pipeline.hpp"
#include "framework/rt_wake.hpp"
#include "engines/fargan_adapter.h"
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
namespace {
struct Filter {
    ddsp::Pipeline pipeline{48000};
    std::atomic<bool> stop{false};
    stts::RtWake wake;
    std::atomic<float> mix{1.f};
    std::atomic<uint64_t> hops{0},restarts{0},max_ns{0};
    std::atomic<int> status{0};
    uint64_t expected=0; // audio owner
    bool contiguous=false;
    std::thread worker;
};
void run(Filter* f) noexcept {
    try{
        while(!f->stop.load(std::memory_order_acquire)){
            using Engine=std::unique_ptr<sound_fargan,decltype(&sound_fargan_destroy)>;
            Engine model(sound_fargan_create(),sound_fargan_destroy);
            if(!model){f->status=2;return;}
            ddsp::Analysis analysis(48000);ddsp::Upsample up;
            std::array<float,960> l{},r{},out{};
            std::array<float,320> synth{};
            if(f->pipeline.failed()){
                if(!f->pipeline.restart())continue;
                ++f->restarts;
            }
            f->status=1;
            while(!f->stop.load(std::memory_order_acquire)&&!f->pipeline.failed()){
                const uint64_t ticket=f->wake.sequence();
                if(!f->pipeline.worker_prepare()||!f->pipeline.read(l.data(),r.data())){
                    if(!f->stop.load(std::memory_order_acquire)&&!f->pipeline.failed())
                        f->wake.wait(ticket,100);
                    continue;
                }
                auto start=std::chrono::steady_clock::now();
                const auto& history=analysis.push(l.data(),r.data());
                for(unsigned i=0;i<2;++i){
                    if(!sound_fargan_process(model.get(),history.data()+704+160*i,synth.data()+160*i)){
                        f->pipeline.fail();break;
                    }
                }
                if(f->pipeline.failed())break;
                up.run(synth,out.data(),out.size());
                // Suppress generated output on silence; not a speech classifier.
                float peak=0;
                for(unsigned i=0;i<l.size();++i)peak=std::max(peak,std::abs(l[i])+std::abs(r[i]));
                if(peak<.0001f)out.fill(0);
                if(!f->pipeline.write(out.data()))break;
                ++f->hops;
                auto ns=uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count());
                if(ns>f->max_ns.load())f->max_ns=ns;
            }
        }
    }catch(...){f->pipeline.fail();f->status=2;}
}
const char* name(void*){return "lll.sound FARGAN (Experimental)";}
void defaults(obs_data_t* d){obs_data_set_default_double(d,"mix",1.);}
void update(void* data,obs_data_t* d){
    auto& f=*static_cast<Filter*>(data);
    double x=obs_data_get_double(d,"mix");
    f.mix=std::isfinite(x)?float(std::clamp(x,0.,1.)):1.f;
    f.wake.notify();
}
obs_properties_t* properties(void*){
    auto* p=obs_properties_create();
    obs_properties_add_text(p,"notice","48 kHz mono/stereo. Neural speech resynthesis with mono wet output and 200 ms nominal dry buffering. Not a transparent enhancer or voice clone.",OBS_TEXT_INFO);
    obs_properties_add_float_slider(p,"mix","Wet / delayed dry",0.,1.,.01);return p;
}
void* create(obs_data_t* d,obs_source_t* source){
    obs_audio_info ai{};
    if(!obs_get_audio_info(&ai)||ai.samples_per_sec!=48000||(get_audio_channels(ai.speakers)!=1&&get_audio_channels(ai.speakers)!=2))return nullptr;
    try{
        auto f=std::make_unique<Filter>();update(f.get(),d);
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_fargan_status_v1(out int status, out int hops, out int restarts, out int max_ns, out int delay_ms)",
            [](void* data,calldata_t* c){
                auto& f=*static_cast<Filter*>(data);
                calldata_set_int(c,"status",f.status.load());calldata_set_int(c,"hops",f.hops.load());
                calldata_set_int(c,"restarts",f.restarts.load());calldata_set_int(c,"max_ns",f.max_ns.load());
                calldata_set_int(c,"delay_ms",200);
            },f.get());
        f->worker=std::thread(run,f.get());return f.release();
    }catch(...){return nullptr;}
}
void destroy(void* data){auto* f=static_cast<Filter*>(data);if(f){f->stop=true;f->wake.notify();if(f->worker.joinable())f->worker.join();delete f;}}
obs_audio_data* process(void* data,obs_audio_data* p){
    auto* f=static_cast<Filter*>(data);
    if(!f||!p||!p->frames||!p->data[0])return p;
    obs_audio_info ai{};
    if(!obs_get_audio_info(&ai)||ai.samples_per_sec!=48000||(get_audio_channels(ai.speakers)!=1&&get_audio_channels(ai.speakers)!=2)){
        if(f->contiguous){f->pipeline.fail();f->pipeline.clear_dry_history();f->contiguous=false;f->wake.notify();}
        return p;
    }
    const auto ts=p->timestamp;
    if(f->contiguous&&ts&&f->expected&&(ts>f->expected?ts-f->expected:f->expected-ts)>100000000ULL){
        f->pipeline.fail();f->pipeline.clear_dry_history();f->wake.notify();
    }
    f->contiguous=true;f->expected=ts?ts+uint64_t(p->frames)*1000000000ULL/48000:0;
    auto* l=reinterpret_cast<float*>(p->data[0]);
    auto* r=get_audio_channels(ai.speakers)==2?reinterpret_cast<float*>(p->data[1]):nullptr;
    f->pipeline.process(l,r,p->frames,f->mix.load());
    f->wake.notify();
    return p;
}
}
void register_sound_fargan(){
    obs_source_info info{};info.id="lll.sound.fargan_filter";info.type=OBS_SOURCE_TYPE_FILTER;info.output_flags=OBS_SOURCE_AUDIO;
    info.get_name=name;info.create=create;info.destroy=destroy;info.get_defaults=defaults;info.get_properties=properties;info.update=update;info.filter_audio=process;obs_register_source(&info);
}
