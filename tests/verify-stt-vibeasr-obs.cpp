#include <obs.h>
#include <obs-module.h>
#include <callback/proc.h>
#include <util/platform.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>
#include <string>
#include <chrono>
#include <thread>
#include <algorithm>
#include <mutex>
using namespace std::chrono_literals;
static std::mutex ui_mutex;
static std::vector<std::pair<obs_task_t,void*>> ui_tasks;
static void queue_ui(obs_task_t task,void* ptr,bool wait){
    if(wait){std::abort();}
    std::lock_guard lock(ui_mutex);ui_tasks.emplace_back(task,ptr);
}
static void drain_ui(){
    std::vector<std::pair<obs_task_t,void*>> tasks;
    {std::lock_guard lock(ui_mutex);tasks.swap(ui_tasks);}
    for(auto& t:tasks)t.first(t.second);
}

static const char* name(void*){return "STT audio fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static obs_source_info input={.id="sound_stt_fixture",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy};
struct Result{std::string status,text;int64_t sequence=0,dropped=0,ms=0;bool available=false;};
static Result read(obs_source_t* f){
    Result r;calldata_t d{};
    if(proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_read_v1",&d)){
        r.status=calldata_string(&d,"status")?calldata_string(&d,"status"):"";
        r.text=calldata_string(&d,"text")?calldata_string(&d,"text"):"";
        r.sequence=calldata_int(&d,"sequence");r.dropped=calldata_int(&d,"dropped_samples");
        r.ms=calldata_int(&d,"inference_ms");r.available=calldata_bool(&d,"available");
    }calldata_free(&d);return r;
}
struct Dry {std::atomic<uint64_t> frames{0};std::atomic<bool> mismatch{false};std::atomic<double> power{0};};
static void capture(void* ptr,obs_source_t*,const audio_data* a,bool){
    auto* d=static_cast<Dry*>(ptr);if(!a->data[0]||!a->data[1])return;
    auto* l=reinterpret_cast<const float*>(a->data[0]);auto* r=reinterpret_cast<const float*>(a->data[1]);
    double p=0;for(size_t i=0;i<a->frames;++i){p+=l[i]*l[i];if(std::abs(r[i]-.5f*l[i])>1e-6)d->mismatch=true;}
    double old=d->power.load();while(!d->power.compare_exchange_weak(old,old+p)){}
    d->frames+=a->frames;
}
static int streaming_partials=0;
static std::string last_streaming_partial;
static void feed(obs_source_t* s,const std::vector<float>& data,uint32_t rate,obs_source_t* f,std::string& transcript,int64_t& seq){
    const size_t block=rate/100;std::vector<float> l(block),r(block);
    uint64_t start=os_gettime_ns();
    const auto clock=std::chrono::steady_clock::now();
    for(size_t pos=0;pos<data.size();pos+=block){
        for(size_t i=0;i<block;++i){l[i]=pos+i<data.size()?data[pos+i]:0;r[i]=l[i]*.5f;}
        obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());
        a.frames=block;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=rate;a.timestamp=start+pos*1000000000ULL/rate;
        obs_source_output_audio(s,&a);std::this_thread::sleep_until(clock+std::chrono::nanoseconds((pos+block)*1000000000ULL/rate));drain_ui();
        auto t=read(f);if(t.available&&t.sequence!=seq){transcript+=" "+t.text;seq=t.sequence;}
        calldata_t partial{};
        if(proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_read_v2",&partial)&&
           calldata_bool(&partial,"available")&&!calldata_bool(&partial,"final")){
            const char* raw=calldata_string(&partial,"text");
            if(raw&&last_streaming_partial!=raw){last_streaming_partial=raw;++streaming_partials;}
        }
        calldata_free(&partial);
    }
}
int main(int argc,char** argv){
    if(argc!=6||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_set_ui_task_handler(queue_ui);drain_ui();
    constexpr uint32_t rate=48000;
    obs_audio_info ai{};ai.samples_per_sec=rate;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 3;
    obs_module_t* m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
    auto* p=obs_get_source_properties("lll.sound.stt_filter");
    auto* d=obs_data_create();obs_data_set_string(d,"backend","vibeasr");
    if(!p||!obs_properties_get(p,"backend"))return 5;
    obs_property_modified(obs_properties_get(p,"backend"),d);
    bool picker=obs_property_visible(obs_properties_get(p,"vibeasr_model_root"))&&
        obs_property_visible(obs_properties_get(p,"vibeasr_threads"))&&
        !obs_property_visible(obs_properties_get(p,"model_path"));
    printf("VIBEASR_PICKER=%d\n",picker);obs_properties_destroy(p);if(!picker)return 6;
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=320;v.base_height=v.output_height=240;v.output_format=VIDEO_FORMAT_RGBA;v.colorspace=VIDEO_CS_DEFAULT;v.range=VIDEO_RANGE_DEFAULT;v.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 7;
    obs_module_t* text=nullptr;
    if(obs_open_module(&text,"/usr/local/lib/obs-plugins/text-freetype2.so","/usr/local/share/obs/obs-plugins/text-freetype2")!=MODULE_SUCCESS||!obs_init_module(text))return 8;
    auto* target=obs_source_create("text_ft2_source_v2","VibeASR test captions",nullptr,nullptr);
    if(!target)target=obs_source_create("text_ft2_source","VibeASR test captions",nullptr,nullptr);
    obs_register_source(&input);auto* s=obs_source_create("sound_stt_fixture","VibeASR test input",nullptr,nullptr);
    if(!target||!s)return 9;
    obs_data_set_string(d,"vibeasr_model_root",argv[3]);if(std::string(argv[4])!="-")obs_data_set_string(d,"vibeasr_worker",argv[4]);
    obs_data_set_int(d,"vibeasr_threads",3);obs_data_set_string(d,"caption_target",obs_source_get_uuid(target));
    obs_data_set_int(d,"max_phrase_ms",15000);obs_data_set_int(d,"silence_ms",1500);obs_data_set_int(d,"caption_hold_ms",15000);
    auto* f=obs_source_create("lll.sound.stt_filter","VibeASR",d,nullptr);if(!f)return 10;
    obs_source_filter_add(s,f);obs_set_output_source(1,s);obs_source_set_audio_mixers(s,1);obs_source_inc_active(s);obs_source_set_audio_active(s,true);
    Dry dry;obs_source_add_audio_capture_callback(s,capture,&dry);
    auto wait_status=[&](const char* expected,int ms){for(int i=0;i<ms/20;++i){drain_ui();if(read(f).status==expected)return true;std::this_thread::sleep_for(20ms);}return false;};
    bool ready=wait_status("ready",40000);
    calldata_t runtime{};bool status=proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_runtime_v1",&runtime)&&
        std::string(calldata_string(&runtime,"device")?calldata_string(&runtime,"device"):"")=="CPU";calldata_free(&runtime);
    printf("VIBEASR_READY_CPU=%d\n",ready&&status);
    std::ifstream file(argv[5],std::ios::binary|std::ios::ate);auto bytes=file.tellg();if(bytes<=0||bytes%4)return 11;
    std::vector<float> audio(size_t(bytes)/4);file.seekg(0);file.read(reinterpret_cast<char*>(audio.data()),bytes);
    audio.resize(audio.size()+rate*2,0);std::string transcript;int64_t seq=0;
    if(ready)feed(s,audio,rate,f,transcript,seq);
    for(int i=0;i<900&&!seq;++i){drain_ui();auto r=read(f);if(r.available&&r.sequence!=seq){transcript+=" "+r.text;seq=r.sequence;}std::this_thread::sleep_for(50ms);}
    drain_ui();auto result=read(f);auto* cfg=obs_source_get_settings(target);std::string caption=obs_data_get_string(cfg,"text");obs_data_release(cfg);
    bool recognized=seq>0&&transcript.find("middle classes")!=std::string::npos;
    bool routed=!caption.empty()&&caption==result.text;bool dry_ok=!dry.mismatch&&dry.frames>0&&dry.power>0&&result.dropped==0;
    printf("VIBEASR_FINAL=%d CAPTION=%d DRY=%d DROP=%lld PARTIALS=%d TEXT=%s\n",recognized,routed,dry_ok,(long long)result.dropped,streaming_partials,result.text.c_str());
    obs_data_set_string(d,"vibeasr_model_root","/nonexistent");obs_source_update(f,d);bool missing=wait_status("model_error",5000);
    obs_data_set_string(d,"vibeasr_model_root",argv[3]);obs_source_update(f,d);bool recovered=wait_status("ready",40000);
    obs_source_set_enabled(f,false);bool disabled=wait_status("off",5000);printf("VIBEASR_MISSING=%d RECOVERY=%d DISABLED=%d\n",missing,recovered,disabled);
    obs_data_release(d);obs_source_remove_audio_capture_callback(s,capture,&dry);obs_source_filter_remove(s,f);obs_source_release(f);obs_source_dec_active(s);obs_set_output_source(1,nullptr);obs_source_release(s);obs_source_release(target);drain_ui();obs_shutdown();
    return ready&&status&&recognized&&routed&&dry_ok&&!streaming_partials&&missing&&recovered&&disabled?0:1;
}
