#include <obs.h>
#include <obs-module.h>
#include <util/platform.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <thread>
#include <algorithm>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FARGAN OBS FAIL %d %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
static const char* name(void*){return "FARGAN fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
struct Stats{unsigned count=0;double energy=0,diff=0;bool finite=true;};
static void capture(void* p,obs_source_t*,const audio_data* a,bool){
    auto& s=*static_cast<Stats*>(p);
    auto* l=reinterpret_cast<const float*>(a->data[0]);auto* r=reinterpret_cast<const float*>(a->data[1]);
    if(!l||!r){s.finite=false;return;}
    for(unsigned j=0;j<a->frames;++j){s.energy+=l[j]*l[j];double d=l[j]-r[j];s.diff+=d*d;s.finite&=std::isfinite(l[j])&&std::isfinite(r[j])&&std::abs(l[j])<=1&&std::abs(r[j])<=1;}
    s.count+=a->frames;
}
static long long stat(obs_source_t* f,const char* key){
    calldata_t c{};calldata_init(&c);bool ok=proc_handler_call(obs_source_get_proc_handler(f),"sound_fargan_status_v1",&c);
    auto n=ok?calldata_int(&c,key):-1;calldata_free(&c);return n;
}
int main(int argc,char** argv){
    CHECK(argc==3&&obs_startup("en-US",nullptr,nullptr));
    obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;CHECK(obs_reset_audio(&ai));
    obs_module_t* m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS&&obs_init_module(m));
    CHECK(obs_get_source_output_flags("lll.sound.fargan_filter")&OBS_SOURCE_AUDIO);
    obs_source_info i{};i.id="fargan_fixture";i.type=OBS_SOURCE_TYPE_INPUT;i.output_flags=OBS_SOURCE_AUDIO;i.get_name=name;i.create=create;i.destroy=destroy;obs_register_source(&i);
    auto* src=obs_source_create(i.id,"Speech",nullptr,nullptr);auto* cfg=obs_data_create();obs_data_set_double(cfg,"mix",1.);
    auto* f=obs_source_create("lll.sound.fargan_filter","FARGAN",cfg,nullptr);CHECK(src&&f);
    auto* props=obs_source_properties(f);CHECK(props&&obs_properties_get(props,"mix"));obs_properties_destroy(props);
    obs_source_filter_add(src,f);obs_set_output_source(1,src);obs_source_inc_active(src);obs_source_set_audio_active(src,true);
    uint64_t sent=0,stamp=os_gettime_ns();auto begin=std::chrono::steady_clock::now();
    auto stream=[&](unsigned rounds,bool speech,Stats* stats=nullptr){
        if(stats)obs_source_add_audio_capture_callback(src,capture,stats);
        for(unsigned k=0;k<rounds;++k){
            std::array<float,480> l{},r{};
            for(unsigned j=0;j<480;++j){double t=(sent+j)/48000.;l[j]=speech?float((.18+.05*std::sin(t*8))*std::sin(t*900+3*std::sin(t*4))+.08*std::sin(t*1800)+.04*std::sin(t*2700)):0;r[j]=l[j]*.5f;}
            obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());a.frames=480;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=48000;a.timestamp=stamp+sent*1000000000ULL/48000;
            obs_source_output_audio(src,&a);sent+=480;std::this_thread::sleep_until(begin+std::chrono::nanoseconds(sent*1000000000ULL/48000));
        }
        if(stats)obs_source_remove_audio_capture_callback(src,capture,stats);
    };
    stream(50,true);Stats wet;stream(100,true,&wet);
    auto hops=stat(f,"hops"),maxns=stat(f,"max_ns"),restarts=stat(f,"restarts");
    CHECK(stat(f,"status")==1&&stat(f,"delay_ms")==200&&hops>=70&&restarts==0);
    CHECK(wet.finite&&wet.count>=47000&&wet.energy>1&&wet.diff<1e-5);
    obs_data_set_double(cfg,"mix",0);obs_source_update(f,cfg);stream(40,true);
    Stats dry;stream(80,true,&dry);CHECK(dry.finite&&dry.energy>1&&dry.diff>1);
    obs_data_set_double(cfg,"mix",1);obs_source_update(f,cfg);stream(60,false);
    Stats silent;stream(40,false,&silent);CHECK(silent.finite&&silent.energy<1e-6);
    std::printf("FARGAN_OBS_PASS hops=%lld max_worker_us=%.3f restarts=%lld wet_energy=%g wet_stereo_diff=%g dry_stereo_diff=%g silence=%g\n",hops,maxns/1000.,restarts,wet.energy,wet.diff,dry.diff,silent.energy);
    obs_set_output_source(1,nullptr);obs_source_dec_active(src);obs_source_filter_remove(src,f);obs_source_release(f);obs_source_release(src);obs_data_release(cfg);obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
