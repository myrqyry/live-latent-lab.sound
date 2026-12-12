#include "sa3-stt-coexist.hpp"
#include <obs.h>
#include <obs-module.h>
#include <callback/proc.h>
#include <util/platform.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <vector>
#include <string>
#include <chrono>
#include <thread>
#include <algorithm>
#include <mutex>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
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
static int partials=0;static int64_t partial_rev=0;static size_t first_partial=0;
static bool partial_routed=false,early_final=false;
static obs_source_t* caption_source=nullptr;
static void read_partial(obs_source_t* f,size_t pos){
    calldata_t d{};
    if(proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_read_v2",&d)&&calldata_bool(&d,"available")&&!calldata_bool(&d,"final")){
        auto rev=calldata_int(&d,"revision");auto* text=calldata_string(&d,"text");
        if(rev!=partial_rev&&text&&*text){partial_rev=rev;++partials;if(!first_partial){first_partial=pos;early_final=read(f).available;}
            auto* cfg=obs_source_get_settings(caption_source);
            partial_routed|=std::string(obs_data_get_string(cfg,"text"))==text;
            obs_data_release(cfg);
        }
    }
    calldata_free(&d);
}
struct Dry {std::atomic<uint64_t> frames{0};std::atomic<bool> mismatch{false};std::atomic<double> power{0};};
static void capture(void* ptr,obs_source_t*,const audio_data* a,bool){
    auto* d=static_cast<Dry*>(ptr);if(!a->data[0]||!a->data[1])return;
    auto* l=reinterpret_cast<const float*>(a->data[0]);auto* r=reinterpret_cast<const float*>(a->data[1]);
    double p=0;for(size_t i=0;i<a->frames;++i){p+=l[i]*l[i];if(std::abs(r[i]-.5f*l[i])>1e-6)d->mismatch=true;}
    double old=d->power.load();while(!d->power.compare_exchange_weak(old,old+p)){}
    d->frames+=a->frames;
}
static void feed(obs_source_t* s,const std::vector<float>& data,uint32_t rate,obs_source_t* f,std::string& transcript,int64_t& seq){
    const size_t block=rate/100;std::vector<float> l(block),r(block);
    uint64_t start=os_gettime_ns();
    const auto clock=std::chrono::steady_clock::now();
    for(size_t pos=0;pos<data.size();pos+=block){
        for(size_t i=0;i<block;++i){l[i]=pos+i<data.size()?data[pos+i]:0;r[i]=l[i]*.5f;}
        obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());
        a.frames=block;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=rate;a.timestamp=start+pos*1000000000ULL/rate;
        obs_source_output_audio(s,&a);std::this_thread::sleep_until(clock+std::chrono::nanoseconds((pos+block)*1000000000ULL/rate));drain_ui();
        read_partial(f,pos+block);auto t=read(f);if(t.available&&t.sequence!=seq){transcript+=" "+t.text;seq=t.sequence;}
    }
}
int main(int argc,char** argv){
    if((argc!=7&&argc!=8)||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_set_ui_task_handler(queue_ui);drain_ui();
    const bool moshi=std::getenv("SOUND_TEST_MOSHI_WORKER")!=nullptr;
    const char* pair_assets=moshi?std::getenv("SOUND_TEST_MOSHI_PAIR_ASSETS"):nullptr;
    const char* selected=moshi?"moshi_native":"nemotron";
    const char* model_key=moshi?"moshi_model_root":"nemotron_model_path";
    const uint32_t rate=std::stoul(argv[5]);
    obs_audio_info ai{};ai.samples_per_sec=rate;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 3;
    obs_module_t* m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
    auto* props=obs_get_source_properties("lll.sound.stt_filter");
    if(!props){puts("SOUND_STT_REGISTRY=0");obs_shutdown();return 1;}
    bool ui=obs_properties_get(props,"model_path")&&obs_properties_get(props,"caption_target");
    auto* backend=obs_properties_get(props,"backend");
    auto* d=obs_data_create();obs_data_set_string(d,"backend",selected);
    if(backend)obs_property_modified(backend,d);
    auto* model=obs_properties_get(props,model_key);
    ui=ui&&model&&obs_property_visible(model)&&obs_properties_get(props,moshi?"moshi_worker":"nemotron_right_context")&&
       !obs_property_visible(obs_properties_get(props,"model_path"));
    obs_data_release(d);obs_properties_destroy(props);
    printf(moshi?"SOUND_STT_MOSHI_PICKER=%d\n":"SOUND_STT_NEMOTRON_PICKER=%d\n",ui);
    if(!ui){obs_shutdown();return 1;}
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=320;v.base_height=v.output_height=240;v.output_format=VIDEO_FORMAT_RGBA;v.colorspace=VIDEO_CS_DEFAULT;v.range=VIDEO_RANGE_DEFAULT;v.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 5;
    obs_module_t* text=nullptr;
    if(obs_open_module(&text,"/usr/local/lib/obs-plugins/text-freetype2.so","/usr/local/share/obs/obs-plugins/text-freetype2")!=MODULE_SUCCESS||!obs_init_module(text))return 6;
    auto* target=obs_source_create("text_ft2_source_v2","STT test captions",nullptr,nullptr);
    if(!target)target=obs_source_create("text_ft2_source","STT test captions",nullptr,nullptr);
    caption_source=target;obs_register_source(&input);
    auto* s=obs_source_create("sound_stt_fixture","STT input",nullptr,nullptr);
    if(!target||!s)return 7;
    auto* cfg=obs_data_create();obs_data_set_string(cfg,"backend",selected);
    obs_data_set_string(cfg,model_key,argv[3]);
    if(moshi){obs_data_set_string(cfg,"moshi_worker",std::getenv("SOUND_TEST_MOSHI_WORKER"));obs_data_set_string(cfg,"moshi_runtime",argv[6]);}
    if(pair_assets)obs_data_set_string(cfg,"moshi_q4_model",std::getenv("SOUND_TEST_MOSHI_STT_Q4"));
    if(const char* device=std::getenv("SOUND_TEST_NEMOTRON_DEVICE"))
        obs_data_set_string(cfg,"nemotron_device",device);
    if(argc==8)obs_data_set_string(cfg,"model_path",argv[7]);
    if(std::string(argv[6])!="-")obs_data_set_string(cfg,"nemotron_library",argv[6]);
    obs_data_set_string(cfg,"caption_target",obs_source_get_uuid(target));obs_data_set_int(cfg,"max_phrase_ms",15000);
    obs_data_set_int(cfg,"silence_ms",1500);obs_data_set_int(cfg,"caption_hold_ms",15000);
    auto* f=obs_source_create("lll.sound.stt_filter","STT",cfg,nullptr);obs_data_release(cfg);
    if(!f)return 8;
    obs_source_filter_add(s,f);obs_set_output_source(1,s);obs_source_set_audio_mixers(s,1);
    obs_source_inc_active(s);obs_source_set_audio_active(s,true);
    Dry dry;obs_source_add_audio_capture_callback(s,capture,&dry);
    const auto init_started=std::chrono::steady_clock::now();
    // CUDA context creation and cold model loads can exceed the 10 s
    // performance target. Measure that target separately from functional
    // readiness, instead of feeding audio while status is still "loading".
    constexpr int functional_deadline_ms=20000;
    for(int i=0;i<functional_deadline_ms/20&&read(f).status!="ready";++i)
        std::this_thread::sleep_for(20ms);
    const auto initial=read(f);
    const auto init_ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-init_started).count();
    bool ready=initial.status=="ready";
    if(moshi){
        calldata_t runtime{};ready=ready&&proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_runtime_v1",&runtime)&&
            std::string(calldata_string(&runtime,"device"))=="CUDA0";calldata_free(&runtime);
    }
    const bool within_startup_target=ready&&init_ms<=10000;
    printf("SOUND_STT_INITIAL_READY backend=%s status=%s elapsed_ms=%lld deadline_ms=%d within_10s=%d ready=%d\n",
        selected,initial.status.c_str(),(long long)init_ms,functional_deadline_ms,within_startup_target,ready);
    std::string transcript;int64_t seq=0;
    feed(s,std::vector<float>(rate,0),rate,f,transcript,seq);
    bool silence=seq==0&&transcript.empty()&&partials==0;
    std::ifstream file(argv[4],std::ios::binary|std::ios::ate);
    const auto bytes=file.tellg();if(bytes<=0)return 9;
    std::vector<float> audio(size_t(bytes)/4);file.seekg(0);file.read(reinterpret_cast<char*>(audio.data()),bytes);
    auto stream=audio;stream.resize(stream.size()+rate*2,0);
    if(pair_assets){
        struct Speech {std::atomic<uint64_t> frames{0},nonzero{0},bad{0};} speech;
        auto capture_speech=[](void* ptr,obs_source_t*,const audio_data* a,bool){
            auto& v=*static_cast<Speech*>(ptr);
            auto* samples=reinterpret_cast<const float*>(a->data[0]);
            if(!samples)return;
            uint64_t nz=0,bad=0;
            for(size_t i=0;i<a->frames;++i){nz+=std::abs(samples[i])>.001f;bad+=!std::isfinite(samples[i]);}
            v.frames+=a->frames;v.nonzero+=nz;v.bad+=bad;
        };
        auto* settings=obs_data_create();
        obs_data_set_string(settings,"backend","moshi_native");
        obs_data_set_string(settings,"voice_moshi_native","default");
        obs_data_set_bool(settings,"moshi_paired",true);
        obs_data_set_bool(settings,"moshi_streaming",true);
        obs_data_set_string(settings,"reader_assets",pair_assets);
        obs_data_set_string(settings,"text","Hello from Live Latent Lab.");
        auto* speaker=obs_source_create("lll.sound.tts_source","Paired TTS",settings,nullptr);
        obs_data_release(settings);
        if(!speaker)return 12;
        obs_source_add_audio_capture_callback(speaker,capture_speech,&speech);
        obs_set_output_source(2,speaker);obs_source_set_audio_mixers(speaker,1);obs_source_set_audio_active(speaker,true);
        auto stat=[&](const char* proc,const char* key){
            calldata_t c{};bool ok=proc_handler_call(obs_source_get_proc_handler(speaker),proc,&c);
            auto value=ok?calldata_int(&c,key):-1;calldata_free(&c);return value;
        };
        auto act=[&](const char* key){
            calldata_t c{};calldata_set_string(&c,"id",key);
            bool ok=proc_handler_call(obs_source_get_proc_handler(speaker),"mqr_source_action_v1",&c)&&calldata_bool(&c,"accepted");
            calldata_free(&c);return ok;
        };
        auto speak=[&](const char* text){
            auto* d=obs_source_get_settings(speaker);obs_data_set_string(d,"text",text);obs_source_update(speaker,d);obs_data_release(d);
            auto* p=obs_source_properties(speaker);auto* b=obs_properties_get(p,"speak");if(b)obs_property_button_clicked(b,speaker);obs_properties_destroy(p);return b!=nullptr;
        };
        auto completed=[&](int n,int seconds){
            for(int i=0;i<seconds*20;++i){
                drain_ui();
                if(stat("sound_tts_status_v1","failed")>0)return false;
                if(stat("sound_tts_status_v1","completed")==n)return true;
                std::this_thread::sleep_for(50ms);
            }return false;
        };
        auto pressure_free=[](){
            const char* dir=std::getenv("LLL_GPU_INIT_LOCK_DIR");if(!dir||!*dir)dir=std::getenv("XDG_RUNTIME_DIR");
            if(!dir||!*dir)return false;
            const auto path=std::string(dir)+"/lll-gpu-audio-pressure-v1.lock";
            int fd=open(path.c_str(),O_RDWR|O_CLOEXEC|O_NOFOLLOW);
            if(fd<0)return false;
            bool acquired=flock(fd,LOCK_SH|LOCK_NB)==0;close(fd);return acquired;
        };
        std::this_thread::sleep_for(350ms);
        bool warm=speak("Hello from Live Latent Lab.")&&completed(1,35);
        auto reader_pid=stat("sound_tts_reader_status_v1","pid");
        auto before_frames=speech.frames.load();
        bool accepted=speak("The quick brown fox jumps over the lazy dog.");
        feed(s,stream,rate,f,transcript,seq);
        bool concurrent=accepted&&completed(2,20)&&speech.frames>before_frames+rate*3&&
            stat("sound_tts_reader_status_v1","pid")==reader_pid&&reader_pid>0;
        const bool protected_pair=!pressure_free();
        const bool recognized=seq>0&&transcript.find("brown fox")!=std::string::npos&&transcript.find("lazy dog")!=std::string::npos;
        before_frames=speech.frames.load();
        bool started=speak("This longer sentence is used to verify cancellation while the recognizer remains available.");
        for(int i=0;i<400&&speech.frames<=before_frames+1000;++i)std::this_thread::sleep_for(20ms);
        bool audible=started&&speech.frames>before_frames+1000;
        bool stopped=act("stop");
        std::this_thread::sleep_for(1100ms);before_frames=speech.frames.load();
        std::this_thread::sleep_for(600ms);
        bool cancelled=audible&&stopped&&speech.frames==before_frames&&stat("sound_tts_status_v1","completed")==2&&stat("sound_tts_status_v1","failed")==0;
        auto underruns=stat("sound_tts_stream_stats","underruns");
        bool pair_ok=ready&&silence&&warm&&concurrent&&recognized&&protected_pair&&cancelled&&underruns==0&&speech.bad==0&&speech.nonzero>rate&&read(f).dropped==0;
        printf("SOUND_MOSHI_PAIR_OBS warm=%d concurrent=%d recognized=%d protected=%d cancelled=%d underruns=%lld frames=%llu partials=%d pass=%d\n",warm,concurrent,recognized,protected_pair,cancelled,(long long)underruns,(unsigned long long)speech.frames.load(),partials,pair_ok);
        if(std::getenv("SOUND_TEST_MOSHI_PAIR_STRESS")&&pair_ok){
            // Linux-only native PID observation of this fixture's own managed reader.
            auto native_pid=[&](){
                auto parent=stat("sound_tts_reader_status_v1","pid");
                std::ifstream file("/proc/"+std::to_string(parent)+"/task/"+std::to_string(parent)+"/children");
                int64_t child=0;file>>child;return child;
            };
            auto collect_final=[&](std::string& words,int64_t before){
                for(int i=0;i<160&&seq==before;++i){
                    drain_ui();auto r=read(f);
                    if(r.available&&r.sequence>seq){words+=" "+r.text;seq=r.sequence;break;}
                    std::this_thread::sleep_for(25ms);
                }
                auto r=read(f);
                printf("SOUND_MOSHI_PAIR_STRESS_STT seq=%lld prior=%lld status=%s dropped=%lld text=%s\n",(long long)seq,(long long)before,r.status.c_str(),(long long)r.dropped,words.c_str());
                fflush(stdout);
                return seq>before&&words.find("brown fox")!=std::string::npos&&words.find("lazy dog")!=std::string::npos&&r.dropped==0;
            };
            int64_t original=0;bool short_ok=true;
            for(int i=0;i<3&&short_ok;++i){
                auto prior=seq;std::string words;
                short_ok=speak("Hello from Live Latent Lab.");
                feed(s,stream,rate,f,words,seq);
                short_ok=short_ok&&collect_final(words,prior)&&completed(3+i,30)&&!pressure_free();
                auto pid=native_pid();
                if(!i)original=pid;
                short_ok=short_ok&&pid>0&&pid==original;
                printf("SOUND_MOSHI_PAIR_STRESS_SHORT round=%d native=%lld sequence=%lld pass=%d\n",i+1,(long long)pid,(long long)seq,short_ok);
                fflush(stdout);
            }
            const auto chunks=stat("sound_tts_stream_stats","completed");
            const auto rebuffered=stat("sound_tts_stream_stats","rebuffered_boundaries");
            auto prior=seq;auto start=std::chrono::steady_clock::now();
            const char* long_text="The little lighthouse stood on a quiet hill, and the keeper watched the boats sailing toward the shore. The wind carried the sound of the waves, while the lights of the town shone across the water.";
            bool longer=short_ok&&speak(long_text);
            for(int i=0;longer&&i<8&&stat("sound_tts_status_v1","completed")<6;++i){
                if(stat("sound_tts_status_v1","failed")>0)break;
                std::string words;auto before=seq;
                feed(s,stream,rate,f,words,seq);
                longer=collect_final(words,before)&&!pressure_free();
            }
            bool finished=longer&&completed(6,15);
            auto new_pid=native_pid();
            auto count=stat("sound_tts_stream_stats","completed")-chunks;
            auto failures=stat("sound_tts_status_v1","failed");
            auto under=stat("sound_tts_stream_stats","underruns");
            bool stress=finished&&seq>prior&&count>=2&&new_pid>0&&new_pid==original&&failures==0&&under==0&&read(f).dropped==0;
            auto pauses=stat("sound_tts_stream_stats","rebuffered_boundaries")-rebuffered;
            printf("SOUND_MOSHI_PAIR_STRESS_RESIDENCY same_pid=%d boundary_rebuffers=%lld\n",new_pid==original,(long long)pauses);
            printf("SOUND_MOSHI_PAIR_STRESS chunks=%lld initial_pid=%lld final_pid=%lld failures=%lld underruns=%lld elapsed_ms=%lld pass=%d\n",(long long)count,(long long)original,(long long)new_pid,(long long)failures,(long long)under,(long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count(),stress);
            pair_ok=pair_ok&&stress;
        }
        if(const char* recycle_fixture=std::getenv("SOUND_TEST_MOSHI_STT_RECYCLE_RAW");recycle_fixture&&pair_ok){
            // Observe only children of this isolated test process.
            auto listener_pid=[&](){
                namespace fs=std::filesystem;
                std::error_code ec;
                const auto executable=fs::canonical(std::getenv("SOUND_TEST_MOSHI_WORKER"),ec);
                if(ec)return int64_t(0);
                for(const auto& task:fs::directory_iterator("/proc/self/task")){
                    std::ifstream children(task.path()/"children");
                    int64_t pid;
                    while(children>>pid){
                        auto path=fs::read_symlink("/proc/"+std::to_string(pid)+"/exe",ec);
                        if(!ec&&path==executable)return pid;
                    }
                }
                return int64_t(0);
            };
            auto final_text=[&](std::string& words,int64_t before){
                for(int i=0;i<160&&seq==before;++i){
                    drain_ui();auto r=read(f);
                    if(r.available&&r.sequence>seq){words+=" "+r.text;seq=r.sequence;break;}
                    std::this_thread::sleep_for(25ms);
                }
                std::transform(words.begin(),words.end(),words.begin(),[](unsigned char c){return std::tolower(c);});
                return seq==before+1&&words.find("hello")!=std::string::npos&&words.find("lab")!=std::string::npos&&read(f).dropped==0;
            };
            std::ifstream short_file(recycle_fixture,std::ios::binary|std::ios::ate);
            auto length=short_file.tellg();
            bool recycle=length>0&&length<rate*4*5;
            std::vector<float> short_audio;
            if(recycle){short_audio.resize(size_t(length)/4);short_file.seekg(0);short_file.read(reinterpret_cast<char*>(short_audio.data()),length);recycle=bool(short_file);}
            short_audio.resize(short_audio.size()+rate*2,0.f);
            // One finalized phrase already consumed a native reset in baseline.
            const auto original=listener_pid();int64_t replacement=0;
            for(int i=0;i<17&&recycle;++i){
                std::string words;auto before=seq;
                feed(s,short_audio,rate,f,words,seq);
                auto pid=listener_pid();
                recycle=final_text(words,before)&&pid>0&&!pressure_free();
                if(i<15)recycle=recycle&&pid==original;
                if(i==15){replacement=pid;recycle=recycle&&pid!=original;}
                if(i==16)recycle=recycle&&pid==replacement;
                printf("SOUND_MOSHI_STT_RECYCLE round=%d pid=%lld seq=%lld dropped=%lld text=%s pass=%d\n",i+1,(long long)pid,(long long)seq,(long long)read(f).dropped,words.c_str(),recycle);
                fflush(stdout);
            }
            // Interrupt a recognition phrase during actual audible TTS,
            // not by stopping the external fixture or releasing both roles.
            const auto old_partials=partials;
            auto before=seq;std::string ignored;
            auto frames_before=speech.frames.load();
            bool started=recycle&&speak("The little lighthouse stood on a quiet hill, and the keeper watched the boats sailing toward the shore.");
            for(int i=0;started&&i<1000&&speech.frames<=frames_before+1000;++i)std::this_thread::sleep_for(20ms);
            bool audible=started&&speech.frames>frames_before+1000;
            std::vector<float> excerpt(audio.begin(),audio.begin()+std::min<size_t>(audio.size(),rate*3));
            if(audible)feed(s,excerpt,rate,f,ignored,seq);
            bool interrupted=audible&&partials>old_partials&&seq==before;
            obs_source_set_enabled(f,false);
            for(int i=0;i<200&&read(f).status!="off";++i){drain_ui();std::this_thread::sleep_for(20ms);}
            drain_ui();
            calldata_t gone{};bool invalidated=proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_read_v2",&gone)&&!calldata_bool(&gone,"available")&&!read(f).available;
            calldata_free(&gone);
            auto* caption=obs_source_get_settings(target);
            invalidated=invalidated&&std::string(obs_data_get_string(caption,"text")).empty();
            obs_data_release(caption);
            bool protected_by_speaker=!pressure_free();
            obs_source_set_enabled(f,true);
            for(int i=0;i<1000&&read(f).status!="ready";++i){drain_ui();std::this_thread::sleep_for(20ms);}
            auto resumed_pid=listener_pid();
            std::string again;feed(s,short_audio,rate,f,again,seq);
            bool resumed=final_text(again,before)&&resumed_pid>0&&resumed_pid!=replacement;
            bool finished=completed(3,30)&&stat("sound_tts_stream_stats","underruns")==0;
            bool ok=recycle&&interrupted&&invalidated&&protected_by_speaker&&resumed&&finished;
            printf("SOUND_MOSHI_STT_RECYCLE_RESULT recycled=%d interrupted=%d invalidated=%d protected=%d resumed=%d tts_completed=%d pass=%d\n",recycle,interrupted,invalidated,protected_by_speaker,resumed,finished,ok);
            pair_ok=pair_ok&&ok;
        }
        if(std::getenv("SOUND_TEST_MOSHI_BARGE")&&pair_ok){
            auto* config=obs_source_get_settings(speaker);
            obs_data_set_string(config,"speech_input","plugin");
            obs_data_set_string(config,"stt_source",(std::string(obs_source_get_uuid(s))+"/"+obs_source_get_uuid(f)).c_str());
            obs_data_set_bool(config,"stt_barge_in",true);
            obs_source_update(speaker,config);obs_data_release(config);
            auto ticket=[&](const char* text){
                calldata_t c{};calldata_set_string(&c,"text",text);
                bool accepted=proc_handler_call(obs_source_get_proc_handler(speaker),"sound_tts_enqueue_local_ticket_v1",&c)&&calldata_bool(&c,"accepted");
                auto id=accepted?calldata_int(&c,"request"):0;calldata_free(&c);return id;
            };
            auto state=[&](int64_t id){
                calldata_t c{};calldata_set_int(&c,"request",id);
                bool ok=proc_handler_call(obs_source_get_proc_handler(speaker),"sound_tts_request_status_v1",&c);
                std::string result=ok&&calldata_string(&c,"state")?calldata_string(&c,"state"):"";
                calldata_free(&c);return result;
            };
            auto interruptions=[&](){return stat("sound_tts_barge_status_v1","interruptions");};
            std::this_thread::sleep_for(500ms);drain_ui();
            auto previous=interruptions();
            auto frames=speech.frames.load();
            auto current=ticket("The little lighthouse stood on a quiet hill, and the keeper watched the boats sailing toward the shore.");
            auto queued=ticket("This queued reply must not be played.");
            for(int i=0;i<1000&&speech.frames<=frames+1000;++i){drain_ui();std::this_thread::sleep_for(20ms);}
            bool audible=current>0&&queued>0&&speech.frames>frames+1000&&state(current)=="running"&&state(queued)=="queued"&&interruptions()==previous;
            auto before=seq;auto old_partials=partials;
            std::string text;
            std::vector<float> excerpt(audio.begin(),audio.begin()+std::min<size_t>(audio.size(),rate*3));
            feed(s,excerpt,rate,f,text,seq);
            bool early=audible&&partials>old_partials&&seq==before&&interruptions()==previous+1&&state(current)=="cancelled"&&state(queued)=="cancelled";
            // Finish the same phrase. Neither further partials nor final
            // recognition may speak or interrupt a newly submitted reply.
            std::vector<float> tail(audio.begin()+excerpt.size(),audio.end());tail.resize(tail.size()+rate*2,0.f);
            feed(s,tail,rate,f,text,seq);
            for(int i=0;i<160&&seq==before;++i){drain_ui();auto r=read(f);if(r.available&&r.sequence>seq){text+=" "+r.text;seq=r.sequence;}std::this_thread::sleep_for(25ms);}
            auto stopped_frames=speech.frames.load();
            std::this_thread::sleep_for(1200ms);
            bool no_relay=seq==before+1&&interruptions()==previous+1&&speech.frames==stopped_frames&&stat("sound_tts_status_v1","completed")==2;
            auto next=ticket("Hello from Live Latent Lab.");
            bool recovery=next>0&&completed(3,35)&&state(next)=="audio_submitted"&&interruptions()==previous+1;
            bool pass=early&&no_relay&&recovery&&stat("sound_tts_status_v1","failed")==0&&stat("sound_tts_stream_stats","underruns")==0&&read(f).dropped==0;
            printf("SOUND_MOSHI_BARGE audible=%d early=%d no_relay=%d recovery=%d interrupts=%lld pass=%d\n",audible,early,no_relay,recovery,(long long)interruptions(),pass);
            pair_ok=pair_ok&&pass;
        }
        obs_source_remove_audio_capture_callback(speaker,capture_speech,&speech);
        obs_set_output_source(2,nullptr);obs_source_release(speaker);obs_wait_for_destroy_queue();
        const auto prior=seq;
        std::string remaining;feed(s,stream,rate,f,remaining,seq);
        bool survives=seq>prior&&remaining.find("brown fox")!=std::string::npos&&!pressure_free();
        obs_source_remove_audio_capture_callback(s,capture,&dry);obs_source_dec_active(s);obs_set_output_source(1,nullptr);
        obs_source_filter_remove(s,f);obs_source_release(f);obs_source_release(s);obs_wait_for_destroy_queue();drain_ui();
        obs_source_release(target);obs_wait_for_destroy_queue();drain_ui();
        bool released=false;for(int i=0;i<100&&!released;++i){released=pressure_free();std::this_thread::sleep_for(20ms);}
        printf("SOUND_MOSHI_PAIR_TEARDOWN survives=%d released=%d pass=%d\n",survives,released,survives&&released);
        obs_shutdown();return pair_ok&&survives&&released?0:1;
    }
    Sa3SttCoexist diffusion;
    const bool diffusion_started=moshi||diffusion.start();
    feed(s,stream,rate,f,transcript,seq);
    for(int i=0;i<180;++i){
        drain_ui();auto r=read(f);if(r.available&&r.sequence!=seq){transcript+=" "+r.text;seq=r.sequence;}
        if(seq&&r.status=="ready"&&i>20)break;
        std::this_thread::sleep_for(50ms);
    }
    drain_ui();auto result=read(f);
    std::string lower=transcript;std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return std::tolower(c);});
    bool words=moshi?(lower.find("brown fox")!=std::string::npos&&lower.find("lazy dog")!=std::string::npos):lower.find("country")!=std::string::npos&&lower.find("ask")!=std::string::npos;
    cfg=obs_source_get_settings(target);std::string caption=obs_data_get_string(cfg,"text");obs_data_release(cfg);
    calldata_t final_view{};
    bool final_ok=proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_read_v2",&final_view)
        &&calldata_bool(&final_view,"available")&&calldata_bool(&final_view,"final")
        &&calldata_string(&final_view,"text")&&result.text==calldata_string(&final_view,"text");
    calldata_free(&final_view);
    bool routed=!caption.empty()&&caption==result.text&&final_ok;
    bool live=partials>=2&&first_partial<audio.size()&&partial_routed&&!early_final;
    printf(moshi?"SOUND_STT_MOSHI_LIVE rate=%u updates=%d first_audio_ms=%zu routed=%d pass=%d\n":"SOUND_STT_NEMOTRON_LIVE rate=%u updates=%d first_audio_ms=%zu routed=%d pass=%d\n",rate,partials,first_partial*1000/rate,partial_routed,live);
    bool clean=!dry.mismatch&&dry.frames>audio.size()&&dry.power>1&&result.dropped==0;
    obs_source_set_muted(s,true);
    const auto before=seq;const auto before_partials=partials;feed(s,audio,rate,f,transcript,seq);
    bool muted=seq==before&&partials==before_partials;
    obs_source_set_enabled(f,false);
    for(int i=0;i<200&&read(f).status!="off";++i){drain_ui();std::this_thread::sleep_for(20ms);}
    drain_ui();
    bool off=read(f).status=="off"&&!read(f).available;
    cfg=obs_source_get_settings(target);off=off&&std::string(obs_data_get_string(cfg,"text")).empty();obs_data_release(cfg);
    cfg=obs_data_create();obs_data_set_string(cfg,model_key,"/nonexistent/stt-model.bin");obs_source_update(f,cfg);obs_data_release(cfg);
    obs_source_set_enabled(f,true);
    for(int i=0;i<200&&read(f).status!="model_error";++i){drain_ui();std::this_thread::sleep_for(20ms);}
    bool missing=read(f).status=="model_error"&&!read(f).available;
    if(moshi){
        calldata_t runtime{};missing=missing&&proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_runtime_v1",&runtime)&&
            std::string(calldata_string(&runtime,"reason"))=="model_missing";calldata_free(&runtime);
    }
    cfg=obs_data_create();obs_data_set_string(cfg,model_key,argv[3]);obs_source_update(f,cfg);obs_data_release(cfg);
    for(int i=0;i<500&&read(f).status!="ready";++i){drain_ui();std::this_thread::sleep_for(20ms);}
    bool recovered=read(f).status=="ready";
    printf("SOUND_STT_LIFECYCLE off=%d missing=%d recovered=%d\n",off,missing,recovered);
    bool ok=live&&ui&&ready&&silence&&words&&routed&&clean&&muted&&off&&missing&&recovered;
    if(moshi&&recovered){
        obs_source_set_muted(s,false);
        auto old_partials=partials;auto prior=seq;std::string ignored;
        // Disable during a partial phrase and assert no stale final.
        std::vector<float> excerpt(audio.begin(),audio.begin()+std::min<size_t>(audio.size(),rate*3));
        feed(s,excerpt,rate,f,ignored,prior);
        bool interrupted=partials>old_partials;
        obs_source_set_enabled(f,false);
        for(int i=0;i<200&&read(f).status!="off";++i){drain_ui();std::this_thread::sleep_for(20ms);}
        drain_ui();
        calldata_t gone{};bool invalidated=proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_read_v2",&gone)&&!calldata_bool(&gone,"available")&&!read(f).available;
        calldata_free(&gone);
        cfg=obs_source_get_settings(target);invalidated=invalidated&&std::string(obs_data_get_string(cfg,"text")).empty();obs_data_release(cfg);
        obs_source_set_enabled(f,true);
        for(int i=0;i<1000&&read(f).status!="ready";++i){drain_ui();std::this_thread::sleep_for(20ms);}
        std::string again;auto after=prior;feed(s,stream,rate,f,again,after);
        for(int i=0;i<100&&after==prior;++i){drain_ui();auto r=read(f);if(r.available&&r.sequence!=after){again+=" "+r.text;after=r.sequence;}std::this_thread::sleep_for(50ms);}
        bool resumed=after>prior&&again.find("brown fox")!=std::string::npos&&again.find("lazy dog")!=std::string::npos;
        printf("SOUND_STT_MOSHI_EPOCH interrupted=%d invalidated=%d recovered=%d\n",interrupted,invalidated,resumed);
        ok=ok&&interrupted&&invalidated&&resumed;
    }
    if(!moshi&&argc==8&&rate==48000){
        cfg=obs_data_create();obs_data_set_string(cfg,"backend","whisper");obs_source_update(f,cfg);obs_data_release(cfg);
        std::this_thread::sleep_for(200ms);
        for(int i=0;i<500&&read(f).status!="ready";++i){drain_ui();std::this_thread::sleep_for(20ms);}
        obs_source_set_muted(s,false);
        std::string switched;auto next=seq;
        feed(s,stream,rate,f,switched,next);
        for(int i=0;i<180&&next==seq;++i){drain_ui();auto r=read(f);if(r.available&&r.sequence!=next){switched+=" "+r.text;next=r.sequence;}std::this_thread::sleep_for(50ms);}
        std::transform(switched.begin(),switched.end(),switched.begin(),[](unsigned char c){return std::tolower(c);});
        bool whisper=next>seq&&switched.find("country")!=std::string::npos;
        cfg=obs_source_get_settings(f);
        bool saved=std::string(obs_data_get_string(cfg,"nemotron_model_path"))==argv[3]&&
            std::string(obs_data_get_string(cfg,"model_path"))==argv[7];
        obs_data_set_string(cfg,"backend","nemotron");obs_source_update(f,cfg);obs_data_release(cfg);
        std::this_thread::sleep_for(200ms);
        for(int i=0;i<500&&read(f).status!="ready";++i){drain_ui();std::this_thread::sleep_for(20ms);}
        auto old_partials=partials;
        std::vector<float> excerpt(audio.begin(),audio.begin()+std::min<size_t>(audio.size(),rate*4));
        std::string unused;auto last=next;
        feed(s,excerpt,rate,f,unused,last);
        bool returned=partials>old_partials;
        obs_source_set_enabled(f,false);
        for(int i=0;i<200&&read(f).status!="off";++i){drain_ui();std::this_thread::sleep_for(20ms);}
        drain_ui();
        calldata_t gone{};bool invalidated=proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_read_v2",&gone)&&
             !calldata_bool(&gone,"available")&&!read(f).available;calldata_free(&gone);
        cfg=obs_source_get_settings(target);
        invalidated=invalidated&&std::string(obs_data_get_string(cfg,"text")).empty();obs_data_release(cfg);
        printf("SOUND_STT_NEMOTRON_SWITCH whisper=%d saved=%d returned=%d invalidated=%d\n",whisper,saved,returned,invalidated);
        ok=ok&&whisper&&saved&&returned&&invalidated;
    }

    const bool diffusion_finished=moshi||diffusion.finish();
    ok=ok&&diffusion_started&&diffusion_finished;
    printf("SOUND_STT_REAL rate=%u ui=%d ready=%d silence=%d words=%d routed=%d dry=%d muted=%d sequences=%lld inference_ms=%lld frames=%llu pass=%d\n",rate,ui,ready,silence,words,routed,clean,muted,(long long)seq,(long long)result.ms,(unsigned long long)dry.frames.load(),ok);
    printf("SOUND_STT_FIXTURE_TEXT: %s\n",transcript.c_str());
    obs_source_remove_audio_capture_callback(s,capture,&dry);obs_source_dec_active(s);obs_set_output_source(1,nullptr);
    obs_source_filter_remove(s,f);obs_source_release(f);obs_source_release(s);obs_wait_for_destroy_queue();drain_ui();obs_source_release(target);obs_wait_for_destroy_queue();drain_ui();obs_shutdown();
    return ok?0:1;
}
