// Isolated real-PCM test. All upstream consumer calls, including snapshot(),
// remain on one owner thread; this does not test the upstream seqlocks.
#include <brosoundml/audio.h>
#include <brosoundml/listen_bus.h>
#include <brotensor/runtime.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <tuple>
namespace b=brosoundml;
static auto fields(const b::SensorSnapshot& s){
    return std::tie(s.frames,s.t,s.rms,s.peak,s.db,s.voice,s.noise_floor_db,s.snr_db,
        s.voice_frames,s.voice_events,s.last_voice_frame,s.flux,s.onset,s.onsets,
        s.last_onset_frame,s.periodicity,s.dominant_hz,s.tonal,s.tonal_frames,
        s.tonal_events,s.last_tonal_frame,s.centroid);
}
static void require(bool v,const char*why){if(!v)throw std::runtime_error(why);}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    auto audio=b::read_wav(argv[1]);
    require(audio.sample_rate==16000&&audio.samples.size()>=16000&&audio.samples.size()<=16000*60,"fixture geometry");
    require(std::all_of(audio.samples.begin(),audio.samples.end(),[](float x){return std::isfinite(x);}),"finite fixture");
    b::ListenBus bus; b::SensorHub driven,standalone;
    bus.check_compatible(driven);
    const auto count=audio.samples.size();
    std::vector<double> timings;
    for(size_t i=0;i<count;){
        auto n=std::min<size_t>(320,count-i);
        auto start=std::chrono::steady_clock::now();
        auto result=bus.feed(audio.samples.data()+i,int(n),&driven,nullptr);
        timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        auto direct=standalone.feed(audio.samples.data()+i,int(n));
        require(direct==result.frames&&fields(driven.snapshot())==fields(standalone.snapshot()),"shared front-end discrepancy");
        i+=n;
    }
    auto s=driven.snapshot();
    require(s.frames==1+int64_t((count-400)/160)&&s.voice_events>0&&s.onsets>0,"missing real signal");
    bus.reset();driven.reset();
    require(driven.snapshot().frames==0&&driven.snapshot().onsets==0,"reset state");
    // Replay with a different packet geometry. Same stream timeline and final state.
    for(size_t i=0;i<count;){
        auto n=std::min<size_t>(997,count-i);
        bus.feed(audio.samples.data()+i,int(n),&driven,nullptr);i+=n;
    }
    require(fields(s)==fields(driven.snapshot()),"packet boundary discrepancy");
    std::sort(timings.begin(),timings.end());
    std::cout<<"BROSOUNDML_LISTEN PASS samples="<<count<<" frames="<<s.frames
        <<" voice_events="<<s.voice_events<<" onsets="<<s.onsets<<" tonal_events="<<s.tonal_events
        <<" median_ms_per_20ms="<<timings[timings.size()/2]<<" max_ms="<<timings.back()<<"\n";
}
