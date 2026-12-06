#include <obs.h>
#include <obs-module.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <string>
using namespace std::chrono_literals;
struct Capture {
    std::atomic<uint64_t> frames{0},nz{0},bad{0},hash{14695981039346656037ULL};
};
static void capture(void* ptr,obs_source_t*,const audio_data* a,bool){
    auto& c=*static_cast<Capture*>(ptr);
    if(!a->data[0]||!a->data[1]){++c.bad;return;}
    auto hash=c.hash.load();
    for(unsigned ch=0;ch<2;++ch){
        const auto* f=reinterpret_cast<const float*>(a->data[ch]);
        for(unsigned i=0;i<a->frames;++i){
            if(!std::isfinite(f[i])||std::abs(f[i])>1.001f)++c.bad;
            if(std::abs(f[i])>.001f)++c.nz;
            uint32_t bits=0;std::memcpy(&bits,&f[i],4);
            hash=(hash^bits)*1099511628211ULL;
        }
    }
    c.hash=hash;c.frames+=a->frames;
}
static int64_t status(obs_source_t* s,const char* key){
    calldata_t d{};bool ok=proc_handler_call(obs_source_get_proc_handler(s),"sound_diffusion_status_v1",&d);
    auto n=ok?calldata_int(&d,key):-1;calldata_free(&d);return n;
}
static bool wait(obs_source_t* s,const char* key,int64_t target){
    for(int i=0;i<2000;++i){if(status(s,key)>=target)return true;std::this_thread::sleep_for(20ms);}
    return false;
}
static bool button(obs_source_t* s,const char* key){
    auto* p=obs_source_properties(s);auto* b=obs_properties_get(p,key);
    if(b)obs_property_button_clicked(b,s);
    obs_properties_destroy(p);return b!=nullptr;
}
int main(int argc,char** argv){
    if(argc!=5||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_audio_info ai{};ai.samples_per_sec=44100;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 3;
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
    v.base_width=v.output_width=320;v.base_height=v.output_height=240;v.output_format=VIDEO_FORMAT_RGBA;
    v.colorspace=VIDEO_CS_DEFAULT;v.range=VIDEO_RANGE_DEFAULT;v.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 4;
    obs_module_t* m=nullptr;
    if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 5;
    auto* cfg=obs_data_create();
    obs_data_set_string(cfg,"models_dir",argv[3]);obs_data_set_string(cfg,"prompt","warm toy keyboard melody and drums");
    obs_data_set_double(cfg,"duration",2);obs_data_set_int(cfg,"steps",8);obs_data_set_int(cfg,"seed",42);
    auto* s=obs_source_create("lll.sound.audio_diffusion_source","LoRA controls fixture",cfg,nullptr);
    if(!s)return 6;
    auto* props=obs_source_properties(s);
    bool fields=obs_properties_get(props,"lora_a_filter")&&obs_properties_get(props,"lora_b_filter")&&
        obs_properties_get(props,"lora_a_sigma_min")&&obs_properties_get(props,"lora_a_sigma_max")&&
        obs_properties_get(props,"lora_b_sigma_min")&&obs_properties_get(props,"lora_b_sigma_max");
    obs_properties_destroy(props);
    if(!fields){std::printf("SA3_ADAPTER_OBS fields=0 pass=0\n");obs_source_release(s);obs_data_release(cfg);obs_wait_for_destroy_queue();obs_shutdown();return 1;}
    Capture c;obs_source_add_audio_capture_callback(s,capture,&c);
    obs_set_output_source(1,s);obs_source_set_audio_mixers(s,1);obs_source_set_audio_active(s,true);
    std::this_thread::sleep_for(350ms);
    bool ok=true;int count=0,failures=0;
    auto render=[&](){
        obs_source_update(s,cfg);const auto before=c.frames.load(),nz=c.nz.load();c.hash=14695981039346656037ULL;
        ++count;const bool played=button(s,"generate")&&wait(s,"completed",count)&&wait(s,"played",count);
        auto frames=c.frames-before;ok=ok&&played&&frames==88200&&c.nz>nz+1000&&!c.bad;
        auto h=c.hash.load();std::printf("SA3_ADAPTER_OBS_AUDIO case=%d frames=%llu hash=%llu pass=%d\n",count,(unsigned long long)frames,(unsigned long long)h,ok);return h;
    };
    auto rejected=[&](){obs_source_update(s,cfg);++failures;return button(s,"generate")&&wait(s,"failed",failures)&&status(s,"completed")==count&&status(s,"played")==count;};
    const auto baseline=render(),repeat=render();ok=ok&&baseline==repeat;
    obs_data_set_string(cfg,"lora_a",argv[4]);const auto full=render();ok=ok&&full!=baseline;
    obs_data_set_string(cfg,"lora_a_filter","dit.0.self.qkv");const auto excluded=render();ok=ok&&excluded==baseline;
    obs_data_set_string(cfg,"lora_a_filter","");obs_data_set_double(cfg,"lora_a_sigma_max",.5);const auto scheduled=render();ok=ok&&scheduled!=full;
    obs_data_set_double(cfg,"lora_a_sigma_min",.8);ok=ok&&rejected();
    obs_data_set_double(cfg,"lora_a_sigma_min",0);obs_data_set_string(cfg,"alternate_prompt","electric guitar");ok=ok&&rejected();
    obs_data_set_double(cfg,"lora_a_sigma_max",1);obs_data_set_string(cfg,"lora_a","");obs_data_set_string(cfg,"alternate_prompt","");
    obs_data_set_string(cfg,"lora_b",argv[4]);obs_data_set_bool(cfg,"automate_b",true);obs_data_set_string(cfg,"lora_b_filter","dit.0.self.qkv");
    render();obs_data_set_double(cfg,"lora_b_sigma_max",.5);ok=ok&&rejected();
    obs_source_remove_audio_capture_callback(s,capture,&c);obs_set_output_source(1,nullptr);
    obs_source_release(s);obs_data_release(cfg);obs_wait_for_destroy_queue();obs_shutdown();
    std::printf("SA3_ADAPTER_OBS fields=1 pass=%d\n",ok);return ok?0:1;
}
