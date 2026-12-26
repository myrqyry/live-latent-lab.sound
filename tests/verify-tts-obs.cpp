// Real speech via the production OBS source, actual backend and audio capture.
#include <obs.h>
#include <obs-module.h>
#include <cmath>
#include <cstdio>
#include <atomic>
#include <chrono>
#include <thread>
#include <string>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <signal.h>
#include <fstream>
using namespace std::chrono_literals;
struct Capture {
    std::atomic<uint64_t> frames{0},nonzero{0},bad{0},first{0},last{0};
    std::atomic<uint64_t> max_gap{0},end{0};
    std::atomic<uint64_t> fingerprint{14695981039346656037ULL};
};
static void capture(void* ptr,obs_source_t*,const audio_data* data,bool){
    auto& s=*static_cast<Capture*>(ptr);
    const auto* p=reinterpret_cast<const float*>(data->data[0]);
    if(!p)return;
    uint64_t nz=0, hash=s.fingerprint.load();
    for(unsigned i=0;i<data->frames;++i){
        if(!std::isfinite(p[i]))++s.bad;
        if(std::abs(p[i])>.001f)++nz;
        uint32_t bits;std::memcpy(&bits,p+i,sizeof(bits));
        hash=(hash^bits)*1099511628211ULL;
    }
    if(!s.first.load())s.first=data->timestamp;
    if(s.last.load()>data->timestamp)++s.bad;
    auto previous=s.end.load();if(previous&&data->timestamp>previous){auto gap=data->timestamp-previous;if(gap>s.max_gap.load())s.max_gap=gap;}
    s.end=data->timestamp+uint64_t(data->frames)*1000000000ULL/48000;
    s.last=data->timestamp;s.fingerprint=hash;s.frames+=data->frames;s.nonzero+=nz;
}
static int64_t count(obs_source_t* s,const char* key){
    calldata_t args{};const bool ok=proc_handler_call(obs_source_get_proc_handler(s),"sound_tts_status_v1",&args);
    int64_t n=ok?calldata_int(&args,key):-1;calldata_free(&args);return n;
}
static bool wait_count(obs_source_t* s,int expected,int seconds=25){
    for(int i=0;i<seconds*20;++i){
        if(count(s,"failed")!=0)return false;
        if(count(s,"completed")==expected)return true;
        std::this_thread::sleep_for(50ms);
    }
    return false;
}
static std::string actions(obs_source_t* s){
    calldata_t c{};std::string result;
    if(proc_handler_call(obs_source_get_proc_handler(s),"mqr_source_actions_v1",&c))
        if(const char* raw=calldata_string(&c,"json"))result=raw;
    calldata_free(&c);return result;
}
static bool action(obs_source_t* s,const char* id){
    calldata_t c{};calldata_set_string(&c,"id",id);
    const bool ok=proc_handler_call(obs_source_get_proc_handler(s),"mqr_source_action_v1",&c)&&calldata_bool(&c,"accepted");
    calldata_free(&c);return ok;
}
static void button(obs_source_t* s,const char* key){
    auto* p=obs_source_properties(s);auto* b=obs_properties_get(p,key);
    if(b)obs_property_button_clicked(b,s);
    obs_properties_destroy(p);
}
int main(int argc,char** argv){
    if(argc!=5)return 2;
    if(!obs_startup("en-US",nullptr,nullptr))return 3;
    obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 4;
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
    v.base_width=v.output_width=320;v.base_height=v.output_height=240;v.output_format=VIDEO_FORMAT_RGBA;
    v.colorspace=VIDEO_CS_DEFAULT;v.range=VIDEO_RANGE_DEFAULT;v.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 5;
    obs_module_t* module=nullptr;
    if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 6;
    if(std::string(argv[3])=="managed_recovery"){
        const char* assets=std::getenv("SOUND_TEST_MANAGED_READER_ASSETS");
        if(!assets)return 80;
        auto* cfg=obs_data_create();
        obs_data_set_string(cfg,"backend","piper");
        obs_data_set_string(cfg,"voice_piper",argv[4]);
        obs_data_set_string(cfg,"reader_assets",assets);
        obs_data_set_string(cfg,"speech_input","plugin");
        auto* source=obs_source_create("lll.sound.tts_source","Managed recovery fixture",cfg,nullptr);
        auto* other=obs_source_create("lll.sound.tts_source","Managed recovery peer",cfg,nullptr);
        obs_data_release(cfg);
        if(!source||!other){if(source)obs_source_release(source);if(other)obs_source_release(other);obs_shutdown();return 81;}
        Capture audio;
        obs_source_add_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,source);obs_source_set_audio_mixers(source,1);
        obs_source_set_audio_active(source,true);
        obs_set_output_source(2,other);obs_source_set_audio_mixers(other,1);
        obs_source_set_audio_active(other,true);
        auto pid=[](obs_source_t* src){
            calldata_t c{};proc_handler_call(obs_source_get_proc_handler(src),"sound_tts_reader_status_v1",&c);
            auto n=calldata_int(&c,"pid");calldata_free(&c);return n;
        };
        auto submit=[&]{
            calldata_t c{};calldata_set_string(&c,"text","Managed worker recovery test.");
            const bool ok=proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_enqueue_local_v1",&c)&&calldata_bool(&c,"accepted");
            calldata_free(&c);return ok;
        };
        for(int i=0;i<200&&(!pid(source)||!pid(other));++i)std::this_thread::sleep_for(50ms);
        const auto old=pid(source);
        bool first=old>0&&pid(other)==old&&submit()&&wait_count(source,1,10)&&audio.nonzero.load()>0;
        // Only signal the worker launched by the disposable test fixture.
        int64_t fixture_pid=0;
        std::ifstream(std::string(assets)+"/managed-recovery.pid")>>fixture_pid;
        bool killed=first&&fixture_pid==old&&kill(pid_t(old),SIGKILL)==0;
        int64_t next=0;
        if(killed)for(int i=0;i<200;++i){
            next=pid(source);
            if(next>0&&next!=old&&pid(other)==next)break;
            std::this_thread::sleep_for(50ms);
        }
        bool recovered=killed&&next>0&&next!=old&&pid(other)==next;
        const auto before=audio.nonzero.load();
        bool second=recovered&&submit()&&wait_count(source,2,10)&&audio.nonzero.load()>before;
        printf("SOUND_MANAGED_RECOVERY first=%d killed=%d restarted=%d second=%d old=%lld next=%lld\n",
            first,killed,recovered,second,(long long)old,(long long)next);
        obs_source_remove_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(2,nullptr);obs_source_release(other);
        obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();
        const bool reaped=recovered&&kill(pid_t(old),0)==-1&&errno==ESRCH&&
            kill(pid_t(next),0)==-1&&errno==ESRCH;
        printf("SOUND_MANAGED_RECOVERY_REAPED=%d\n",reaped);
        return first&&killed&&recovered&&second&&reaped?0:82;
    }
    if(std::string(argv[3])=="local_delegate"||std::string(argv[3])=="sanotts_delegate"){
        const bool sano=std::string(argv[3])=="sanotts_delegate";
        auto* cfg=obs_data_create();
        obs_data_set_string(cfg,"backend",sano?"sanotts":"piper");
        obs_data_set_string(cfg,sano?"voice_sanotts":"voice_piper",argv[4]);
        if(auto* assets=std::getenv("SOUND_TEST_MANAGED_READER_ASSETS"))obs_data_set_string(cfg,"reader_assets",assets);
        obs_data_set_string(cfg,"speech_input","plugin");
        auto* source=obs_source_create("lll.sound.tts_source","Local delegation fixture",cfg,nullptr);
        obs_data_release(cfg);
        if(!source)return 40;
        Capture audio;
        obs_source_add_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,source);obs_source_set_audio_mixers(source,1);
        obs_source_set_audio_active(source,true);
        auto route=[&]{
            calldata_t c{};bool ok=proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_local_route_v1",&c)&&calldata_bool(&c,"available");
            calldata_free(&c);return ok;
        };
        auto submit=[&]{
            calldata_t c{};calldata_set_string(&c,"text","A local speech test.");
            bool ok=proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_enqueue_local_v1",&c)&&calldata_bool(&c,"accepted");
            calldata_free(&c);return ok;
        };
        std::this_thread::sleep_for(350ms);
        bool ok=route()&&submit()&&wait_count(source,1)&&audio.nonzero.load()>0;
        auto ticket=[&]{
            calldata_t c{};calldata_set_string(&c,"text","A tracked local speech test.");
            auto id=proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_enqueue_local_ticket_v1",&c)&&calldata_bool(&c,"accepted")?calldata_int(&c,"request"):0;
            calldata_free(&c);return id;
        };
        auto state=[&](int64_t id){
            calldata_t c{};calldata_set_int(&c,"request",id);std::string result;
            if(proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_request_status_v1",&c))
                if(auto*raw=calldata_string(&c,"state"))result=raw;
            calldata_free(&c);return result;
        };
        auto first=ticket(),second=ticket();
        ok=ok&&first>0&&second>first&&wait_count(source,3)&&state(first)=="audio_submitted"&&state(second)=="audio_submitted";
        auto cancel1=ticket(),cancel2=ticket();
        ok=ok&&cancel1>second&&cancel2>cancel1&&action(source,"stop")&&
            state(cancel1)=="cancelled"&&state(cancel2)=="cancelled"&&state(first)=="audio_submitted"&&state(99999)=="unknown";
        if(sano&&ok){
            auto pid=[&]{calldata_t c{};proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_reader_status_v1",&c);
                auto value=calldata_int(&c,"pid");calldata_free(&c);return value;};
            const auto old=pid();
            // This is the isolated fixture-owned worker, never the user's running OBS.
            bool recovered=old>0&&kill(pid_t(old),SIGKILL)==0;
            for(int i=0;i<160&&recovered&&(pid()==old||pid()<=0);++i)std::this_thread::sleep_for(50ms);
            recovered=recovered&&pid()>0&&pid()!=old&&kill(pid_t(old),0)==-1&&errno==ESRCH;
            auto id=recovered?ticket():0;
            recovered=recovered&&id>0&&wait_count(source,4)&&state(id)=="audio_submitted";
            printf("SOUND_SANOTTS_WORKER_RECOVERY pass=%d\n",recovered);
            ok=ok&&recovered;
        }
        auto* cloud=obs_source_get_settings(source);
        obs_data_set_string(cloud,"backend","edge");obs_data_set_bool(cloud,"stt_allow_cloud",true);
        obs_source_update(source,cloud);obs_data_release(cloud);
        ok=ok&&!route()&&!submit()&&!ticket();
        obs_source_remove_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,nullptr);obs_source_release(source);obs_shutdown();
        printf("SOUND_LOCAL_DELEGATE_PASS=%d\n",ok);return ok?0:41;
    }
    if(std::string(argv[3])=="spectral_vocal_switch"){
        auto* d=obs_data_create();
        obs_data_set_string(d,"score","AA:250:196 REST:100 IY:250:220");
        auto* source=obs_source_create("lll.sound.vocal_synth_source","Vocal bank switching",d,nullptr);
        obs_data_release(d);
        if(!source)return 9;

        Capture audio;
        obs_source_add_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,source);obs_source_set_audio_mixers(source,1);
        obs_source_set_audio_active(source,true);
        std::this_thread::sleep_for(350ms);
        auto settings=[&](const char* voice,const char* score){
            auto* cfg=obs_source_get_settings(source);
            obs_data_set_string(cfg,"vocal_voice",voice);
            obs_data_set_string(cfg,"score",score);
            obs_source_update(source,cfg);obs_data_release(cfg);
        };
        constexpr auto score="AA:250:196 REST:100 IY:250:220";
        auto play_hash=[&](int n,uint64_t& hash){
            auto before=audio.frames.load();
            audio.fingerprint=14695981039346656037ULL;
            bool ok=action(source,"play")&&wait_count(source,n,15);
            hash=audio.fingerprint.load();
            return ok&&audio.frames-before==28800;
        };
        uint64_t original=0,alternate=0,recovered=0;
        bool ok=play_hash(1,original);
        settings("gotrax",score);
        ok=ok&&play_hash(2,alternate)&&original!=alternate;
        settings("default",score);
        ok=ok&&play_hash(3,recovered)&&original==recovered;
        settings("default","AA:3000:196");
        auto before=audio.frames.load();
        ok=ok&&action(source,"play");
        bool started=false;
        for(int i=0;i<250&&!started&&ok;++i){started=audio.frames>before+1000;std::this_thread::sleep_for(20ms);}
        // Only the bank changes, not the score: this must cancel the old generation.
        settings("gotrax","AA:3000:196");
        std::this_thread::sleep_for(250ms);before=audio.frames.load();
        std::this_thread::sleep_for(350ms);
        bool cancelled=started&&audio.frames==before&&count(source,"completed")==3&&count(source,"failed")==0;
        settings("gotrax",score);
        uint64_t after_cancel=0;
        ok=ok&&cancelled&&play_hash(4,after_cancel)&&after_cancel==alternate;
        settings("unknown",score);
        ok=ok&&!action(source,"play")&&count(source,"failed")==0&&audio.bad==0;
        std::printf("SOUND_VOCAL_SWITCH distinct=%d default_recovery=%d bank_cancel=%d alternate_recovery=%d pass=%d\n",
            original!=alternate,original==recovered,cancelled,after_cancel==alternate,ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();
        return ok?0:1;
    }
    if(std::string(argv[3])=="spectral_vocal"){
        auto* d=obs_data_create();
        const char* assets=std::getenv("SOUND_TEST_MANAGED_READER_ASSETS");
        if(assets)obs_data_set_string(d,"reader_assets",assets);
        obs_data_set_string(d,"score","AA:250:196 REST:100 IY:250:220");
        obs_data_set_string(d,"vocal_voice",argv[4]);
        auto* source=obs_source_create("lll.sound.vocal_synth_source","Vocal score",d,nullptr);
        obs_data_release(d);
        if(!source)return 9;
        auto* p=obs_source_properties(source);
        auto visible=[&](const char* k){auto* f=obs_properties_get(p,k);return f&&obs_property_visible(f);};
        auto* voices=obs_properties_get(p,"vocal_voice");
        bool has_voice=false;
        if(voices)for(size_t i=0;i<obs_property_list_item_count(voices);++i)has_voice|=std::string(obs_property_list_item_string(voices,i))==argv[4];
        bool picker=has_voice&&visible("score")&&!visible("lyrics")&&!visible("melody")&&!obs_properties_get(p,"backend");
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"vocal_mode","lyrics");
        obs_property_modified(obs_properties_get(p,"vocal_mode"),d);
        picker=picker&&!visible("score")&&visible("lyrics")&&visible("melody");
        obs_data_release(d);obs_properties_destroy(p);
        bool ok=picker&&actions(source).find("play")!=std::string::npos&&!action(source,"play");
        auto pid=[](obs_source_t* src){
            calldata_t c{};proc_handler_call(obs_source_get_proc_handler(src),"sound_tts_reader_status_v1",&c);
            auto value=calldata_int(&c,"pid");calldata_free(&c);return value;
        };
        int64_t managed_pid=0;
        if(assets){
            auto* cfg=obs_data_create();obs_data_set_string(cfg,"reader_assets",assets);
            obs_data_set_string(cfg,"backend","spectral");
            auto* speech=obs_source_create("lll.sound.tts_source","Spectral shared fixture",cfg,nullptr);
            obs_data_release(cfg);
            for(int i=0;speech&&i<200&&(!pid(source)||!pid(speech));++i)std::this_thread::sleep_for(50ms);
            managed_pid=pid(source);
            const bool shared=speech&&managed_pid>0&&pid(speech)==managed_pid;
            printf("SOUND_MANAGED_SPECTRAL_VOCAL_SHARED pid=%lld pass=%d\n",(long long)managed_pid,shared);
            ok&=shared;
            if(speech){obs_source_release(speech);obs_wait_for_destroy_queue();}
        }

        Capture audio;
        obs_source_add_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,source);obs_source_set_audio_mixers(source,1);
        obs_source_set_audio_active(source,true);
        std::this_thread::sleep_for(350ms);
        ok=ok&&action(source,"play")&&wait_count(source,1,15);
        const auto first=audio.frames.load();
        ok=ok&&first==28800&&audio.nonzero>1000;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"vocal_mode","lyrics");
        obs_data_set_string(d,"lyrics","Daisy!");
        obs_data_set_string(d,"melody","196:250+220:200+246.94:300 261.63:400");
        obs_source_update(source,d);obs_data_release(d);
        ok=ok&&action(source,"play")&&wait_count(source,2,15);
        const auto second=audio.frames.load()-first;
        ok=ok&&second==62880;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"vocal_mode","score");
        obs_data_set_string(d,"score","AA:3000:196:220");
        obs_source_update(source,d);obs_data_release(d);
        auto before=audio.frames.load();
        ok=ok&&action(source,"play");
        bool started=false;
        for(int i=0;i<250&&!started&&ok;++i){started=audio.frames>before+1000;std::this_thread::sleep_for(20ms);}
        // Editing while playing invalidates the old score generation.
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"score","IY:250:220");
        obs_source_update(source,d);obs_data_release(d);
        std::this_thread::sleep_for(250ms);before=audio.frames.load();
        std::this_thread::sleep_for(350ms);
        bool canceled=started&&audio.frames==before&&count(source,"completed")==2&&count(source,"failed")==0;
        ok=ok&&canceled&&action(source,"play")&&wait_count(source,3,15)&&audio.frames-before==12000;
        // Explicit Stop must also work.
        d=obs_source_get_settings(source);obs_data_set_string(d,"score","AA:2000:196");
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();ok=ok&&action(source,"play");started=false;
        for(int i=0;i<250&&!started&&ok;++i){started=audio.frames>before+1000;std::this_thread::sleep_for(20ms);}
        ok=ok&&started&&action(source,"stop");
        std::this_thread::sleep_for(250ms);before=audio.frames.load();
        std::this_thread::sleep_for(350ms);
        ok=ok&&audio.frames==before&&count(source,"completed")==3&&count(source,"failed")==0&&audio.bad==0;
        std::printf("SOUND_VOCAL_OBS picker=%d score_frames=%llu melisma_frames=%llu edit_cancel=%d completed=%lld bad=%llu pass=%d\n",picker,(unsigned long long)first,(unsigned long long)second,canceled,(long long)count(source,"completed"),(unsigned long long)audio.bad.load(),ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();
        if(assets){const bool reaped=managed_pid>0&&kill(pid_t(managed_pid),0)==-1&&errno==ESRCH;printf("SOUND_MANAGED_READER_REAPED pass=%d\n",reaped);ok&=reaped;}
        obs_shutdown();
        return ok?0:1;
    }
    const std::string backend=argv[3];const bool prefetch=backend=="prefetch"||backend=="prefetch_slow"||backend=="prefetch_cancel";const bool long_text=backend=="long"||prefetch;const bool options_test=backend=="options";const bool action_test=backend=="actions";const bool unified=backend=="unified"||long_text||options_test||action_test;
    const bool monitoring=(backend=="piper"||backend=="sanotts") && !std::getenv("SOUND_TTS_TEST_AUDITION");
    obs_source_t* text=nullptr;
    if(monitoring){
        obs_module_t* tm=nullptr;
        if(obs_open_module(&tm,"/usr/local/lib/obs-plugins/text-freetype2.so",
            "/usr/local/share/obs/obs-plugins/text-freetype2")!=MODULE_SUCCESS||!obs_init_module(tm))return 7;
        auto* cfg=obs_data_create();obs_data_set_string(cfg,"text","Hello from Live Latent Lab.");
        text=obs_source_create("text_ft2_source","Speech text fixture",cfg,nullptr);obs_data_release(cfg);
        if(!text)return 8;
    }
    auto* cfg=obs_data_create();
    obs_data_set_string(cfg,"text","Hello from Live Latent Lab.");
    if(text){obs_data_set_string(cfg,"text_source",obs_source_get_uuid(text));obs_data_set_bool(cfg,"monitor_text",true);}
    if(unified){
        obs_data_set_string(cfg,"backend",prefetch?"edge":"piper");
        obs_data_set_string(cfg,"voice_kokoro","am_michael");
        obs_data_set_string(cfg,"voice_tiktok","en_us_stitch");
    }
    if(!unified){
        if(backend=="spectral")obs_data_set_string(cfg,"text","Hello, Daisy! I love you.");
        if(backend=="bark"&&std::getenv("SOUND_BARK_SMART_PUNCTUATION"))obs_data_set_string(cfg,"text","Hello! It’s a local audio test.");
        obs_data_set_string(cfg,"backend",backend.c_str());
        obs_data_set_string(cfg,("voice_"+backend).c_str(),argv[4]);
    }
    if(backend=="moshi_native"&&std::getenv("SOUND_MOSHI_TEST_STREAM")){obs_data_set_bool(cfg,"moshi_streaming",true);obs_data_set_string(cfg,"text","The quick brown fox jumps over the lazy dog.");}
    const char* managed_assets=std::getenv("SOUND_TEST_MANAGED_READER_ASSETS");
    if(managed_assets)obs_data_set_string(cfg,"reader_assets",managed_assets);
    if(managed_assets&&backend=="scylla"){
        obs_data_set_string(cfg,"scylla_design_directory",std::getenv("SOUND_TEST_SCYLLA_DESIGNS"));
        obs_data_set_string(cfg,"scylla_preview_directory",std::getenv("SOUND_TEST_SCYLLA_SCRATCH"));
        if(std::getenv("SOUND_SCYLLA_TEST_V4"))obs_data_set_string(cfg,"scylla_generation","v4");
    }
    auto* source=obs_source_create("lll.sound.tts_source","Speech generator",cfg,nullptr);
    obs_data_release(cfg);
    if(!source)return 9;
    if(managed_assets){
        auto* fields=obs_source_properties(source);
        bool has=obs_properties_get(fields,"reader_assets")!=nullptr;
        obs_properties_destroy(fields);
        if(!has){std::puts("SOUND_MANAGED_READER_MISSING_PROPERTY=1");obs_source_release(source);obs_shutdown();return 19;}
    }
    if(std::getenv("SOUND_TTS_TEST_UX")){
        auto* fields=obs_source_properties(source);auto* d=obs_source_get_settings(source);
        auto visible=[&](const char* key){auto* f=obs_properties_get(fields,key);return f&&obs_property_visible(f);};
        auto set=[&](const char* key,const char* value){obs_data_set_string(d,key,value);auto* f=obs_properties_get(fields,key);return f&&obs_property_modified(f,d);};
        auto order=[&](const char* key){size_t i=0;for(auto* f=obs_properties_first(fields);f;obs_property_next(&f),++i)if(!strcmp(obs_property_name(f),key))return i;return size_t(-1);};
        bool placement=order("backend")<order("speech_input")&&order("text")<order("speak")&&order("speak")<order("zonos3_speed")&&order("stop")<order("retention_mode");
        bool manual=visible("text")&&visible("speak")&&visible("stop")&&!visible("monitor_text")&&!visible("stt_allow_cloud");
        obs_data_set_bool(d,"monitor_text",true);bool linked=set("text_source","saved-source")&&visible("monitor_text");
        linked=linked&&set("text_source","")&&!visible("monitor_text")&&obs_data_get_bool(d,"monitor_text");
        obs_data_set_bool(d,"stt_allow_cloud",true);
        bool relay=set("speech_input","stt")&&visible("stt_source")&&!visible("text")&&!visible("speak")&&visible("stop")&&!visible("stt_allow_cloud");
        relay=relay&&set("backend","edge")&&visible("stt_allow_cloud")&&visible("cloud_note")&&obs_data_get_bool(d,"stt_allow_cloud");
        relay=relay&&set("backend","zonos3")&&!visible("stt_allow_cloud")&&obs_data_get_bool(d,"stt_allow_cloud");
        bool plugin=set("speech_input","plugin")&&!visible("stt_source")&&visible("plugin_note")&&!visible("stt_allow_cloud")&&visible("stop");
        bool barge=visible("stt_barge_in")&&!obs_data_get_bool(d,"stt_barge_in")&&!visible("stt_source");
        obs_data_set_bool(d,"stt_barge_in",true);
        auto* interrupt=obs_properties_get(fields,"stt_barge_in");
        barge=barge&&interrupt&&obs_property_modified(interrupt,d)&&visible("stt_source")&&visible("stt_barge_note");
        barge=barge&&set("backend","edge")&&!visible("stt_barge_in")&&!visible("stt_source");
        barge=barge&&set("backend","zonos3")&&visible("stt_barge_in")&&visible("stt_source");
        obs_data_set_bool(d,"stt_barge_in",false);
        barge=barge&&obs_property_modified(interrupt,d)&&!visible("stt_source");
        plugin=plugin&&barge;
        plugin=plugin&&set("backend","tiktok")&&visible("stt_allow_cloud")&&set("speech_input","text")&&!visible("stt_allow_cloud")&&visible("text");
        bool names=set("backend","zonos3");auto* voices=obs_properties_get(fields,"voice_zonos3");bool savannah=false,imogen=false;
        for(size_t i=0;voices&&i<obs_property_list_item_count(voices);++i){std::string label=obs_property_list_item_name(voices,i),id=obs_property_list_item_string(voices,i);savannah|=id=="Savannah_en-American_F_1"&&label=="Savannah · American English";imogen|=id=="Imogen_en-British_F_1"&&label=="Imogen · British English";}
        names=names&&savannah&&imogen&&obs_property_list_item_count(voices)==27;
        bool ok=placement&&manual&&linked&&relay&&plugin&&names;
        printf("SOUND_TTS_UX placement=%d manual=%d linked=%d relay=%d plugin=%d names=%d pass=%d\n",placement,manual,linked,relay,plugin,names,ok);
        obs_data_release(d);obs_properties_destroy(fields);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    if(std::getenv("SOUND_TTS_TEST_AUDITION")){
        auto state=[&](){calldata_t c{};std::string value;if(proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_activity_v1",&c)){const char* v=calldata_string(&c,"state");if(v)value=v;}calldata_free(&c);return value;};
        auto* fields=obs_source_properties(source);auto* sample=obs_properties_get(fields,"audition");
        bool layout=sample&&obs_property_visible(sample)&&obs_properties_get(fields,"speech_status")&&obs_properties_get(fields,"refresh_status");
        obs_properties_destroy(fields);
        if(std::getenv("SOUND_TEST_PACKAGED_PIPER")){
            auto* blank=obs_source_create_private("lll.sound.tts_source","Unconfigured local speech",nullptr);
            bool setup=false;
            if(blank){
                auto* defaults=obs_source_get_settings(blank);
                auto* props=obs_source_properties(blank);
                auto* chooser=obs_properties_get(props,"backend");
                auto* status=obs_properties_get(props,"speech_status");
                setup=std::string(obs_data_get_string(defaults,"backend"))=="piper"&&
                    chooser&&obs_property_list_item_count(chooser)>1&&status&&
                    std::string(obs_property_description(status)).find("Local model directory")!=std::string::npos&&
                    !action(blank,"audition");
                obs_properties_destroy(props);obs_data_release(defaults);obs_source_release(blank);
            }
            printf("SOUND_LOCAL_SPEECH_FIRST_RUN=%d\n",setup);
            layout&=setup;
        }
        bool inactive=state()=="inactive"&&!action(source,"audition");
        Capture audio;obs_source_add_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,source);obs_source_set_audio_mixers(source,1);obs_source_set_audio_active(source,true);std::this_thread::sleep_for(350ms);
        bool idle=state()=="ready";
        auto* settings=obs_source_get_settings(source);const std::string original=obs_data_get_string(settings,"text");obs_data_release(settings);
        bool accepted=action(source,"audition"),busy=!action(source,"audition");bool playing=false;
        for(int i=0;accepted&&i<500;++i){playing|=state()=="speaking";if(count(source,"completed")==1)break;std::this_thread::sleep_for(20ms);}
        settings=obs_source_get_settings(source);bool preserved=original==obs_data_get_string(settings,"text");obs_data_release(settings);
        bool completed=count(source,"completed")==1&&state()=="ready"&&audio.nonzero>1000&&audio.bad==0;
        settings=obs_source_get_settings(source);obs_data_set_string(settings,"speech_input","plugin");obs_source_update(source,settings);obs_data_release(settings);
        bool relay=state()=="waiting"&&!action(source,"audition");
        settings=obs_source_get_settings(source);obs_data_set_string(settings,"speech_input","text");obs_data_set_string(settings,"backend","edge");obs_source_update(source,settings);obs_data_release(settings);
        bool cloud=!action(source,"audition");
        settings=obs_source_get_settings(source);obs_data_set_string(settings,"backend","piper");obs_data_set_string(settings,"voice_piper","invalid");obs_source_update(source,settings);obs_data_release(settings);button(source,"speak");
        for(int i=0;i<200&&count(source,"failed")!=1;++i)std::this_thread::sleep_for(20ms);
        bool failed=state()=="failed"&&count(source,"failed")==1;
        bool ok=layout&&inactive&&idle&&accepted&&busy&&playing&&preserved&&completed&&relay&&cloud&&failed;
        printf("SOUND_TTS_AUDITION layout=%d inactive=%d ready=%d accepted=%d busy=%d speaking=%d preserved=%d completed=%d relay=%d cloud=%d failed=%d pass=%d\n",layout,inactive,idle,accepted,busy,playing,preserved,completed,relay,cloud,failed,ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    if(action_test){
        Capture audio;
        bool ok=actions(source).find("speak")!=std::string::npos&&
            !action(source,"speak")&&!action(source,"unknown");
        obs_source_add_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,source);obs_source_set_audio_mixers(source,1);
        obs_source_set_audio_active(source,true);
        std::this_thread::sleep_for(350ms);
        ok=ok&&action(source,"speak")&&wait_count(source,1,25)&&audio.nonzero>1000&&audio.bad==0;
        auto* d=obs_source_get_settings(source);
        obs_data_set_string(d,"text","This is a longer local speech request to check cancellation while the source is actively playing speech. It must not finish after stop.");
        obs_source_update(source,d);obs_data_release(d);
        auto before=audio.frames.load();
        ok=ok&&action(source,"speak");
        bool started=false;
        for(int i=0;i<250&&!started&&ok;++i){started=audio.frames>before+1000;std::this_thread::sleep_for(20ms);}
        ok=ok&&started&&action(source,"stop");
        std::this_thread::sleep_for(200ms);
        before=audio.frames.load();
        std::this_thread::sleep_for(350ms);
        ok=ok&&audio.frames==before&&count(source,"completed")==1&&count(source,"failed")==0;
        d=obs_source_get_settings(source);obs_data_set_string(d,"text","Recovery works.");
        obs_source_update(source,d);obs_data_release(d);
        ok=ok&&action(source,"speak")&&wait_count(source,2,25);
        d=obs_source_get_settings(source);obs_data_set_string(d,"speech_input","plugin");
        obs_source_update(source,d);obs_data_release(d);
        ok=ok&&!action(source,"speak")&&action(source,"stop");
        d=obs_source_get_settings(source);obs_data_set_string(d,"speech_input","text");
        obs_data_set_string(d,"backend","edge");obs_source_update(source,d);obs_data_release(d);
        ok=ok&&!action(source,"speak");
        d=obs_source_get_settings(source);obs_data_set_string(d,"backend","piper");
        obs_data_set_string(d,"text","");obs_source_update(source,d);obs_data_release(d);
        ok=ok&&!action(source,"speak");
        obs_source_set_enabled(source,false);
        ok=ok&&!action(source,"speak");
        std::printf("SOUND_NATIVE_ACTIONS_PASS=%d completed=%lld frames=%llu\n",ok,(long long)count(source,"completed"),(unsigned long long)audio.frames.load());
        obs_source_remove_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    if(options_test){
        const char* engines[]={"kokoro","kokoro_native","piper","sanotts","chatterbox","chatterbox_native","codec_cpp","zonos3","edge","tiktok"};
        const char* representative[]={"kokoro_speed","kokoro_native_speed","piper_length_scale","sanotts_length_scale","chatterbox_temperature","chatterbox_native_temperature","codec_cpp_temperature","zonos3_temperature","edge_rate","tiktok_controls_note"};
        auto* settings=obs_source_get_settings(source);
        auto* props=obs_source_properties(source);
        bool picker=true;
        for(size_t i=0;i<sizeof(engines)/sizeof(engines[0]);++i){
            obs_data_set_string(settings,"backend",engines[i]);
            obs_property_modified(obs_properties_get(props,"backend"),settings);
            for(size_t j=0;j<sizeof(representative)/sizeof(representative[0]);++j){
                auto* field=obs_properties_get(props,representative[j]);
                picker=picker&&field&&obs_property_visible(field)==(i==j);
            }
        }
        auto* ignored=obs_properties_get(props,"chatterbox_exaggeration");
        picker=picker&&!ignored;
        picker=picker&&!obs_properties_get(props,"kokoro_continuous")&&!obs_properties_get(props,"piper_speaker_id");
        obs_data_set_string(settings,"backend","kokoro");
        obs_property_modified(obs_properties_get(props,"backend"),settings);
        auto* phonemes=obs_properties_get(props,"kokoro_is_phonemes");
        auto* language=obs_properties_get(props,"kokoro_language");
        picker=picker&&phonemes&&language;
        if(phonemes&&language){
            obs_data_set_bool(settings,"kokoro_is_phonemes",true);
            obs_property_modified(phonemes,settings);
            picker=picker&&!obs_property_visible(language);
            obs_data_set_bool(settings,"kokoro_is_phonemes",false);
            obs_property_modified(phonemes,settings);
            picker=picker&&obs_property_visible(language);
        }

        obs_properties_destroy(props);obs_data_release(settings);
        std::printf("SOUND_TTS_OPTIONS_PICKER=%d\n",picker);
        if(!picker){obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return 1;}
        Capture audio;
        obs_source_add_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,source);obs_source_set_audio_mixers(source,1);
        obs_source_set_audio_active(source,true);
        std::this_thread::sleep_for(350ms);
        bool ok=true;
        uint64_t lengths[6]={};
        const char* sequence[]={"kokoro","kokoro","piper","piper","edge","edge"};
        for(int i=0;i<6&&ok;++i){
            auto* d=obs_source_get_settings(source);
            obs_data_set_string(d,"backend",sequence[i]);
            obs_data_set_double(d,"kokoro_speed",1.);
            obs_data_set_double(d,"piper_length_scale",1.);
            obs_data_set_int(d,"edge_rate",0);
            if(i==1)obs_data_set_double(d,"kokoro_speed",1.6);
            if(i==3)obs_data_set_double(d,"piper_length_scale",1.8);
            if(i==5){obs_data_set_int(d,"edge_rate",60);obs_data_set_int(d,"edge_pitch",15);obs_data_set_int(d,"edge_volume",-20);}
            obs_source_update(source,d);obs_data_release(d);
            auto before=audio.frames.load();
            button(source,"speak");
            ok=wait_count(source,i+1,35);
            lengths[i]=audio.frames.load()-before;
            std::printf("SOUND_TTS_OPTIONS_PLAY engine=%s trial=%d frames=%llu pass=%d\n",sequence[i],i,(unsigned long long)lengths[i],ok);
        }
        ok=ok&&lengths[1]<lengths[0]*.85&&lengths[3]>lengths[2]*1.25&&lengths[5]<lengths[4]*.85;
        // Verify that switching back restores the independent settings,
        // with the exact same source identity and no re-creation.
        auto* d=obs_source_get_settings(source);
        obs_data_set_double(d,"kokoro_speed",1.35);
        obs_data_set_string(d,"backend","chatterbox");
        obs_data_set_double(d,"chatterbox_temperature",.65);
        obs_data_set_int(d,"chatterbox_top_k",80);
        obs_data_set_double(d,"chatterbox_top_p",.85);
        obs_data_set_double(d,"chatterbox_repetition_penalty",1.1);
        obs_source_update(source,d);obs_data_release(d);
        button(source,"speak");
        ok=ok&&wait_count(source,7,35);
        if(const auto* reference=std::getenv("SOUND_TTS_TEST_REFERENCE")){
            d=obs_source_get_settings(source);
            obs_data_set_string(d,"chatterbox_audio_prompt_path",reference);
            obs_data_set_bool(d,"chatterbox_norm_loudness",false);
            obs_source_update(source,d);obs_data_release(d);
            button(source,"speak");ok=ok&&wait_count(source,8,35);
            d=obs_source_get_settings(source);
            obs_data_set_string(d,"chatterbox_audio_prompt_path","");
            obs_source_update(source,d);obs_data_release(d);
            button(source,"speak");ok=ok&&wait_count(source,9,35);
            std::printf("SOUND_TTS_OPTIONS_REFERENCE_PASS=%d\n",ok);
        }else ok=false;

        d=obs_source_get_settings(source);
        obs_data_set_string(d,"backend","kokoro");obs_source_update(source,d);
        ok=ok&&obs_data_get_double(d,"kokoro_speed")==1.35&&obs_data_get_int(d,"edge_rate")==60;
        obs_data_release(d);
        std::printf("SOUND_TTS_OPTIONS_OBS_PASS=%d\n",ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();
        return ok?0:1;
    }
    if(long_text){
        // Reproduce the desktop scene path and the user's 673-byte input
        // using neutral synthetic text, not the user's actual content.
        auto* scene=obs_scene_create("Long speech scene");
        auto* item=obs_scene_add(scene,source);
        obs_set_output_source(0,obs_scene_get_source(scene));
        Capture audio;
        obs_source_add_audio_capture_callback(source,capture,&audio);
        obs_source_set_audio_mixers(source,1);
        std::string sample;
        const size_t length=prefetch?517:673;
        while(sample.size()<length)sample+="The quick brown fox jumps over the lazy dog. ";
        sample.resize(length);
        auto* settings=obs_source_get_settings(source);
        obs_data_set_string(settings,"text",sample.c_str());
        obs_source_update(source,settings);obs_data_release(settings);
        std::this_thread::sleep_for(500ms);
        button(source,"speak");
        bool started=false;
        for(int i=0;i<200;++i){
            if(audio.nonzero.load()>1000){started=true;break;}
            std::this_thread::sleep_for(50ms);
        }
        bool played=false,ok=false;
        if(backend=="prefetch_cancel"){
            // The next request is in flight during the first chunk. Stop it,
            // then start an independent single-chunk request on the same source.
            std::this_thread::sleep_for(150ms);
            bool stopped=started&&action(source,"stop");
            std::this_thread::sleep_for(200ms);
            const auto before=audio.frames.load();
            std::this_thread::sleep_for(400ms);
            bool quiet=audio.frames.load()==before&&count(source,"completed")==0&&count(source,"failed")==0;
            auto* short_text=obs_source_get_settings(source);
            obs_data_set_string(short_text,"text","Recovery test.");
            obs_source_update(source,short_text);obs_data_release(short_text);
            // Cloud speech intentionally requires the manual Speak button.
            if(stopped&&quiet)button(source,"speak");
            played=stopped&&quiet&&wait_count(source,1,15);
            const auto recovered=audio.frames.load()-before;
            ok=played&&recovered>140000&&recovered<146000&&audio.bad.load()==0;
            std::printf("SOUND_TTS_PREFETCH_CANCEL quiet=%d recovered_frames=%llu pass=%d\n",quiet,(unsigned long long)recovered,ok);
        }else{
            played=started&&wait_count(source,1,100);
            const auto gap=audio.max_gap.load();
            const bool gap_ok=backend=="prefetch_slow"?gap>600000000&&gap<1800000000:!prefetch||gap<100000000;
            ok=played&&audio.bad.load()==0&&audio.nonzero.load()>48000*5&&gap_ok;
            if(prefetch)std::printf("SOUND_TTS_PREFETCH_OBS gap_ns=%llu pass=%d\n",(unsigned long long)gap,ok);
        }
        std::printf("SOUND_TTS_LONG_OBS bytes=%zu started=%d completed=%d frames=%llu pass=%d\n",sample.size(),started,played,(unsigned long long)audio.frames.load(),ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(0,nullptr);obs_sceneitem_remove(item);obs_scene_release(scene);
        obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    if(unified){
        Capture audio;
        obs_source_add_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,source);obs_source_set_audio_mixers(source,1);
        obs_source_set_audio_active(source,true);
        std::this_thread::sleep_for(350ms);
        const char* engines[]={"piper","kokoro","chatterbox","tiktok","edge","kokoro","edge"};
        const char* expected[]={"en_US-amy-low","am_michael","default","en_us_stitch","en-US-AriaNeural","am_michael","en-US-AriaNeural"};
        bool ok=true;
        {auto* props=obs_source_properties(source);
         auto* edge=obs_properties_get(props,"voice_edge");
         ok=edge&&obs_property_list_item_count(edge)==318;
         obs_properties_destroy(props);}
        for(int i=0;i<7&&ok;++i){
            auto* settings=obs_source_get_settings(source);
            obs_data_set_string(settings,"backend",engines[i]);
            auto* props=obs_source_properties(source);
            auto* selector=obs_properties_get(props,"backend");
            if(!selector||!obs_property_modified(selector,settings)){ok=false;}
            for(int j=0;j<5&&ok;++j){
                auto key=std::string("voice_")+engines[j];
                auto* voice=obs_properties_get(props,key.c_str());
                bool current=std::string(engines[j])==engines[i];
                if(!voice||obs_property_visible(voice)!=current)ok=false;
                if(current&&std::string(obs_data_get_string(settings,key.c_str()))!=expected[i])ok=false;
            }
            if(std::string(engines[i])=="edge"){
                auto* v=obs_properties_get(props,"voice_edge");
                bool found=false;
                if(v)for(size_t k=0;k<obs_property_list_item_count(v);++k)
                    found|=std::string(obs_property_list_item_string(v,k))==expected[i];
                ok=ok&&found&&obs_property_list_item_count(v)==318;
            }
            auto* cloud=obs_properties_get(props,"cloud_note");
            ok=ok&&cloud&&obs_property_visible(cloud)==((std::string(engines[i])=="tiktok"||std::string(engines[i])=="edge"));
            obs_properties_destroy(props);
            obs_source_update(source,settings);obs_data_release(settings);
            if(!ok)break;
            auto before=audio.nonzero.load();
            button(source,"speak");
            bool played=wait_count(source,i+1,35)&&audio.nonzero.load()>before+1000;
            std::printf("SOUND_TTS_UNIFIED_SWITCH backend=%s index=%d voice=%s pass=%d\n",engines[i],i,expected[i],int(ok&&played));
            ok=ok&&played;
        }
        // An in-flight long utterance must not complete after switching backend.
        if(ok){
            auto* settings=obs_source_get_settings(source);
            obs_data_set_string(settings,"backend","piper");
            obs_data_set_string(settings,"text","A longer sentence intended to be interrupted by a backend change, with enough words to keep the playout active for several seconds.");
            obs_source_update(source,settings);obs_data_release(settings);
            auto before=audio.frames.load();button(source,"speak");
            for(int i=0;i<200&&audio.frames.load()==before;++i)std::this_thread::sleep_for(50ms);
            const bool started=audio.frames.load()>before;
            settings=obs_source_get_settings(source);
            obs_data_set_string(settings,"backend","kokoro");
            obs_data_set_string(settings,"text","Backend switched.");
            obs_source_update(source,settings);obs_data_release(settings);
            std::this_thread::sleep_for(250ms);
            before=audio.frames.load();std::this_thread::sleep_for(400ms);
            bool canceled=started&&audio.frames.load()==before&&count(source,"completed")==7;
            button(source,"speak");
            bool recovered=wait_count(source,8,35);
            ok=canceled&&recovered&&audio.bad.load()==0;
            std::printf("SOUND_TTS_UNIFIED_CANCEL canceled=%d recovered=%d\n",canceled,recovered);
        }
        std::printf("SOUND_TTS_UNIFIED_PASS=%d\n",ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);
        obs_set_output_source(1,nullptr);obs_source_release(source);obs_shutdown();
        return ok?0:1;
    }
    auto* props=obs_source_properties(source);
    auto* voices=obs_properties_get(props,("voice_"+backend).c_str());
    auto* texts=obs_properties_get(props,"text_source");
    bool picker=false;
    for(size_t i=0;voices&&i<obs_property_list_item_count(voices);++i)
        picker|=std::string(obs_property_list_item_string(voices,i))==argv[4];
    if(backend=="kitten2"||backend=="moss"){
        auto visible=[&](const char* key){auto* f=obs_properties_get(props,key);return f&&obs_property_visible(f);};
        auto* settings=obs_source_get_settings(source);
        auto* selector=obs_properties_get(props,"backend");
        const bool kitten=backend=="kitten2";
        const size_t want=kitten?8:4;
        picker=picker&&obs_property_list_item_count(voices)==want&&visible("reader_assets")&&
            visible(kitten?"kitten2_seed":"moss_seed")&&visible("kitten2_preset")==kitten&&!visible("cloud_note");
        obs_data_set_string(settings,"backend",kitten?"moss":"kitten2");
        obs_property_modified(selector,settings);
        picker=picker&&visible(kitten?"moss_seed":"kitten2_seed")&&!visible(kitten?"kitten2_seed":"moss_seed");
        obs_data_set_string(settings,"backend",backend.c_str());
        obs_property_modified(selector,settings);obs_data_release(settings);
        printf("SOUND_EXTRA_TTS_PICKER backend=%s pass=%d\n",backend.c_str(),picker);
    }
    if(backend=="sanotts"){
        auto visible=[&](const char* key){auto* f=obs_properties_get(props,key);return f&&obs_property_visible(f);};
        picker=picker&&obs_property_list_item_count(voices)==4&&visible("sanotts_length_scale")&&
            visible("reader_assets")&&!visible("piper_length_scale")&&!visible("cloud_note");
    }
    if(backend=="scylla"){
        auto visible=[&](const char* key){auto* f=obs_properties_get(props,key);return f&&obs_property_visible(f);};
        // Exercise V2 property visibility even when the configured fixture
        // starts in V4. Keep libobs defaults and defer source_update until
        // the intended generation has been restored below.
        auto* d=obs_source_get_settings(source);
        obs_data_set_string(d,"scylla_generation","v2");
        if(auto* generation=obs_properties_get(props,"scylla_generation"))obs_property_modified(generation,d);
        picker=picker&&obs_property_list_item_count(voices)==14&&visible("scylla_mode")&&visible("scylla_style")&&!visible("scylla_blend")&&!visible("retention_mode")&&!visible("cloud_note");
        obs_data_set_string(d,"scylla_mode","blend");
        obs_property_modified(obs_properties_get(props,"scylla_mode"),d);
        picker=picker&&visible("scylla_blend")&&visible("scylla_parent_b")&&!visible("scylla_identity");
        obs_data_set_bool(d,"scylla_independent",true);
        obs_property_modified(obs_properties_get(props,"scylla_independent"),d);
        picker=picker&&!visible("scylla_blend")&&visible("scylla_identity")&&visible("scylla_prosody")&&visible("scylla_vocoder")&&!visible("scylla_parent_c");
        obs_data_set_string(d,"scylla_mode","trio");
        obs_property_modified(obs_properties_get(props,"scylla_mode"),d);
        picker=picker&&visible("scylla_parent_c")&&!visible("scylla_parent_d")&&visible("scylla_identity_c")&&!visible("scylla_identity_d")&&!visible("scylla_blend_c");
        obs_data_set_string(d,"scylla_mode","quartet");
        obs_property_modified(obs_properties_get(props,"scylla_mode"),d);
        picker=picker&&visible("scylla_parent_d")&&visible("scylla_vocoder_d");
        obs_data_set_bool(d,"scylla_independent",false);
        obs_property_modified(obs_properties_get(props,"scylla_independent"),d);
        picker=picker&&visible("scylla_blend_c")&&visible("scylla_blend_d")&&!visible("scylla_vocoder_d");
        obs_data_set_string(d,"scylla_mode","recipe");
        obs_property_modified(obs_properties_get(props,"scylla_mode"),d);
        picker=picker&&visible("scylla_recipe")&&visible("scylla_design")&&!visible("voice_scylla");
        const std::string recipe_path=std::string(std::getenv("XDG_RUNTIME_DIR"))+"/designs/voices.json";
        obs_data_set_string(d,"scylla_recipe",recipe_path.c_str());
        obs_data_set_string(d,"scylla_design","trio");
        obs_property_modified(obs_properties_get(props,"scylla_recipe"),d);
        auto* designs=obs_properties_get(props,"scylla_design");
        const bool catalog=obs_property_get_type(designs)==OBS_PROPERTY_LIST&&obs_property_list_item_count(designs)==1&&
            std::string(obs_property_list_item_string(designs,0))=="trio";
        picker=picker&&catalog;
        obs_data_set_string(d,"scylla_recipe","/nonexistent.json");
        obs_property_modified(obs_properties_get(props,"scylla_recipe"),d);
        picker=picker&&obs_property_get_type(designs)==OBS_PROPERTY_LIST&&obs_property_list_item_count(designs)==0&&
            std::string(obs_data_get_string(d,"scylla_design"))=="trio";
        bool bounded=true;
        for(auto name:{"duplicate.json","invalid.json","oversized.json","symlink.json","style.json"}){
            const std::string path=std::string(std::getenv("XDG_RUNTIME_DIR"))+"/designs/"+name;
            obs_data_set_string(d,"scylla_recipe",path.c_str());
            obs_property_modified(obs_properties_get(props,"scylla_recipe"),d);
            bounded=bounded&&obs_property_list_item_count(designs)==0&&std::string(obs_data_get_string(d,"scylla_design"))=="trio";
        }
        picker=picker&&bounded;
        printf("SOUND_SCYLLA_CATALOG=%d bounded=%d\n",catalog,bounded);
        obs_data_set_string(d,"scylla_recipe","");
        obs_data_set_string(d,"scylla_design","");
        obs_data_set_string(d,"scylla_style","Custom");
        obs_property_modified(obs_properties_get(props,"scylla_style"),d);
        picker=picker&&visible("scylla_pitch")&&visible("scylla_energy")&&!visible("scylla_style_file");
        auto* generation=obs_properties_get(props,"scylla_generation");
        picker=picker&&generation&&obs_property_list_item_count(generation)==2&&!visible("scylla_intensity");
        if(generation){
            obs_data_set_string(d,"scylla_generation","v4");
            obs_property_modified(generation,d);
            picker=picker&&visible("scylla_auto_intensity")&&!visible("scylla_intensity")&&!visible("scylla_energy")&&visible("scylla_punctuation_pause_ms");
            obs_data_set_bool(d,"scylla_auto_intensity",false);
            obs_property_modified(obs_properties_get(props,"scylla_auto_intensity"),d);
            picker=picker&&visible("scylla_intensity");
            obs_data_set_string(d,"scylla_generation","v2");
            obs_property_modified(generation,d);
            picker=picker&&visible("scylla_energy")&&!visible("scylla_intensity")&&!visible("scylla_punctuation_pause_ms");
        }

        obs_data_set_string(d,"scylla_style","File");
        obs_property_modified(obs_properties_get(props,"scylla_style"),d);
        picker=picker&&visible("scylla_style_file")&&!visible("scylla_pitch");
        obs_data_set_string(d,"scylla_mode","trained");
        obs_data_set_bool(d,"scylla_independent",false);
        obs_data_set_string(d,"scylla_style","Neutral");
        if(std::getenv("SOUND_SCYLLA_TEST_V4")){
            obs_data_set_string(d,"scylla_generation","v4");
            obs_data_set_double(d,"scylla_punctuation_pause_ms",260);
        }
        obs_source_update(source,d);
        obs_data_release(d);
    }
    if(backend=="spectral"){
        auto* selector=obs_properties_get(props,"backend");
        bool selected=false;
        for(size_t i=0;selector&&i<obs_property_list_item_count(selector);++i)
            selected|=std::string(obs_property_list_item_string(selector,i))=="spectral";
        auto visible=[&](const char* key){auto* f=obs_properties_get(props,key);return f&&obs_property_visible(f);};
        picker=picker&&selected&&visible("spectral_pitch_ratio")&&visible("spectral_speed")&&
            visible("spectral_approximate_schwa")&&!visible("retention_mode")&&!visible("cloud_note");
    }
    if(backend=="zonos3"){
        auto visible=[&](const char* key){auto* f=obs_properties_get(props,key);return f&&obs_property_visible(f);};
        picker=picker&&voices&&obs_property_list_item_count(voices)==27&&visible("zonos3_speed")&&visible("zonos3_temperature")&&visible("zonos3_reference_path")&&visible("zonos3_language")&&visible("retention_mode")&&!visible("cloud_note");
        auto* settings=obs_source_get_settings(source);
        obs_data_set_string(settings,"zonos3_reference_path","/reference.wav");
        auto* ref=obs_properties_get(props,"zonos3_reference_path");
        if(ref)obs_property_modified(ref,settings);
        picker=picker&&!visible("voice_zonos3");
        obs_data_set_string(settings,"zonos3_reference_path","");
        if(ref)obs_property_modified(ref,settings);
        picker=picker&&visible("voice_zonos3");obs_data_release(settings);
    }
    if(backend=="codec_cpp"){
        auto* selector=obs_properties_get(props,"backend");
        bool selected=false;
        for(size_t i=0;selector&&i<obs_property_list_item_count(selector);++i)
            selected|=std::string(obs_property_list_item_string(selector,i))=="codec_cpp";
        auto* seed=obs_properties_get(props,"codec_cpp_seed");
        picker &= selected&&seed&&obs_property_visible(seed);
    }
    if(backend=="chatterbox"&&managed_assets){
        auto visible=[&](const char* key){auto* f=obs_properties_get(props,key);return f&&obs_property_visible(f);};
        picker=picker&&visible("reader_assets")&&visible("chatterbox_temperature")&&
            visible("chatterbox_top_k")&&visible("chatterbox_top_p")&&
            visible("chatterbox_repetition_penalty")&&visible("chatterbox_audio_prompt_path");
    }
    if(backend=="chatterbox_native"){
        auto* settings=obs_source_get_settings(source);
        auto* selector=obs_properties_get(props,"backend");
        auto visible=[&](const char* key){auto* f=obs_properties_get(props,key);return f&&obs_property_visible(f);};
        bool controls=selector&&visible("chatterbox_native_temperature")&&visible("chatterbox_native_top_k")&&
            visible("chatterbox_native_top_p")&&visible("chatterbox_native_repetition_penalty")&&visible("chatterbox_native_seed")&&visible("chatterbox_native_max_tokens")&&visible("chatterbox_native_chunk")&&!visible("chatterbox_audio_prompt_path");
        if(selector){
            obs_data_set_string(settings,"backend","chatterbox");
            obs_property_modified(selector,settings);
            controls=controls&&visible("chatterbox_audio_prompt_path")&&!visible("chatterbox_native_temperature");
            obs_data_set_string(settings,"backend","chatterbox_native");
            obs_property_modified(selector,settings);
        }
        obs_data_release(settings);
        printf("SOUND_NATIVE_TURBO_PICKER=%d\n",controls);
        picker=picker&&controls;
    }
    bool text_picker=!text;
    for(size_t i=0;texts&&text&&i<obs_property_list_item_count(texts);++i)
        text_picker|=std::string(obs_property_list_item_string(texts,i))==obs_source_get_uuid(text);
    obs_properties_destroy(props);
    Capture audio;
    obs_source_add_audio_capture_callback(source,capture,&audio);
    obs_set_output_source(1,source);obs_source_set_audio_mixers(source,1);
    obs_source_set_audio_active(source,true);
    std::this_thread::sleep_for(350ms);
    int64_t managed_pid=0;
    bool managed_shared=true;
    auto reader_pid=[](obs_source_t* src){
        calldata_t c{};bool ok=proc_handler_call(obs_source_get_proc_handler(src),"sound_tts_reader_status_v1",&c);
        auto pid=ok?calldata_int(&c,"pid"):0;calldata_free(&c);return pid;
    };
    if(managed_assets){
        auto* other_cfg=obs_data_create();
        obs_data_set_string(other_cfg,"reader_assets",managed_assets);
        obs_data_set_string(other_cfg,"backend",std::getenv("SOUND_TEST_PACKAGED_PIPER")?"piper":backend=="sanotts"?"sanotts":backend=="moshi_native"?"moshi_native":backend=="scylla"?"scylla":backend=="spectral"?"spectral":backend=="chatterbox"?"chatterbox":backend=="bark"?"bark":backend=="kokoro"?"piper":"kokoro");
        if(backend=="scylla"){
            obs_data_set_string(other_cfg,"scylla_design_directory",std::getenv("SOUND_TEST_SCYLLA_DESIGNS"));
            obs_data_set_string(other_cfg,"scylla_preview_directory",std::getenv("SOUND_TEST_SCYLLA_SCRATCH"));
            if(std::getenv("SOUND_SCYLLA_TEST_V4"))obs_data_set_string(other_cfg,"scylla_generation","v4");
        }
        if(backend=="sanotts")obs_data_set_string(other_cfg,"voice_sanotts",std::string(argv[4])=="heart-nano"?"en-hfc-26k":"heart-nano");
        obs_data_set_string(other_cfg,"voice_moshi_native","default");
        obs_data_set_string(other_cfg,"voice_piper","en_US-amy-low");
        obs_data_set_string(other_cfg,"voice_kokoro","af_heart");
        obs_data_set_string(other_cfg,"text",backend=="spectral"?"Hello, Daisy!":"Shared local reader test.");
        auto* other=obs_source_create("lll.sound.tts_source","Shared reader fixture",other_cfg,nullptr);
        obs_data_release(other_cfg);
        if(other){
            obs_set_output_source(2,other);
            obs_source_set_audio_mixers(other,1);
            obs_source_set_audio_active(other,true);
            // Wait for the plugin's activation callback, not merely the
            // libobs active flag: a prewarmed service may already be ready.
            auto active=[&](){
                calldata_t c{};proc_handler_call(obs_source_get_proc_handler(other),"sound_tts_activity_v1",&c);
                const char* state=calldata_string(&c,"state");
                bool ready=state&&std::string(state)=="ready";calldata_free(&c);return ready;
            };
            for(int i=0;i<200&&(!reader_pid(source)||!reader_pid(other)||!active());++i)
                std::this_thread::sleep_for(50ms);
            managed_pid=reader_pid(source);
            managed_shared=active()&&managed_pid>0&&reader_pid(other)==managed_pid;
            if(managed_shared)button(other,"speak");
            managed_shared=managed_shared&&wait_count(other,1,backend=="chatterbox"?125:35);
            obs_set_output_source(2,nullptr);obs_source_release(other);obs_wait_for_destroy_queue();
            managed_shared=managed_shared&&reader_pid(source)==managed_pid&&kill(pid_t(managed_pid),0)==0;
        }else managed_shared=false;
        printf("SOUND_MANAGED_READER_SHARED pid=%lld pass=%d\n",(long long)managed_pid,managed_shared);
    }
    if(backend=="zonos3"&&std::getenv("SOUND_ZONOS3_TEST_PHRASE")){
        auto* fields=obs_source_properties(source);auto* d=obs_source_get_settings(source);
        auto visible=[&](const char* key){auto* f=obs_properties_get(fields,key);return f&&obs_property_visible(f);};
        auto* style=obs_properties_get(fields,"zonos3_phrase_style");auto* details=obs_properties_get(fields,"zonos3_details");
        bool layout=picker&&style&&details&&visible("zonos3_speed")&&visible("zonos3_valence")&&visible("zonos3_arousal")&&!visible("zonos3_advanced")&&!visible("zonos3_phrase");
        auto* langs=obs_properties_get(fields,"zonos3_language");bool english=false,french=false;
        for(size_t i=0;langs&&i<obs_property_list_item_count(langs);++i){const std::string label=obs_property_list_item_name(langs,i),code=obs_property_list_item_string(langs,i);english|=label=="English (US)"&&code=="en";french|=label=="French"&&code=="fr";}
        layout=layout&&english&&french&&obs_property_list_item_count(langs)==45;
        if(layout){
            obs_data_set_bool(d,"zonos3_details",true);obs_property_modified(details,d);layout=visible("zonos3_advanced");
            obs_data_set_double(d,"zonos3_softness",1);obs_data_set_bool(d,"zonos3_details",false);obs_property_modified(details,d);layout=layout&&!visible("zonos3_advanced")&&obs_data_get_double(d,"zonos3_softness")==1;
            obs_data_set_double(d,"zonos3_softness",0);
            obs_data_set_string(d,"zonos3_phrase_style","whisper");obs_property_modified(style,d);layout=layout&&visible("zonos3_phrase");
        }
        obs_properties_destroy(fields);
        if(!layout){obs_data_release(d);printf("SOUND_ZONOS3_PHRASE layout=0 pass=0\n");obs_source_remove_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return 1;}
        obs_data_set_string(d,"text","The quiet harbor was lit by a little lantern. The boats were coming home. In the evening, the wind blew across the sea. The little boats approached the quiet harbor and the lighthouse keeper smiled.");
        obs_data_set_string(d,"zonos3_phrase","quiet harbor");obs_source_update(source,d);obs_data_release(d);button(source,"speak");
        bool completed=wait_count(source,1,50);calldata_t c{};bool stats=proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_stream_stats",&c);auto spans=calldata_int(&c,"steered_spans"),chunks=calldata_int(&c,"completed"),underruns=calldata_int(&c,"underruns");calldata_free(&c);
        bool ok=layout&&completed&&stats&&spans==2&&chunks>=2&&underruns==0&&audio.bad==0&&audio.nonzero>1000;
        printf("SOUND_ZONOS3_PHRASE layout=%d completed=%d spans=%lld chunks=%lld underruns=%lld pass=%d\n",layout,completed,(long long)spans,(long long)chunks,(long long)underruns,ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    if(backend=="zonos3"&&std::getenv("SOUND_ZONOS3_TEST_STEERING")){
        auto* properties=obs_source_properties(source);
        auto* settings=obs_source_get_settings(source);obs_data_set_bool(settings,"zonos3_details",true);
        if(auto* details=obs_properties_get(properties,"zonos3_details"))obs_property_modified(details,settings);
        obs_data_release(settings);
        for(auto key:{"zonos3_valence","zonos3_arousal","zonos3_projection","zonos3_pitch","zonos3_intonation","zonos3_softness","zonos3_liveliness"}){
            auto* p=obs_properties_get(properties,key);picker=picker&&p&&obs_property_visible(p)&&obs_property_get_type(p)==OBS_PROPERTY_FLOAT;
        }
        auto* langs=obs_properties_get(properties,"zonos3_language");picker=picker&&langs&&obs_property_list_item_count(langs)==45;
        obs_properties_destroy(properties);
        if(!picker){printf("SOUND_ZONOS3_STEERING picker=0 pass=0\n");obs_source_remove_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return 1;}
        const char* text="This is a local speech synthesis test.";
        auto render=[&](double valence,double arousal,int completed){
            auto* settings=obs_source_get_settings(source);obs_data_set_string(settings,"text",text);
            obs_data_set_int(settings,"zonos3_seed",42);obs_data_set_double(settings,"zonos3_valence",valence);obs_data_set_double(settings,"zonos3_arousal",arousal);
            obs_source_update(source,settings);obs_data_release(settings);button(source,"speak");return wait_count(source,completed,25);
        };
        bool neutral=render(0,0,1);calldata_t c{};proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_stream_stats",&c);auto n=calldata_int(&c,"frames");calldata_free(&c);
        bool steered=render(3.2,3.2,2);calldata_t s{};proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_stream_stats",&s);auto m=calldata_int(&s,"frames")-n;auto underruns=calldata_int(&s,"underruns");calldata_free(&s);
        bool ok=picker&&neutral&&steered&&n>44100&&m>44100&&n!=m&&audio.bad==0&&underruns==0&&count(source,"failed")==0;
        printf("SOUND_ZONOS3_STEERING picker=%d neutral=%d steered=%d neutral_frames=%lld steered_frames=%lld underruns=%lld pass=%d\n",picker,neutral,steered,(long long)n,(long long)m,(long long)underruns,ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    if(backend=="zonos3"&&std::getenv("SOUND_ZONOS3_TEST_BOUNDARY_DELAY")){
        auto* d=obs_source_get_settings(source);
        obs_data_set_string(d,"text","First sentence describes a quiet harbor and the little boats sailing toward the shore, where a lantern is glowing. Second sentence describes another little boat coming home across the dark water in the evening.");
        obs_source_update(source,d);obs_data_release(d);button(source,"speak");
        const bool timeout=std::getenv("SOUND_ZONOS3_TEST_BOUNDARY_TIMEOUT")!=nullptr;
        bool completed=wait_count(source,1,15);calldata_t cd{};
        bool stats=proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_stream_stats",&cd);
        auto chunks=calldata_int(&cd,"completed"),frames=calldata_int(&cd,"frames"),recovered=calldata_int(&cd,"rebuffered_boundaries"),underruns=calldata_int(&cd,"underruns");calldata_free(&cd);
        bool ok=stats&&audio.bad==0&&(timeout?(!completed&&count(source,"failed")==1&&chunks==1&&frames==44100&&recovered==0&&underruns==1):(completed&&count(source,"failed")==0&&chunks==2&&frames==88200&&recovered==1&&underruns==0&&audio.max_gap>200000000ULL&&audio.max_gap<1500000000ULL));
        printf("SOUND_ZONOS3_BOUNDARY_DELAY timeout=%d completed=%d chunks=%lld frames=%lld recovered=%lld underruns=%lld gap_ns=%llu pass=%d\n",timeout,completed,(long long)chunks,(long long)frames,(long long)recovered,(long long)underruns,(unsigned long long)audio.max_gap.load(),ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    if(backend=="zonos3"&&std::getenv("SOUND_ZONOS3_TEST_PREFETCH")){
        auto* d=obs_source_get_settings(source);
        obs_data_set_string(d,"text","The lighthouse keeper climbed the spiral stairs every evening. He could hear the sea from the top of the tower. The lantern was glowing in the evening light. A quiet wind carried the sound across the water. The waves rolled gently against the shore. He watched the little boats sailing home.");
        const bool reuse=std::getenv("SOUND_ZONOS3_TEST_PREFETCH_REUSE")!=nullptr;
        if(reuse){std::string text=obs_data_get_string(d,"text");text+=" The harbor was quiet. The moon rose above the hills. In the distance, a small fishing boat returned with its lamps shining brightly.";obs_data_set_string(d,"text",text.c_str());}
        obs_source_update(source,d);obs_data_release(d);button(source,"speak");
        bool completed=wait_count(source,1,55);calldata_t cd{};
        bool stats=proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_stream_stats",&cd);
        auto chunks=calldata_int(&cd,"completed"),frames=calldata_int(&cd,"frames"),boundaries=calldata_int(&cd,"prefetched_boundaries"),underruns=calldata_int(&cd,"underruns");calldata_free(&cd);
        bool ok=completed&&stats&&chunks>=(reuse?3:2)&&boundaries==chunks-1&&underruns==0&&audio.bad==0&&audio.max_gap<30000000ULL&&frames>44100*5;
        printf("SOUND_ZONOS3_PREFETCH completed=%d chunks=%lld boundaries=%lld frames=%lld max_capture_gap_ns=%llu underruns=%lld pass=%d\n",completed,(long long)chunks,(long long)boundaries,(long long)frames,(unsigned long long)audio.max_gap.load(),(long long)underruns,ok);
        if(reuse&&ok){
            // Cancel while the next request may be generating or queued. No
            // prefetch buffer may be submitted under the retired generation.
            auto* repeat=obs_source_get_settings(source);std::string repeat_text=obs_data_get_string(repeat,"text");repeat_text+=" The morning arrived.";obs_data_set_string(repeat,"text",repeat_text.c_str());obs_source_update(source,repeat);obs_data_release(repeat);
            auto before=audio.frames.load();button(source,"speak");
            for(int i=0;i<200&&audio.frames<before+48000;++i)std::this_thread::sleep_for(50ms);
            bool started=audio.frames>=before+48000;bool stopped=action(source,"stop");
            std::this_thread::sleep_for(350ms);before=audio.frames.load();std::this_thread::sleep_for(700ms);
            bool quiet=audio.frames==before&&count(source,"completed")==1&&count(source,"failed")==0;
            auto* next=obs_source_get_settings(source);obs_data_set_string(next,"text","Recovery works.");obs_source_update(source,next);obs_data_release(next);button(source,"speak");
            bool recovered=wait_count(source,2,35)&&audio.frames>before+1000;
            ok=ok&&started&&stopped&&quiet&&recovered;
            printf("SOUND_ZONOS3_PREFETCH_CANCEL started=%d stopped=%d quiet=%d recovered=%d pass=%d\n",started,stopped,quiet,recovered,ok);
        }
        obs_source_remove_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,nullptr);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    if(!monitoring)button(source,"speak");
    if(backend=="zonos3"&&std::getenv("SOUND_ZONOS3_TEST_STREAM_FAULT")){
        auto wait_failed=[&](int expected){for(int i=0;i<200;++i){if(count(source,"failed")==expected)return true;std::this_thread::sleep_for(50ms);}return false;};
        auto speak_case=[&](const char* name){auto* d=obs_source_get_settings(source);obs_data_set_string(d,"text",name);obs_source_update(source,d);obs_data_release(d);button(source,"speak");};
        bool wrong_header=wait_failed(1)&&count(source,"completed")==0&&audio.frames==0;
        speak_case("Truncated response.");bool truncated=wait_failed(2)&&count(source,"completed")==0;
        speak_case("Starved response.");bool starved=wait_failed(3)&&count(source,"completed")==0;
        calldata_t cd{};bool receipt=proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_stream_stats",&cd)&&calldata_int(&cd,"underruns")==1;calldata_free(&cd);
        auto before=audio.nonzero.load();speak_case("Recovery response.");
        for(int i=0;i<200&&count(source,"completed")!=1;++i)std::this_thread::sleep_for(50ms);
        bool recovered=count(source,"completed")==1&&count(source,"failed")==3&&audio.nonzero>before&&audio.bad==0;
        bool ok=wrong_header&&truncated&&starved&&receipt&&recovered;
        printf("SOUND_ZONOS3_FAULTS header=%d truncated=%d underrun=%d receipt=%d recovery=%d pass=%d\n",wrong_header,truncated,starved,receipt,recovered,ok);
        obs_source_remove_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,nullptr);obs_source_release(source);obs_shutdown();return ok?0:1;
    }
    const bool first=wait_count(source,1,backend=="chatterbox"&&managed_assets?125:35);
    if(backend=="zonos3"&&std::getenv("SOUND_ZONOS3_TEST_STREAM")){
        // The stream receipt is emitted by the actual source after successful
        // HTTP termination and sample-clocked playback, not by a mock worker.
        auto* proc=obs_source_get_proc_handler(source);calldata_t cd{};calldata_init(&cd);
        const bool available=proc_handler_call(proc,"sound_tts_stream_stats",&cd);
        const bool streamed=available&&calldata_int(&cd,"completed")>=1&&calldata_int(&cd,"frames")>20000&&calldata_int(&cd,"underruns")==0;
        calldata_free(&cd);std::printf("SOUND_ZONOS3_STREAM_RECEIPT=%d\n",streamed);
        if(!streamed){obs_source_remove_audio_capture_callback(source,capture,&audio);obs_set_output_source(1,nullptr);obs_source_release(source);obs_shutdown();return 1;}
    }
    const uint64_t frames=audio.frames.load(),nz=audio.nonzero.load();
    const double clock_sec=(audio.last.load()-audio.first.load())/1e9;
    bool dedup=first,second=first,cancel=true;
    if(monitoring&&first){
        // unchanged producer text must not trigger another utterance
        std::this_thread::sleep_for(1200ms);
        dedup=count(source,"completed")==1;
        auto* change=obs_data_create();obs_data_set_string(change,"text","A second message.");obs_source_update(text,change);obs_data_release(change);
        second=wait_count(source,2,15);
        // Disabling the source cancels in-flight/queued speech.
        change=obs_data_create();obs_data_set_string(change,"text","This is a much longer sentence, intended to test cancellation while speech is running.");obs_source_update(text,change);obs_data_release(change);
        std::this_thread::sleep_for(1000ms);
        obs_source_set_enabled(source,false);
        std::this_thread::sleep_for(350ms);
        auto before=audio.frames.load();
        std::this_thread::sleep_for(600ms);
        cancel=count(source,"completed")==2&&audio.frames.load()==before;
    }
    if((backend=="kitten2"||backend=="moss")&&first&&managed_assets){
        const bool kitten=backend=="kitten2";
        auto speak=[&](const char* phrase,const char* voice){
            auto* d=obs_source_get_settings(source);
            obs_data_set_string(d,"text",phrase);
            obs_data_set_string(d,kitten?"voice_kitten2":"voice_moss",voice);
            if(kitten)obs_data_set_string(d,"kitten2_preset","expressive");
            obs_data_set_int(d,kitten?"kitten2_seed":"moss_seed",43);
            obs_source_update(source,d);obs_data_release(d);button(source,"speak");
        };
        const auto before=audio.frames.load();
        speak("This is a different local voice.",kitten?"Kiki":"Adam");
        second=wait_count(source,2,40)&&audio.frames>before+10000;
        speak("Cancel this longer local speech request before any audio can enter the mix.",kitten?"Luna":"Ava");
        bool generating=false;
        for(int i=0;i<100&&!generating;++i){
            calldata_t c{};proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_activity_v1",&c);
            const char* state=calldata_string(&c,"state");generating=state&&std::string(state)=="generating";
            calldata_free(&c);std::this_thread::sleep_for(20ms);
        }
        bool stopped=action(source,"stop");
        std::this_thread::sleep_for(700ms);auto after=audio.frames.load();
        std::this_thread::sleep_for(500ms);
        cancel=generating&&stopped&&audio.frames==after&&count(source,"completed")==2&&count(source,"failed")==0;
        speak("Recovery works.",kitten?"Luna":"Ava");
        bool recovered=wait_count(source,3,40)&&audio.frames>after+10000;
        cancel=cancel&&recovered;
        printf("SOUND_EXTRA_TTS_RECOVERY backend=%s changed=%d stopped=%d recovered=%d pass=%d\n",backend.c_str(),second,stopped,recovered,cancel);
        if(std::getenv("SOUND_EXTRA_TEST_WORKER_RECOVERY")){
            // Only the reader that this isolated source created, after
            // successful playback. Never kill a systemd or user's reader.
            const auto old=reader_pid(source);
            bool restart=old>0&&old==managed_pid&&kill(pid_t(old),SIGKILL)==0;
            int64_t next=0;
            for(int i=0;i<200&&restart;++i){
                next=reader_pid(source);
                if(next>0&&next!=old&&kill(pid_t(old),0)==-1&&errno==ESRCH)break;
                std::this_thread::sleep_for(50ms);
            }
            restart=restart&&next>0&&next!=old&&kill(pid_t(old),0)==-1&&errno==ESRCH;
            if(restart){managed_pid=next;speak("The reader recovered.",kitten?"Luna":"Ava");restart=wait_count(source,4,40);}
            cancel=cancel&&restart;
            printf("SOUND_EXTRA_TTS_RESTART backend=%s pass=%d\n",backend.c_str(),restart);
        }

    }
    if(backend=="chatterbox"&&first&&managed_assets){
        auto* d=obs_source_get_settings(source);
        obs_data_set_string(d,"text","Local speech generation works. [chuckle]");
        obs_data_set_double(d,"chatterbox_temperature",.65);
        obs_data_set_int(d,"chatterbox_top_k",80);
        obs_data_set_double(d,"chatterbox_top_p",.85);
        obs_data_set_double(d,"chatterbox_repetition_penalty",1.1);
        if(const char* ref=std::getenv("SOUND_TTS_TEST_REFERENCE"))
            obs_data_set_string(d,"chatterbox_audio_prompt_path",ref);
        obs_source_update(source,d);obs_data_release(d);
        auto before=audio.frames.load();button(source,"speak");
        second=wait_count(source,2,35)&&audio.frames-before>10000;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"chatterbox_audio_prompt_path","");
        obs_data_set_string(d,"text","This is a longer sentence to verify that stopping speech does not leave the audio source playing after cancellation.");
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();button(source,"speak");
        bool started=false;
        for(int i=0;i<1500&&!started;++i){started=audio.frames>before+1000;std::this_thread::sleep_for(20ms);}
        bool stopped=action(source,"stop");
        std::this_thread::sleep_for(350ms);before=audio.frames.load();
        std::this_thread::sleep_for(350ms);
        cancel=started&&stopped&&audio.frames==before&&count(source,"completed")==2&&count(source,"failed")==0;
        d=obs_source_get_settings(source);obs_data_set_string(d,"text","Recovery works.");obs_source_update(source,d);obs_data_release(d);
        button(source,"speak");cancel=cancel&&wait_count(source,3,35);
        printf("SOUND_NANO_OBS controls=%d cancel_recovery=%d\n",second,cancel);
    }
    if(backend=="scylla"&&first){
        auto* d=obs_source_get_settings(source);
        obs_data_set_string(d,"scylla_mode","blend");
        obs_data_set_string(d,"scylla_parent_b","gwen");
        obs_data_set_bool(d,"scylla_independent",true);
        obs_data_set_double(d,"scylla_identity",.2);
        obs_data_set_double(d,"scylla_prosody",.8);
        obs_data_set_double(d,"scylla_vocoder",.5);
        obs_data_set_string(d,"scylla_style","Custom");
        obs_data_set_double(d,"scylla_pitch",2.);
        obs_data_set_double(d,"scylla_energy",1.8);
        if(std::getenv("SOUND_SCYLLA_TEST_V4")){
            obs_data_set_bool(d,"scylla_auto_intensity",false);
            obs_data_set_double(d,"scylla_intensity",1);
            obs_data_set_bool(d,"scylla_auto_pitch",false);
            obs_data_set_double(d,"scylla_model_pitch",1);
        }
        obs_source_update(source,d);obs_data_release(d);
        auto before=audio.frames.load();button(source,"speak");
        second=wait_count(source,2,25)&&audio.frames-before>10000;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"scylla_mode","trio");
        obs_data_set_string(d,"scylla_parent_c","poppy");
        obs_data_set_double(d,"scylla_identity_c",.3);
        obs_data_set_double(d,"scylla_prosody_c",.6);
        obs_data_set_double(d,"scylla_vocoder_c",.4);
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();button(source,"speak");
        const bool trio=wait_count(source,3,25)&&audio.frames-before>10000;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"scylla_mode","quartet");
        obs_data_set_string(d,"scylla_parent_d","felix");
        obs_data_set_bool(d,"scylla_independent",false);
        obs_data_set_double(d,"scylla_blend_c",.4);
        obs_data_set_double(d,"scylla_blend_d",.2);
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();button(source,"speak");
        const bool quartet=wait_count(source,4,25)&&audio.frames-before>10000;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"scylla_mode","recipe");
        obs_data_set_string(d,"scylla_recipe","voices.json");
        obs_data_set_string(d,"scylla_design","trio");
        obs_data_set_string(d,"scylla_style","File");
        obs_data_set_string(d,"scylla_style_file","style.json");
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();button(source,"speak");
        const bool imported=wait_count(source,5,25)&&audio.frames-before>10000;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"text","Hello there. I have something wonderful to tell you. We have time to listen to another voice before we leave.");
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();button(source,"speak");
        bool started=false;
        for(int i=0;i<300&&!started;++i){started=audio.frames>before+1000;std::this_thread::sleep_for(20ms);}
        const bool stopped=action(source,"stop");
        std::this_thread::sleep_for(300ms);before=audio.frames.load();
        std::this_thread::sleep_for(350ms);
        cancel=trio&&quartet&&imported&&started&&stopped&&audio.frames==before&&count(source,"completed")==5&&count(source,"failed")==0;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"scylla_mode","trained");
        obs_data_set_string(d,"scylla_style","Neutral");
        obs_data_set_string(d,"text","Hello again.");
        obs_source_update(source,d);obs_data_release(d);
        button(source,"speak");
        cancel=cancel&&wait_count(source,6,25);
        printf("SOUND_SCYLLA_OBS picker=%d blend=%d recipe=%d cancel_recover=%d trio=%d quartet=%d\n",picker,second,imported,cancel,trio,quartet);
    }
    if(backend=="spectral"&&first){
        auto* d=obs_source_get_settings(source);
        obs_data_set_double(d,"spectral_speed",1.5);
        obs_data_set_double(d,"spectral_pitch_ratio",1.25);
        obs_source_update(source,d);obs_data_release(d);
        auto before=audio.frames.load();button(source,"speak");
        second=wait_count(source,2,15)&&audio.frames-before<frames&&audio.frames-before>10000;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"text","About a computer.");
        obs_data_set_bool(d,"spectral_approximate_schwa",true);
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();button(source,"speak");
        const bool approximated=wait_count(source,3,15)&&audio.frames-before>10000;
        d=obs_source_get_settings(source);
        obs_data_set_double(d,"spectral_speed",0.5);
        obs_data_set_string(d,"text","Hello, Daisy! I love you. Hello, Daisy!");
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();
        button(source,"speak");
        bool started=false;
        for(int i=0;i<250&&!started;++i){started=audio.frames>before+1000;std::this_thread::sleep_for(20ms);}
        const bool stopped=action(source,"stop");
        std::this_thread::sleep_for(300ms);
        before=audio.frames.load();
        std::this_thread::sleep_for(350ms);
        cancel=approximated&&started&&stopped&&audio.frames==before&&count(source,"completed")==3&&count(source,"failed")==0;
        d=obs_source_get_settings(source);
        obs_data_set_double(d,"spectral_speed",1.);
        obs_data_set_string(d,"text","See me.");
        obs_source_update(source,d);obs_data_release(d);
        button(source,"speak");
        cancel=cancel&&wait_count(source,4,15);
        printf("SOUND_SPECTRAL_OBS speed=%d approximation=%d cancel_recover=%d\n",second,approximated,cancel);
    }
    if(backend=="moshi_native"&&first){
        auto speak=[&](const char* text){
            auto* d=obs_source_get_settings(source);obs_data_set_string(d,"text",text);
            obs_source_update(source,d);obs_data_release(d);button(source,"speak");
        };
        auto before=audio.frames.load();
        speak("The quick brown fox jumps over the lazy dog.");
        second=wait_count(source,2,35)&&audio.frames>before+20000;
        speak("This is a longer sentence to verify stopping speech while the native model is generating audio.");
        if(std::getenv("SOUND_MOSHI_TEST_STREAM")){
            before=audio.frames.load();
            for(int i=0;i<500&&audio.frames<=before+1000;++i)std::this_thread::sleep_for(20ms);
            second=second&&audio.frames>before+1000;
        }else std::this_thread::sleep_for(500ms);
        bool stopped=action(source,"stop");
        std::this_thread::sleep_for(1200ms);
        before=audio.frames.load();
        std::this_thread::sleep_for(800ms);
        cancel=stopped&&count(source,"completed")==2&&count(source,"failed")==0&&audio.frames==before;
        speak("Recovery works.");
        bool recovered=wait_count(source,3,35)&&audio.frames>before+10000;
        cancel=cancel&&recovered;
        if(std::getenv("SOUND_MOSHI_TEST_STREAM")){
            calldata_t c{};bool stats=proc_handler_call(obs_source_get_proc_handler(source),"sound_tts_stream_stats",&c);
            bool streamed=stats&&calldata_int(&c,"completed")==3&&calldata_int(&c,"underruns")==0&&calldata_int(&c,"frames")>24000*5;calldata_free(&c);
            printf("SOUND_MOSHI_STREAM_OBS pass=%d\n",streamed);
            cancel=cancel&&streamed;
        }
        printf("SOUND_MOSHI_OBS second=%d cancel=%d recovered=%d\n",second,cancel,recovered);
    }
    if(backend=="kokoro_native"&&first){
        auto* d=obs_source_get_settings(source);
        obs_data_set_double(d,"kokoro_native_speed",1.5);
        obs_data_set_int(d,"kokoro_native_seed",42);obs_data_set_int(d,"kokoro_native_chunk",80);
        obs_source_update(source,d);obs_data_release(d);
        auto before=audio.frames.load();
        button(source,"speak");
        second=wait_count(source,2,25)&&audio.frames-before<frames&&audio.frames-before>10000;
        d=obs_source_get_settings(source);
        obs_data_set_double(d,"kokoro_native_speed",.8);
        obs_data_set_string(d,"text","This is a longer local speech request to check that disabling a source prevents any stale audio from being played. The resident native codec must remain available for another request.");
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();button(source,"speak");
        bool started=false;
        for(int i=0;i<200&&!started;++i){started=audio.frames>before+1000;std::this_thread::sleep_for(20ms);}
        obs_source_set_enabled(source,false);std::this_thread::sleep_for(350ms);
        before=audio.frames.load();std::this_thread::sleep_for(500ms);
        cancel=started&&audio.frames==before&&count(source,"completed")==2;
        obs_source_set_enabled(source,true);
        d=obs_source_get_settings(source);obs_data_set_string(d,"text","Recovery works.");obs_source_update(source,d);obs_data_release(d);
        button(source,"speak");bool recovered=wait_count(source,3,25);
        printf("SOUND_NATIVE_TTS speed=%d cancel=%d recovered=%d\n",second,cancel,recovered);
        cancel=cancel&&recovered;
    }
    if((backend=="chatterbox_native"||backend=="codec_cpp"||backend=="zonos3")&&first){
        auto* d=obs_source_get_settings(source);
        obs_data_set_double(d,"chatterbox_native_temperature",.65);
        obs_data_set_int(d,"chatterbox_native_top_k",50);
        obs_data_set_double(d,"chatterbox_native_top_p",.9);
        obs_data_set_double(d,"chatterbox_native_repetition_penalty",1.3);
        obs_data_set_int(d,"chatterbox_native_seed",42);obs_data_set_int(d,"chatterbox_native_max_tokens",512);obs_data_set_int(d,"chatterbox_native_chunk",64);
        obs_data_set_string(d,"text",(backend=="codec_cpp"||backend=="zonos3")?"That was unexpected. Let us try again.":"[laugh] That was unexpected. [sigh] Let us try again.");
        if(backend=="codec_cpp")obs_data_set_int(d,"codec_cpp_seed",43);
        if(backend=="zonos3"){obs_data_set_int(d,"zonos3_seed",43);obs_data_set_double(d,"zonos3_speed",1.2);if(const char* ref=std::getenv("SOUND_ZONOS3_TEST_REFERENCE"))obs_data_set_string(d,"zonos3_reference_path",ref);}
        obs_source_update(source,d);obs_data_release(d);
        auto before=audio.frames.load();button(source,"speak");
        second=wait_count(source,2,35)&&audio.frames-before>20000;
        d=obs_source_get_settings(source);
        obs_data_set_string(d,"text","This is a longer local speech request to check that disabling a source prevents stale audio. The native codec must remain available for another request.");
        obs_source_update(source,d);obs_data_release(d);
        before=audio.frames.load();button(source,"speak");
        bool started=false;
        for(int i=0;i<1200&&!started;++i){started=audio.frames>before+1000;std::this_thread::sleep_for(20ms);}
        obs_source_set_enabled(source,false);std::this_thread::sleep_for(350ms);
        before=audio.frames.load();std::this_thread::sleep_for(500ms);
        cancel=started&&audio.frames==before&&count(source,"completed")==2;
        obs_source_set_enabled(source,true);
        d=obs_source_get_settings(source);obs_data_set_string(d,"text","Recovery works.");obs_source_update(source,d);obs_data_release(d);
        button(source,"speak");bool recovered=wait_count(source,3,35);
        printf("%s controls=%d cancel=%d recovered=%d\n",backend=="zonos3"?"SOUND_ZONOS3_OBS":backend=="codec_cpp"?"SOUND_NATIVE_CODEC_CPP":"SOUND_NATIVE_TURBO",second,cancel,recovered);
        cancel=cancel&&recovered;
    }
    if(backend=="bark"&&managed_assets&&first){
        // The same directory has two distinct service routes. Switching must
        // not reuse a Bark socket for Kokoro or keep the retired service alive.
        auto* d=obs_source_get_settings(source);
        obs_data_set_string(d,"backend","kokoro");
        obs_data_set_string(d,"voice_kokoro","af_heart");
        obs_data_set_string(d,"text","The local reader works.");
        obs_source_update(source,d);obs_data_release(d);
        int64_t next=0;
        for(int i=0;i<240;++i){
            next=reader_pid(source);
            if(next>0&&next!=managed_pid)break;
            std::this_thread::sleep_for(50ms);
        }
        const bool old_reaped=kill(pid_t(managed_pid),0)==-1&&errno==ESRCH;
        const bool routed=next>0&&next!=managed_pid&&old_reaped;
        button(source,"speak");
        const bool spoken=wait_count(source,2,35);
        printf("SOUND_MANAGED_BARK_ROUTE_SWITCH old_reaped=%d distinct=%d speech=%d pass=%d\n",old_reaped,routed,spoken,routed&&spoken);
        managed_shared &= routed&&spoken;
        if(routed)managed_pid=next;
    }
    bool ok=managed_shared&&picker&&text_picker&&first&&frames>20000&&nz>1000&&audio.bad.load()==0&&clock_sec>.4&&dedup&&second&&cancel;
    std::printf("SOUND_TTS_REAL_OBS backend=%s picker=%d text_picker=%d first=%d frames=%llu nonzero=%llu clock_seconds=%.3f bad=%llu dedup=%d second=%d cancel=%d completed=%lld failed=%lld pass=%d\n",
        backend.c_str(),picker,text_picker,first,(unsigned long long)frames,(unsigned long long)nz,clock_sec,(unsigned long long)audio.bad.load(),
        dedup,second,cancel,(long long)count(source,"completed"),(long long)count(source,"failed"),ok);
    obs_source_remove_audio_capture_callback(source,capture,&audio);
    obs_set_output_source(1,nullptr);
    obs_source_release(source);
    if(text)obs_source_release(text);
    if(managed_assets){
        obs_wait_for_destroy_queue();
        const bool reaped=managed_pid>0&&kill(pid_t(managed_pid),0)==-1&&errno==ESRCH;
        printf("SOUND_MANAGED_READER_REAPED pass=%d\n",reaped);
        ok &= reaped;
    }
    obs_shutdown();return ok?0:1;
}
