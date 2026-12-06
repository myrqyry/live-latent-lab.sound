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
#include "engines/micro_vad.hpp"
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
    int64_t score=0,scores=0;
    uint64_t epoch=0;
    Clock::time_point updated{};
    // Callback-owned continuity watermark.
    uint64_t last_timestamp=0,last_epoch=0;
    uint32_t last_frames=0;
};
void run(Worker* s){
    try {
        while(!s->stopping.load()){
            stts::micro::VadStream vad;
            const resample_info in={s->rate,AUDIO_FORMAT_FLOAT_PLANAR,SPEAKERS_MONO};
            const resample_info out={16000,AUDIO_FORMAT_FLOAT_PLANAR,SPEAKERS_MONO};
            std::unique_ptr<audio_resampler_t,decltype(&audio_resampler_destroy)> rs(
                audio_resampler_create(&out,&in),audio_resampler_destroy);
            if(!rs||!vad.init())throw std::runtime_error("Micro VAD initialization failed");
            const auto e=s->capture.activate();
            if(!e)throw std::runtime_error("Micro VAD epoch unavailable");
            {std::lock_guard<std::mutex> lock(s->mutex);s->status="ready";s->epoch=0;}
            std::array<float,2048> input{};
            std::array<int16_t,16000> pcm{};
            std::array<uint8_t,5> recent{};
            size_t pos=0,count=0;
            while(!s->stopping.load()&&s->capture.current(e)){
                const auto ticket=s->wake.sequence();
                auto n=s->capture.prepare(e)?s->capture.read(e,input.data(),input.size()):0;
                if(!n){s->wake.wait(ticket,50);continue;}
                const uint8_t* src[MAX_AUDIO_CHANNELS]{reinterpret_cast<const uint8_t*>(input.data())};
                uint8_t* dst[MAX_AUDIO_CHANNELS]{};
                uint32_t frames=0;uint64_t offset=0;
                if(!audio_resampler_resample(rs.get(),dst,&frames,&offset,src,uint32_t(n))||frames>pcm.size()||(frames&&!dst[0]))
                    throw std::runtime_error("Micro VAD resampler failed");
                const auto* f=reinterpret_cast<const float*>(dst[0]);
                for(size_t i=0;i<frames;++i)
                    pcm[i]=int16_t(std::clamp(std::isfinite(f[i])?std::lround(std::clamp(f[i],-1.f,1.f)*32768.f):0L,-32768L,32767L));
                if(!vad.feed(pcm.data(),frames,[&](uint8_t value){
                    recent[pos++%recent.size()]=value;count=std::min(count+1,recent.size());
                    int sum=0;for(auto v:recent)sum+=v;
                    std::lock_guard<std::mutex> lock(s->mutex);
                    if(s->capture.current(e)&&!s->stopping.load()){
                        s->score=sum/int(count);++s->scores;s->epoch=e;s->updated=Clock::now();
                    }
                }))throw std::runtime_error("Micro VAD inference failed");
            }
        }
    } catch(const std::exception& ex){
        s->capture.pause();
        std::lock_guard<std::mutex> lock(s->mutex);s->status="error";s->epoch=0;
        blog(LOG_WARNING,"[Sound/Micro VAD] %s",ex.what());
    } catch(...){
        s->capture.pause();
        std::lock_guard<std::mutex> lock(s->mutex);s->status="error";s->epoch=0;
    }
}
void snapshot(void* ptr,calldata_t* d){
    auto* s=static_cast<Worker*>(ptr);
    std::lock_guard<std::mutex> lock(s->mutex);
    bool available=s->capture.current(s->epoch)&&Clock::now()-s->updated<std::chrono::milliseconds(500);
    calldata_set_bool(d,"available",available);
    calldata_set_int(d,"score",available?s->score:0);
    calldata_set_int(d,"scores",s->scores);
    calldata_set_int(d,"dropped_samples",s->dropped.load());
    calldata_set_string(d,"status",available?"ready":
        s->epoch&&s->capture.current(s->epoch)?"stale":s->status);
}
const char* name(void*){return "lll.sound Micro Voice Activity (experimental)";}
obs_properties_t* properties(void*){
    auto* p=obs_properties_create();
    obs_properties_add_text(p,"note","Local CPU advisory speech-activity analysis. Audio passes through unchanged. Shared Sound signal: Voice activity. Read-only sound_micro_vad_read_v1 procedure; score 0–255, not calibrated confidence. Music may trigger it.",OBS_TEXT_INFO);
    return p;
}
void* create(obs_data_t*,obs_source_t* source){
    auto* audio=obs_get_audio();if(!audio)return nullptr;
    const auto hz=audio_output_get_sample_rate(audio);const auto ch=audio_output_get_channels(audio);
    if((hz!=44100&&hz!=48000)||!ch||ch>MAX_AUDIO_CHANNELS)return nullptr;
    try{
        auto s=std::make_unique<Worker>(hz,ch);
        auto* handler=obs_source_get_proc_handler(source);if(!handler)return nullptr;
        s->thread=std::thread(run,s.get());
        proc_handler_add(handler,"void sound_micro_vad_read_v1(out bool available, out int score, out int scores, out int dropped_samples, out string status)",snapshot,s.get());
        sound_signals::register_broker(source);
        return s.release();
    }catch(...){return nullptr;}
}
void destroy(void* ptr){
    std::unique_ptr<Worker> s(static_cast<Worker*>(ptr));if(!s)return;
    s->stopping=true;s->capture.pause();s->wake.notify();if(s->thread.joinable())s->thread.join();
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
    .id="lll.sound.micro_vad",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_AUDIO,
    .get_name=name,.create=create,.destroy=destroy,.get_properties=properties,.filter_audio=filter_audio
};
}
void register_sound_micro_vad(){obs_register_source(&info);}
