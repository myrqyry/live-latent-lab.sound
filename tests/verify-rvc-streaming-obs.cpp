#include "inference-recovery-probe.hpp"
#ifdef SOUND_RT_PROBE
#include "rt-callback-probe.hpp"
#endif
#include "audio-dispatch-timing.hpp"
#include <obs.h>
#include <obs-module.h>
#include <util/config-file.h>
#include <util/bmem.h>
#include <callback/proc.h>
#include <util/platform.h>
#include <array>
#include <vector>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <string>
#include <fstream>
#include <filesystem>
#include <signal.h>
#include <sys/syscall.h>
#include <unistd.h>
struct Stats{
    std::vector<float> l,r;size_t count=0;bool invalid=false;
    explicit Stats(size_t n):l(n),r(n){}
};
static void capture(void* ptr,obs_source_t*,const audio_data* a,bool){
    auto& s=*static_cast<Stats*>(ptr);
    if(!a->data[0]||!a->data[1]){s.invalid=true;return;}
    auto* l=reinterpret_cast<const float*>(a->data[0]);auto* r=reinterpret_cast<const float*>(a->data[1]);
    for(size_t i=0;i<a->frames&&s.count<s.l.size();++i,++s.count){
        s.l[s.count]=l[i];s.r[s.count]=r[i];
        if(!std::isfinite(l[i])||!std::isfinite(r[i])||std::abs(l[i])>1||std::abs(r[i])>1)s.invalid=true;
    }
}
static const char* name(void*){return "RVC fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static obs_source_info fixture={.id="rvc_fixture",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy};
struct Result{std::string status;long long hops=0;double pitch=0,ms=0;};
static Result snapshot(obs_source_t* f){
    calldata_t d{};Result r;
    if(proc_handler_call(obs_source_get_proc_handler(f),"sound_rvc_streaming_v1",&d)){
        const char* s=calldata_string(&d,"status");if(s)r.status=s;
        r.hops=calldata_int(&d,"hops");r.pitch=calldata_float(&d,"pitch_hz");r.ms=calldata_float(&d,"processing_ms");
    }
    calldata_free(&d);return r;
}
static double rms(const Stats& s,size_t rate,bool stereo_difference=false){
    if(s.count<=rate/2)return 0;double power=0;
    for(size_t i=rate/2;i<s.count;++i){double v=stereo_difference?s.l[i]-s.r[i]:s.l[i];power+=v*v;}
    return std::sqrt(power/(s.count-rate/2));
}
// Select only a direct child of this isolated libobs test process, with
// the expected executable. Signal via pidfd so PID reuse cannot redirect
// the injected crash to another process.
static bool crash_owned_helper(const char* executable){
    namespace fs=std::filesystem;
    std::error_code error;
    auto expected=fs::canonical(executable,error);if(error)return false;
    for(const auto& task:fs::directory_iterator("/proc/self/task",error)){
        std::ifstream children(task.path()/"children");int pid;
        while(children>>pid){
            if(pid<=1)continue;
            int fd=int(syscall(SYS_pidfd_open,pid,0));if(fd<0)continue;
            auto actual=fs::canonical("/proc/"+std::to_string(pid)+"/exe",error);
            bool ok=!error&&actual==expected&&syscall(SYS_pidfd_send_signal,fd,SIGKILL,nullptr,0)==0;
            close(fd);if(ok)return true;
        }
    }
    return false;
}
int main(int argc,char** argv){
    if(argc!=6)return 2;
    uint32_t rate=std::getenv("SOUND_RVC_RATE")?std::atoi(std::getenv("SOUND_RVC_RATE")):48000;
    if(!obs_startup("en-US",std::getenv("SOUND_RVC_TEST_CONFIG"),nullptr))return 3;
    obs_audio_info ai{};ai.samples_per_sec=rate;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 4;
    obs_module_t* module=nullptr;if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 5;
    obs_register_source(&fixture);
    auto* source=obs_source_create("rvc_fixture","tone",nullptr,nullptr);
    auto* d=obs_data_create();obs_data_set_string(d,"helper",argv[3]);obs_data_set_string(d,"model",argv[4]);
    obs_data_set_double(d,"mix",0);
    const bool controls_test=std::getenv("SOUND_RVC_CONTROLS_TEST")!=nullptr;
    if(controls_test){obs_data_set_bool(d,"retrieval_controls",true);obs_data_set_double(d,"retrieval_strength",.5);obs_data_set_double(d,"retrieval_protection",0);}
    const bool restore_indexed=std::getenv("SOUND_RVC_RESTORE_INDEXED")!=nullptr;
    if(restore_indexed){obs_data_set_bool(d,"retrieval_controls",true);obs_data_set_double(d,"retrieval_strength",.65);}
    const bool import_test=std::getenv("SOUND_RVC_IMPORT_TEST")!=nullptr;
    if(import_test){
        for(const auto& pair:std::initializer_list<std::pair<const char*,const char*>>{
            {"import_python","RVC_IMPORT_PYTHON"},{"import_checkpoint","RVC_IMPORT_CHECKPOINT"},
            {"import_index","RVC_IMPORT_INDEX"},{"import_output","RVC_IMPORT_OUTPUT"},{"import_precision_report","RVC_IMPORT_PRECISION_REPORT"},
            {"import_shared","RVC_IMPORT_SHARED"},{"import_template_32","RVC_IMPORT_TEMPLATE32"},
            {"import_template_40","RVC_IMPORT_TEMPLATE40"},{"import_template_48","RVC_IMPORT_TEMPLATE48"},
            {"import_fcpe","RVC_IMPORT_FCPE"},{"import_worker","RVC_IMPORT_WORKER"},
            {"import_retrieval_worker","RVC_IMPORT_RETRIEVAL_WORKER"}}){
            const char*v=std::getenv(pair.second);obs_data_set_string(d,pair.first,v?v:"");
        }
        if(auto*v=std::getenv("RVC_IMPORT_BACKEND"))obs_data_set_string(d,"import_backend",v);
        obs_data_set_string(d,"import_pitch",std::getenv("RVC_IMPORT_PITCH")?std::getenv("RVC_IMPORT_PITCH"):"fcpe");
    }
    RecoveryFixture recovery_fixture;
    const bool explicit_test=std::getenv("SOUND_EXPLICIT_RECOVERY_TEST")!=nullptr;
    if(explicit_test){if(!recovery_fixture.create())return 9;obs_data_set_string(d,"helper",recovery_fixture.alias.c_str());}
    auto* filter=obs_source_create("lll.sound.stts_rvc_streaming_filter","timbre",d,nullptr);
    if(!source||!filter)return 6;
    auto* props=obs_source_properties(filter);
    bool picker=obs_properties_get(props,"pitch")&&obs_properties_get(props,"mix")&&obs_properties_get(props,"model")&&obs_properties_get(props,"helper")&&!obs_properties_get(props,"voice_checkpoint");
    obs_properties_destroy(props);
    obs_source_filter_add(source,filter);obs_set_output_source(1,source);
    obs_source_set_audio_mixers(source,1);obs_source_inc_active(source);obs_source_set_audio_active(source,true);
    obs_source_set_async_unbuffered(source,true);
    Result r;
    bool waiting_gpu=false;
    for(int i=0;i<4500;++i){r=snapshot(filter);waiting_gpu|=r.status=="waiting_gpu";if(r.status=="ready"||r.status=="error")break;std::this_thread::sleep_for(std::chrono::milliseconds(10));}
    if(std::getenv("SOUND_RVC_EXPECT_ADMISSION")){
        bool ok=waiting_gpu&&r.status=="ready";
        printf("RVC_ADMISSION waited=%d ready=%d pass=%d\n",waiting_gpu,r.status=="ready",ok);
        obs_source_filter_remove(source,filter);obs_source_release(filter);obs_data_release(d);obs_set_output_source(1,nullptr);obs_source_dec_active(source);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    const char* expected_fault=std::getenv("SOUND_RVC_EXPECT_FAULT");
    bool missing=explicit_test||expected_fault;
    if(r.status!=(missing?"error":"ready")){printf("RVC init=%s\n",r.status.c_str());return 7;}
    std::ifstream f(argv[5],std::ios::binary);
    std::vector<float> fixture_pcm;float value;
    while(f.read(reinterpret_cast<char*>(&value),sizeof(value)))fixture_pcm.push_back(value);
    if(fixture_pcm.size()<rate)return 8;
    uint64_t timestamp=os_gettime_ns();uint64_t sent=0;uint32_t n=rate/100;
    auto wall=std::chrono::steady_clock::now();
    AudioDispatchTiming timing;
    auto stream=[&](Stats& stats,bool tone,int rounds){
        obs_source_add_audio_capture_callback(source,capture,&stats);
        for(int k=0;k<rounds;++k){
            std::array<float,480> l{},rr{};
            for(size_t i=0;i<n;++i){l[i]=tone?fixture_pcm[(sent+i)%fixture_pcm.size()]:0;rr[i]=l[i]*.5f;}
            obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(rr.data());
            a.frames=n;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=rate;
            a.timestamp=timestamp+sent*1000000000ULL/rate;
            timing.measure(uint64_t(n)*1000000000ULL/rate,[&]{obs_source_output_audio(source,&a);});sent+=n;
            std::this_thread::sleep_until(wall+std::chrono::nanoseconds(sent*1000000000ULL/rate));
        }
        obs_source_remove_audio_capture_callback(source,capture,&stats);
    };
    // Exact dry sample alignment: injected marker through the actual libobs filter.
    Stats marker(rate*2);obs_source_add_audio_capture_callback(source,capture,&marker);
    for(int k=0;k<100;++k){std::array<float,480> l{},rr{};if(k==0){l[17]=.7f;rr[17]=-.35f;}
        obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(rr.data());a.frames=n;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=rate;a.timestamp=timestamp+sent*1000000000ULL/rate;
        timing.measure(uint64_t(n)*1000000000ULL/rate,[&]{obs_source_output_audio(source,&a);});sent+=n;std::this_thread::sleep_until(wall+std::chrono::nanoseconds(sent*1000000000ULL/rate));}
    obs_source_remove_audio_capture_callback(source,capture,&marker);
    size_t peak=0;for(size_t i=1;i<marker.count;++i)if(std::abs(marker.l[i])>std::abs(marker.l[peak]))peak=i;
    bool alignment=marker.count==rate&&!marker.invalid&&peak==17+rate*450/1000&&std::abs(marker.l[peak]-.7f)<1e-6&&std::abs(marker.r[peak]+.35f)<1e-6;
    printf("RVC_STREAM_DRY_DELAY rate=%u samples=%zu expected=%u pass=%d\n",rate,peak>=17?peak-17:0,rate*450/1000,alignment);
    obs_data_set_double(d,"mix",1);obs_source_update(filter,d);
    Stats wet(rate*8),dry(rate*4);stream(wet,true,600);
    auto retry_count=[&]{
        calldata_t rd{};proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_recovery_v1",&rd);
        auto retries=calldata_int(&rd,"automatic_retries");calldata_free(&rd);return retries;
    };
    auto wet_tail=[&](const Stats& recovered){
        double diff=0,power=0;
        if(recovered.count<rate*2||recovered.invalid)return false;
        for(size_t i=recovered.count-rate*2;i<recovered.count;++i){
            diff+=std::pow(recovered.l[i]-recovered.r[i],2);power+=recovered.l[i]*recovered.l[i];
        }
        return diff<1e-6&&power>1;
    };
    auto finish=[&](bool ok,const char* tag){
        if(!missing)ok=ok&&alignment;
        calldata_t c{};if(proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_pipeline_faults_v1",&c))printf("RVC_PIPELINE_COUNTS input=%lld underruns=%lld overflow=%lld gaps=%lld last=%s\n",calldata_int(&c,"input_overflows"),calldata_int(&c,"wet_underruns"),calldata_int(&c,"wet_overflows"),calldata_int(&c,"timestamp_gaps"),calldata_string(&c,"last_fault"));calldata_free(&c);
        timing.report(tag);
        obs_source_filter_remove(source,filter);obs_source_release(filter);obs_data_release(d);
        obs_set_output_source(1,nullptr);obs_source_dec_active(source);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();
#ifdef SOUND_RT_PROBE
        ok=rt_probe::report(100,{9})&&ok;
#endif
        return ok?0:1;
    };
    if(std::getenv("SOUND_RVC_LIBRARY_TEST")){
        // Must use private libobs config, never the user's preferences.
        namespace fs=std::filesystem;
        const char* configroot=std::getenv("SOUND_RVC_TEST_CONFIG");
        if(!configroot||!fs::path(configroot).is_absolute())return finish(false,"library-config");
        char* raw=obs_module_get_config_path(module,"preferences.ini");
        fs::path pref(raw?raw:"");bfree(raw);
        if(pref.empty()||pref.lexically_normal().string().rfind(fs::path(configroot).lexically_normal().string()+"/",0)!=0)return finish(false,"library-config");
        fs::create_directories(pref.parent_path());
        config_t*cfg=nullptr;
        if(config_open(&cfg,pref.c_str(),CONFIG_OPEN_ALWAYS)!=CONFIG_SUCCESS)return finish(false,"library-config");
        config_set_string(cfg,"General","unrelated_test","preserve");
        if(config_save(cfg)!=CONFIG_SUCCESS){config_close(cfg);return finish(false,"library-config");}config_close(cfg);
        auto generation=[&]{calldata_t c{};proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_retrieval_v1",&c);auto g=calldata_int(&c,"worker_generation");calldata_free(&c);return g;};
        auto setting=[&](const char* key){auto*s=obs_source_get_settings(filter);std::string v=obs_data_get_string(s,key);obs_data_release(s);return v;};
        auto put=[&](const char*key,const std::string&v){auto*s=obs_source_get_settings(filter);obs_data_set_string(s,key,v.c_str());obs_source_update(filter,s);obs_data_release(s);};
        auto click=[&](const char*key){auto*p=obs_source_properties(filter);auto*g=obs_properties_get(p,"voice_library");auto* b=g?obs_properties_get(obs_property_group_content(g),key):nullptr;bool ok=b&&obs_property_enabled(b);if(ok)obs_property_button_clicked(b,filter);obs_properties_destroy(p);return ok;};
        auto choices=[&](const char*key,const std::string&target){auto*p=obs_source_properties(filter);auto*g=obs_properties_get(p,"voice_library");auto*l=g?obs_properties_get(obs_property_group_content(g),key):nullptr;size_t count=l?obs_property_list_item_count(l):0;bool found=false;for(size_t i=0;i<count;++i){auto*v=obs_property_list_item_string(l,i);if(v&&v==target)found=true;}obs_properties_destroy(p);return std::pair<size_t,bool>{count,found};};
        auto value=[](const char*key){auto*v=std::getenv(key);return std::string(v?v:"");};
        const auto before=generation();
        for(auto pair:std::initializer_list<std::pair<const char*,const char*>>{
            {"library_raw","RVC_LIBRARY_RAW"},{"library_prepared","RVC_LIBRARY_PREPARED"},
            {"library_rmvpe_worker","RVC_LIBRARY_RMVPE"},{"library_fcpe_worker","RVC_LIBRARY_FCPE"},
            {"import_retrieval_worker","RVC_LIBRARY_RETRIEVAL"},{"import_python","RVC_LIBRARY_PYTHON"},
            {"import_shared","RVC_LIBRARY_SHARED"},{"import_template_40","RVC_LIBRARY_TEMPLATE"},
            {"import_template_32","RVC_LIBRARY_TEMPLATE32"},{"import_template_48","RVC_LIBRARY_TEMPLATE48"},{"import_fcpe","RVC_LIBRARY_FCPE_MODEL"}})put(pair.first,value(pair.second));
        put("import_pitch","fcpe");
        bool saved=click("library_save");
        put("library_raw","/not-the-saved-root");
        bool loaded=click("library_load")&&setting("library_raw")==value("RVC_LIBRARY_RAW");
        // New source defaults carry shared paths but not the active voice or selected checkpoint.
        auto* defs=obs_get_source_defaults("lll.sound.stts_rvc_streaming_filter");
        bool inherited=defs&&std::string(obs_data_get_string(defs,"library_raw"))==value("RVC_LIBRARY_RAW")&&std::string(obs_data_get_string(defs,"import_python"))==value("RVC_LIBRARY_PYTHON")&&std::string(obs_data_get_string(defs,"model")).empty()&&std::string(obs_data_get_string(defs,"import_checkpoint")).empty();
        obs_data_release(defs);
        bool unrelated=false;if(config_open(&cfg,pref.c_str(),CONFIG_OPEN_EXISTING)==CONFIG_SUCCESS){auto*v=config_get_string(cfg,"General","unrelated_test");unrelated=v&&std::string(v)=="preserve";config_close(cfg);}
        const auto checkpoint=value("RVC_LIBRARY_CHECKPOINT"),package=value("RVC_LIBRARY_PACKAGE");
        if(std::getenv("SOUND_RVC_LIBRARY_VARIANT_TEST"))put("library_qualification_root",value("RVC_LIBRARY_QUALIFICATION_ROOT"));
        bool started=click("library_scan");
        auto raw_choices=choices("library_checkpoint",checkpoint),pack_choices=choices("library_package",package);
        Stats during(rate*2);bool continuous=true;
        for(int i=0;i<35&&(!raw_choices.second||!pack_choices.second);++i){during.count=0;during.invalid=false;stream(during,true,200);continuous&=wet_tail(during)&&snapshot(filter).status=="ready"&&generation()==before&&retry_count()==0;raw_choices=choices("library_checkpoint",checkpoint);pack_choices=choices("library_package",package);}
        put("library_checkpoint",checkpoint);
        bool filled=click("library_fill")&&setting("import_checkpoint")==checkpoint&&setting("import_index")==value("RVC_LIBRARY_INDEX")&&setting("import_worker")==value("RVC_LIBRARY_FCPE")&&fs::path(setting("import_output")).parent_path()==fs::path(value("RVC_LIBRARY_PREPARED"))&&generation()==before&&setting("model")==argv[4];
        put("library_package",package);
        if(std::getenv("SOUND_RVC_LIBRARY_VARIANT_TEST")){
            auto label=[&](const char* key){auto*p=obs_source_properties(filter);auto*g=obs_properties_get(p,"voice_library");auto*b=g?obs_properties_get(obs_property_group_content(g),key):nullptr;std::string text=b?obs_property_description(b):"";obs_properties_destroy(p);return text;};
            auto verify=[&]{
                if(!click("library_verify"))return false;
                for(int i=0;i<30;++i){
                    calldata_t c{};proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_library_checks_v1",&c);
                    std::string state=calldata_string(&c,"package");calldata_free(&c);
                    if(state!="running")return state=="ready";
                    Stats chunk(rate*2);stream(chunk,true,200);
                    continuous&=wet_tail(chunk)&&snapshot(filter).status=="ready"&&generation()==before&&retry_count()==0;
                }return false;
            };
            auto optimized=value("RVC_LIBRARY_VARIANT");
            auto summary=label("library_selection_info");
            bool labeled=summary.find("no precision report")!=std::string::npos&&summary.find("Matching report metadata: 1")!=std::string::npos&&summary.find("Related:")!=std::string::npos;
            bool verified_original=verify();
            bool picked=click("library_variant")&&setting("library_package")==optimized&&setting("model")==argv[4]&&generation()==before;
            bool variant_label=label("library_selection_info").find("mixed metadata")!=std::string::npos;
            bool stale=click("library_use")&&setting("model")==argv[4]&&generation()==before;
            bool verified_variant=verify();
            bool selected=click("library_use")&&setting("model")==optimized;
            Stats after(rate*15);stream(after,true,1200);
            bool active=generation()==before+1&&wet_tail(after)&&snapshot(filter).status=="ready"&&retry_count()==0;
            calldata_t faults{};bool clean=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_pipeline_faults_v1",&faults);
            for(auto key:{"input_overflows","wet_underruns","wet_overflows","timestamp_gaps"})clean&=calldata_int(&faults,key)==0;
            calldata_free(&faults);
            bool ok=labeled&&verified_original&&picked&&variant_label&&stale&&verified_variant&&selected&&active&&continuous&&clean;
            printf("RVC_LIBRARY_VARIANT labels=%d original_verified=%d selected_for_review=%d variant_label=%d stale_rejected=%d variant_verified=%d active=%d continuous=%d pass=%d\n",labeled,verified_original,picked,variant_label,stale,verified_variant,active,continuous,ok);
            return finish(ok,"rvc-library-variant");
        }
        if(std::getenv("SOUND_RVC_LIBRARY_QUALIFY_TEST")){
            put("library_qualification_root",value("RVC_LIBRARY_QUALIFICATION_ROOT"));
            put("library_qualification_modules",value("RVC_LIBRARY_QUALIFICATION_MODULES"));
            auto status=[&]{calldata_t c{};bool ok=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_qualification_v1",&c);std::string v=ok?calldata_string(&c,"status"):"missing";if(v=="error")printf("QUALIFY_ERROR %s\n",calldata_string(&c,"detail"));calldata_free(&c);return v;};
            bool began=click("library_qualify");
            bool duplicate=!click("library_qualify");
            for(int i=0;i<45&&status()=="running";++i){Stats chunk(rate*2);stream(chunk,true,200);continuous&=wet_tail(chunk)&&snapshot(filter).status=="ready"&&generation()==before&&retry_count()==0;}
            const bool qualified=status()=="ready";
            auto report=fs::path(value("RVC_LIBRARY_QUALIFICATION_ROOT"))/value("RVC_LIBRARY_QUALIFICATION_NAME")/"report.json";
            bool published=fs::is_regular_file(report)&&fs::is_regular_file(report.parent_path()/"candidate-unseeded.onnx");
            bool untouched=setting("model")==argv[4]&&setting("helper")==argv[3]&&generation()==before;
            bool ok=began&&duplicate&&qualified&&published&&untouched&&continuous;
            printf("RVC_LIBRARY_QUALIFY began=%d duplicate=%d qualified=%d published=%d untouched=%d continuous=%d pass=%d\n",began,duplicate,qualified,published,untouched,continuous,ok);
            return finish(ok,"rvc-library-qualify");
        }
        if(std::getenv("SOUND_RVC_LIBRARY_PRECISION_TEST")){
            const auto dest=value("RVC_LIBRARY_PRECISION_OUTPUT");
            put("library_qualification_root",value("RVC_LIBRARY_QUALIFICATION_ROOT"));
            put("library_precision_output",dest);
            put("library_precision_report","");
            auto status=[&]{calldata_t c{};bool ok=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_import_v1",&c);std::string v=ok?calldata_string(&c,"status"):"missing";calldata_free(&c);return v;};
            auto wait=[&]{for(int i=0;i<30&&status()=="running";++i){Stats chunk(rate*2);stream(chunk,true,200);continuous&=wet_tail(chunk)&&snapshot(filter).status=="ready"&&generation()==before&&retry_count()==0;}return status();};
            bool started=click("library_precision");
            bool prepared=wait()=="ready"&&generation()==before&&setting("model")==argv[4]&&fs::is_regular_file(fs::path(dest)/"decoder-precision.json");
            auto use=[&]{auto*p=obs_source_properties(filter);auto*g=obs_properties_get(p,"voice_import");auto*b=g?obs_properties_get(obs_property_group_content(g),"import_use"):nullptr;bool ok=b&&obs_property_enabled(b);if(ok)obs_property_button_clicked(b,filter);obs_properties_destroy(p);return ok;};
            bool used=use();
            Stats after(rate*15);stream(after,true,1200);
            auto* current=obs_source_get_settings(filter);
            bool active=setting("model")==dest&&obs_data_get_bool(current,"retrieval_controls")&&generation()==before+1&&wet_tail(after)&&snapshot(filter).status=="ready"&&retry_count()==0;
            obs_data_release(current);
            bool collision=click("library_precision");
            for(int i=0;i<20&&status()=="running";++i){Stats chunk(rate*2);stream(chunk,true,200);}
            bool rejected=collision&&status()=="error"&&!use()&&setting("model")==dest&&generation()==before+1;
            calldata_t faults{};bool clean=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_pipeline_faults_v1",&faults);
            for(const char*key:{"input_overflows","wet_underruns","wet_overflows","timestamp_gaps"})clean&=calldata_int(&faults,key)==0;
            calldata_free(&faults);
            bool ok=started&&prepared&&continuous&&used&&active&&rejected&&clean;
            printf("RVC_LIBRARY_PRECISION prepared=%d continuous=%d used=%d active=%d collision_rejected=%d generation=%lld/%lld pass=%d\n",prepared,continuous,used,active,rejected,before,generation(),ok);
            return finish(ok,"rvc-library-precision");
        }
        put("library_prepared","/stale-root");
        bool stale=click("library_use")&&setting("model")==argv[4]&&generation()==before;
        put("library_prepared",value("RVC_LIBRARY_PREPARED"));
        const auto target=value("RVC_LIBRARY_TARGET_PITCH");
        const char* target_key=target=="rmvpe"?"library_rmvpe_worker":target=="fcpe"?"library_fcpe_worker":"import_retrieval_worker";
        const auto expected_helper=value(target=="rmvpe"?"RVC_LIBRARY_RMVPE":target=="fcpe"?"RVC_LIBRARY_FCPE":"RVC_LIBRARY_RETRIEVAL");
        put(target_key,"");
        bool missing_helper=click("library_use")&&setting("model")==argv[4]&&generation()==before;
        put(target_key,expected_helper);
        auto check_status=[&](const char* key){
            calldata_t c{};bool called=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_library_checks_v1",&c);
            auto*v=called?calldata_string(&c,key):nullptr;std::string result=v?v:"missing";calldata_free(&c);return result;
        };
        auto await_check=[&](const char*key){
            Stats progress(rate*2);
            for(int i=0;i<30&&check_status(key)=="running";++i){
                progress.count=0;progress.invalid=false;stream(progress,true,200);
                continuous&=wet_tail(progress)&&snapshot(filter).status=="ready"&&generation()==before&&retry_count()==0;
            }
            return check_status(key);
        };
        bool unverified=click("library_use")&&setting("model")==argv[4]&&generation()==before;
        put("import_fcpe","/missing-fcpe-graph");
        bool setup_bad=click("library_setup_check")&&await_check("setup")=="error";
        put("import_fcpe",value("RVC_LIBRARY_FCPE_MODEL"));
        bool setup_good=click("library_setup_check")&&await_check("setup")=="ready";
        // Wrong helper must fail its native offline package gate, not tear down the live voice.
        put(target_key,value(target=="rmvpe"?"RVC_LIBRARY_FCPE":"RVC_LIBRARY_RMVPE"));
        bool mismatch=click("library_verify")&&await_check("package")=="error"&&click("library_use")&&setting("model")==argv[4]&&generation()==before;
        put(target_key,expected_helper);
        bool verified=click("library_verify")&&await_check("package")=="ready"&&generation()==before;
        put(target_key,value(target=="rmvpe"?"RVC_LIBRARY_FCPE":"RVC_LIBRARY_RMVPE"));
        bool stale_check=click("library_use")&&setting("model")==argv[4]&&generation()==before;
        put(target_key,expected_helper);
        printf("RVC_PREFLIGHT unverified_rejected=%d setup_bad=%d setup_good=%d wrong_helper_rejected=%d verified=%d stale_check_rejected=%d\n",unverified,setup_bad,setup_good,mismatch,verified,stale_check);
        bool selected=click("library_use")&&setting("model")==package&&setting("helper")==expected_helper;
        auto* current=obs_source_get_settings(filter);
        selected&=obs_data_get_bool(current,"retrieval_controls")== (target!="rmvpe"&&target!="fcpe");
        obs_data_release(current);
        Stats after(rate*15);stream(after,true,1200);
        bool active=generation()==before+1&&snapshot(filter).status=="ready"&&wet_tail(after)&&retry_count()==0;
        calldata_t faults{};
        bool clean=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_pipeline_faults_v1",&faults);
        for(const char*key:{"input_overflows","wet_underruns","wet_overflows","timestamp_gaps"})clean&=calldata_int(&faults,key)==0;
        calldata_free(&faults);
        bool ok=saved&&loaded&&inherited&&unrelated&&started&&raw_choices.second&&pack_choices.second&&continuous&&filled&&stale&&missing_helper&&unverified&&setup_bad&&setup_good&&mismatch&&verified&&stale_check&&selected&&active&&clean;
        printf("RVC_OBS_LIBRARY saved=%d loaded=%d inherited=%d unrelated=%d scanned=%d raw=%zu prepared=%zu continuous=%d filled=%d stale_rejected=%d missing_helper_rejected=%d selected=%d active=%d generation=%lld/%lld pass=%d\n",saved,loaded,inherited,unrelated,started,raw_choices.first,pack_choices.first,continuous,filled,stale,missing_helper,selected,active,before,generation(),ok);
        return finish(ok,"rvc-library");
    }
    if(import_test){
        auto import_status=[&](){
            calldata_t c{};bool ok=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_import_v1",&c);
            std::string status=ok?calldata_string(&c,"status"):"missing";calldata_free(&c);return status;
        };
        auto generation=[&](){
            calldata_t c{};proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_retrieval_v1",&c);
            auto g=calldata_int(&c,"worker_generation");calldata_free(&c);return g;
        };
        auto click=[&](const char*key){
            auto*p=obs_source_properties(filter);auto* group=obs_properties_get(p,"voice_import");
            auto* children=group?obs_property_group_content(group):nullptr;
            auto* button=children?obs_properties_get(children,key):nullptr;
            bool ok=button&&obs_property_enabled(button);
            if(ok)obs_property_button_clicked(button,filter);
            obs_properties_destroy(p);return ok;
        };
        auto selected=[&](const char*key){
            auto* settings=obs_source_get_settings(filter);
            std::string value=obs_data_get_string(settings,key);obs_data_release(settings);return value;
        };
        const auto before=generation();const auto initial=snapshot(filter);
        bool backend_ok=true;
        if(std::getenv("RVC_IMPORT_BACKEND")){
            auto*p=obs_source_properties(filter);auto*g=obs_properties_get(p,"voice_import");
            auto*l=g?obs_properties_get(obs_property_group_content(g),"import_backend"):nullptr;
            bool native=false,torch=false;
            for(size_t i=0;l&&i<obs_property_list_item_count(l);++i){
                std::string_view v=obs_property_list_item_string(l,i);native|=v=="native";torch|=v=="torch";
            }
            obs_properties_destroy(p);
            auto*d=obs_source_get_settings(filter);obs_data_set_string(d,"import_backend","unknown");obs_source_update(filter,d);obs_data_release(d);
            bool rejected=click("import_start")&&import_status()=="error"&&generation()==before;
            d=obs_source_get_settings(filter);obs_data_set_string(d,"import_backend",std::getenv("RVC_IMPORT_BACKEND"));obs_source_update(filter,d);obs_data_release(d);
            p=obs_source_properties(filter);g=obs_properties_get(p,"voice_library");
            auto*check=g?obs_properties_get(obs_property_group_content(g),"library_setup_check"):nullptr;
            bool checked=check&&obs_property_enabled(check);if(checked)obs_property_button_clicked(check,filter);obs_properties_destroy(p);
            auto status=[&]{calldata_t c{};proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_library_checks_v1",&c);std::string v=calldata_string(&c,"setup");calldata_free(&c);return v;};
            bool continuous=true;
            for(int i=0;i<30&&status()=="running";++i){Stats chunk(rate*2);stream(chunk,true,200);continuous&=wet_tail(chunk)&&generation()==before&&retry_count()==0;}
            backend_ok=native&&torch&&rejected&&checked&&status()=="ready"&&continuous;
            printf("RVC_OBS_IMPORT_BACKEND native=%d torch=%d invalid_rejected=%d setup=%s continuous=%d pass=%d\n",native,torch,rejected,status().c_str(),continuous,backend_ok);
        }
        const bool start=click("import_start");
        const bool running=import_status()=="running";
        const bool duplicate_disabled=!click("import_start");
        Stats during(rate*30);stream(during,true,1200);
        bool waiting_continuity=true;
        for(int i=0;i<24&&import_status()=="running";++i){
            Stats extra(rate*4);stream(extra,true,200);
            waiting_continuity&=generation()==before&&snapshot(filter).status=="ready"&&wet_tail(extra)&&retry_count()==0;
        }
        const auto prepared=import_status();
        const auto* precision=std::getenv("RVC_IMPORT_PRECISION_REPORT");
        bool precision_ok=!precision||!*precision||std::filesystem::is_regular_file(std::filesystem::path(std::getenv("RVC_IMPORT_OUTPUT"))/"decoder-precision.json");
        bool preserved=waiting_continuity&&generation()==before&&selected("model")==argv[4]&&selected("helper")==argv[3]&&snapshot(filter).status=="ready"&&wet_tail(during)&&retry_count()==0;
        bool used=click("import_use");
        Stats after(rate*20);stream(after,true,1200);
        const auto activated=snapshot(filter);const auto next=generation();
        bool newvoice=next==before+1&&activated.status=="ready"&&selected("model")==std::getenv("RVC_IMPORT_OUTPUT")&&selected("helper")==((std::getenv("RVC_IMPORT_INDEX")&&*std::getenv("RVC_IMPORT_INDEX"))?std::getenv("RVC_IMPORT_RETRIEVAL_WORKER"):std::getenv("RVC_IMPORT_WORKER"))&&wet_tail(after)&&retry_count()==0;
        bool repeat=click("import_start");
        Stats failed(rate*6);stream(failed,true,400);
        bool failure=import_status()=="error"&&!click("import_use")&&generation()==next&&wet_tail(failed)&&snapshot(filter).status=="ready"&&selected("model")==std::getenv("RVC_IMPORT_OUTPUT")&&retry_count()==0;
        bool cancelled=true;
        if(std::getenv("SOUND_RVC_IMPORT_CANCEL_TEST")){
            const std::string dest=std::string(std::getenv("RVC_IMPORT_OUTPUT"))+"-cancelled";
            auto* current=obs_source_get_settings(filter);
            obs_data_set_string(current,"import_output",dest.c_str());obs_source_update(filter,current);obs_data_release(current);
            bool began=click("import_start");
            Stats partial(rate*2);stream(partial,true,50);
            bool stopped=click("import_cancel");
            Stats resumed(rate*6);stream(resumed,true,400);
            cancelled=began&&stopped&&import_status()=="cancelled"&&!std::filesystem::exists(dest)&&!click("import_use")&&generation()==next&&wet_tail(resumed)&&snapshot(filter).status=="ready"&&retry_count()==0;
            printf("RVC_OBS_IMPORT_CANCEL began=%d stopped=%d status=%s published=%d pass=%d\n",began,stopped,import_status().c_str(),std::filesystem::exists(dest),cancelled);
        }
        calldata_t faults{};
        bool clean=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_pipeline_faults_v1",&faults);
        for(const char*key:{"input_overflows","wet_underruns","wet_overflows","timestamp_gaps"})clean&=calldata_int(&faults,key)==0;
        calldata_free(&faults);
        bool ok=backend_ok&&initial.status=="ready"&&wet_tail(wet)&&start&&running&&duplicate_disabled&&prepared=="ready"&&precision_ok&&preserved&&used&&newvoice&&repeat&&failure&&cancelled&&clean;
        printf("RVC_OBS_IMPORT started=%d running=%d duplicate_disabled=%d prepared=%s preserved=%d applied=%d new_ready=%d failed_preserved=%d generation=%lld/%lld pass=%d\n",start,running,duplicate_disabled,prepared.c_str(),preserved,used,newvoice,failure,before,next,ok);
        return finish(ok,"rvc-obs-import");
    }
    if(controls_test){
        struct Controls{bool enabled;long long desired,applied,generation;};
        auto controls=[&]{
            calldata_t c{};
            bool ok=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_retrieval_v1",&c);
            Controls v{ok&&calldata_bool(&c,"enabled"),calldata_int(&c,"desired"),calldata_int(&c,"applied"),calldata_int(&c,"worker_generation")};
            calldata_free(&c);return v;
        };
        auto marker_tail=[&](const Stats&a,float target){
            if(a.invalid||a.count<rate*2)return false;
            for(size_t i=a.count-rate;i<a.count;++i)if(std::abs(a.l[i]-target)>.001f||std::abs(a.r[i]-target)>.001f)return false;
            return true;
        };
        const bool fixture_mode=std::getenv("SOUND_RVC_CONTROLS_FIXTURE")!=nullptr;
        const auto before=controls();const auto initial=snapshot(filter);
        bool old=fixture_mode?marker_tail(wet,.1f):wet_tail(wet);
        obs_data_set_double(d,"retrieval_strength",.8);obs_data_set_double(d,"retrieval_protection",1);obs_source_update(filter,d);
        const auto changed=controls();
        Stats after(rate*5);stream(after,true,400);
        const auto applied=controls();
        obs_data_set_double(d,"retrieval_strength",0);obs_data_set_double(d,"retrieval_protection",0);obs_source_update(filter,d);
        Stats bypass(rate*5);stream(bypass,true,400);
        const auto end=controls();const auto last=snapshot(filter);
        bool fresh=fixture_mode?marker_tail(after,.26f):wet_tail(after);
        bool zero=fixture_mode?marker_tail(bypass,0.f):wet_tail(bypass);
        bool ok=before.enabled&&before.applied==5050&&before.generation>0&&changed.desired==8180&&applied.applied==8180&&end.desired==0&&end.applied==0&&before.generation==changed.generation&&before.generation==applied.generation&&before.generation==end.generation&&initial.status=="ready"&&last.status=="ready"&&last.hops>initial.hops+30&&retry_count()==0&&old&&fresh&&zero;
        printf("RVC_LIVE_CONTROLS initial=%lld desired=%lld applied=%lld bypass=%lld generation=%lld/%lld old=%d fresh=%d zero=%d retries=%lld pass=%d\n",before.applied,changed.desired,applied.applied,end.applied,before.generation,end.generation,old,fresh,zero,retry_count(),ok);
        return finish(ok,"rvc-live-controls");
    }
    if(std::getenv("SOUND_RVC_PRESSURE_TEST")){
        calldata_t c{};bool called=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_pressure_v1",&c);
        const auto events=calldata_int(&c,"events"),releases=calldata_int(&c,"releases");
        const bool published=calldata_bool(&c,"published");calldata_free(&c);
        const bool enabled=std::getenv("LLL_GPU_ADAPTIVE_CADENCE")&&std::string(std::getenv("LLL_GPU_ADAPTIVE_CADENCE"))=="1";
        bool ok=called&&events==(enabled?1:0)&&releases==events&&!published&&retry_count()==0&&snapshot(filter).status=="ready"&&wet_tail(wet);
        printf("RVC_PRESSURE enabled=%d events=%lld releases=%lld published=%d pass=%d\n",enabled,events,releases,published,ok);
        return finish(ok,"rvc-pressure");
    }
    if(std::getenv("SOUND_RVC_LATE_TEST")){
        auto generation=[&]{calldata_t c{};proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_retrieval_v1",&c);auto g=calldata_int(&c,"worker_generation");calldata_free(&c);return g;};
        Stats recovered(rate*8);stream(recovered,true,700);
        calldata_t c{};bool clean=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_pipeline_faults_v1",&c);
        auto under=calldata_int(&c,"wet_underruns");
        for(auto key:{"input_overflows","wet_overflows","timestamp_gaps"})clean&=calldata_int(&c,key)==0;
        calldata_free(&c);
        calldata_t q{};bool called=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_resident_recovery_v1",&q);
        auto resets=calldata_int(&q,"resident_resets");calldata_free(&q);
        bool marker=recovered.count>=rate&&!recovered.invalid;
        if(marker)for(size_t i=recovered.count-rate;i<recovered.count;++i)marker&=std::abs(recovered.l[i]+.2f)<.001f&&std::abs(recovered.r[i]+.2f)<.001f;
        const bool repeat=std::getenv("SOUND_RVC_LATE_REPEAT")!=nullptr;
        const bool native=std::getenv("SOUND_RVC_LATE_NATIVE")!=nullptr;
        if(native)marker=wet_tail(recovered);
        const bool timeout=std::getenv("SOUND_RVC_LATE_TIMEOUT")!=nullptr;
        bool ok=clean&&called&&(timeout?
            generation()==4&&under==4&&resets==0&&retry_count()==3&&snapshot(filter).status=="error":
            generation()==1&&(repeat?
            under==4&&resets==3&&retry_count()==3&&snapshot(filter).status=="error":
            under==1&&resets==1&&retry_count()==1&&marker&&snapshot(filter).status=="ready"));
        printf("RVC_LATE_RECOVERY underruns=%lld resets=%lld retries=%lld generation=%lld marker=%d pass=%d\n",under,resets,retry_count(),generation(),marker,ok);
        return finish(ok,"rvc-late");
    }
    if(const char* target=std::getenv("SOUND_RVC_RESTORE_TARGET")){
        auto generation=[&]{calldata_t c{};proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_retrieval_v1",&c);auto g=calldata_int(&c,"worker_generation");calldata_free(&c);return g;};
        auto available=[&]{
            calldata_t c{};bool ok=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_restore_v1",&c);
            bool v=ok&&calldata_bool(&c,"available")&&std::string(calldata_string(&c,"model"))==argv[4]&&std::string(calldata_string(&c,"helper"))==argv[3];
            calldata_free(&c);return v;
        };
        auto click=[&]{
            auto*p=obs_source_properties(filter);auto*b=obs_properties_get(p,"restore_voice");
            bool enabled=b&&obs_property_enabled(b);if(enabled)obs_property_button_clicked(b,filter);obs_properties_destroy(p);return enabled;
        };
        auto settings_match=[&]{
            auto*cfg=obs_source_get_settings(filter);bool ok=std::string(obs_data_get_string(cfg,"model"))==argv[4]&&std::string(obs_data_get_string(cfg,"helper"))==argv[3]&&obs_data_get_int(cfg,"pitch")==2&&obs_data_get_double(cfg,"mix")==1&&obs_data_get_bool(cfg,"retrieval_controls")==restore_indexed;
            obs_data_release(cfg);return ok;
        };
        auto fault=[&]{calldata_t c{};proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_fault_v1",&c);auto*p=calldata_string(&c,"code");std::string result=p?p:"";calldata_free(&c);return result;};
        auto before=generation();bool initial=wet_tail(wet)&&!available()&&!click();
        obs_data_set_string(d,"model",target);
        if(auto*h=std::getenv("SOUND_RVC_RESTORE_HELPER"))obs_data_set_string(d,"helper",h);
        obs_data_set_bool(d,"retrieval_controls",false);obs_data_set_int(d,"pitch",2);obs_source_update(filter,d);
        Stats failed(rate*12);stream(failed,true,500);
        const auto fail_status=snapshot(filter).status;
        const auto code=fault();
        const char* expected=std::getenv("SOUND_RVC_RESTORE_FAULT");
        bool pending=std::getenv("SOUND_RVC_RESTORE_PENDING")!=nullptr;
        bool rejected=(pending?(fail_status=="loading"||fail_status=="waiting_gpu"):(fail_status=="error"&&expected&&code==expected))&&generation()==before&&available()&&retry_count()==0;
        bool restored=click()&&settings_match();
        Stats recovered(rate*20);stream(recovered,true,1200);
        bool ready=snapshot(filter).status=="ready"&&generation()==before+1&&wet_tail(recovered)&&settings_match()&&!available()&&!click()&&retry_count()==0;
        if(std::getenv("SOUND_RVC_RESTORE_MARKER")&&recovered.count>=rate){
            for(size_t i=recovered.count-rate;i<recovered.count;++i)ready&=std::abs(recovered.l[i]-.1f)<.001f&&std::abs(recovered.r[i]-.1f)<.001f;
        }
        calldata_t c{};bool clean=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_pipeline_faults_v1",&c);
        for(auto key:{"input_overflows","wet_underruns","wet_overflows","timestamp_gaps"})clean&=calldata_int(&c,key)==0;
        calldata_free(&c);
                bool dry_ok=!failed.invalid&&failed.count>=rate*2&&rms(failed,rate,true)>.005;
        bool ok=initial&&rejected&&restored&&ready&&clean&&dry_ok;
        printf("RVC_RESTORE initial=%d failure=%s fault=%s rejected=%d restored=%d ready=%d generation=%lld/%lld clean=%d dry=%d pass=%d\n",initial,fail_status.c_str(),code.c_str(),rejected,restored,ready,before,generation(),clean,dry_ok,ok);
        return finish(ok,"rvc-restore");
    }
    if(const char* next=std::getenv("SOUND_RVC_FIXTURE_SWAP")){
        // Protocol fixture only: positive and negative markers unambiguously
        // identify the two generations, independent of stochastic synthesis.
        auto marker_tail=[&](const Stats& a,float expected){
            if(a.invalid||a.count<rate*2)return false;
            for(size_t i=a.count-rate;i<a.count;++i)
                if(std::abs(a.l[i]-expected)>.001f||std::abs(a.r[i]-expected)>.001f)return false;
            return true;
        };
        const auto before=snapshot(filter);
        const bool old=marker_tail(wet,.1f);
        obs_data_set_string(d,"model",next);obs_source_update(filter,d);
        const auto changed=snapshot(filter);
        Stats after(rate*6);stream(after,true,600);
        const auto final=snapshot(filter);
        bool fresh=marker_tail(after,-.2f);
        // Once the new marker appears in the latter half, none of the old
        // generation's marker may return. Dry input is deliberately distinct.
        bool stale=false;
        for(size_t i=rate*3;i<after.count;++i)
            if(std::abs(after.l[i]-.1f)<.001f&&std::abs(after.r[i]-.1f)<.001f)stale=true;
        bool ok=old&&before.status=="ready"&&final.status=="ready"&&final.hops>before.hops+10&&fresh&&!stale&&retry_count()==0;
        printf("RVC_STREAM_SWAP before=%s changed=%s after=%s old=%d new=%d stale=%d retries=%lld pass=%d\n",before.status.c_str(),changed.status.c_str(),final.status.c_str(),old,fresh,stale,retry_count(),ok);
        return finish(ok,"rvc-stream-swap");
    }
    if(const char* duration=std::getenv("SOUND_RVC_STRESS_SECONDS")){
        const int seconds=std::clamp(std::atoi(duration),5,60);
        const auto before=snapshot(filter);const bool initial=before.status=="ready"&&wet_tail(wet);
        printf("RVC_STRESS_READY initial=%d hops=%lld\n",initial,before.hops);fflush(stdout);
        Stats sustained(rate*2);bool uninterrupted=initial;
        for(int i=0;i<seconds;++i){sustained.count=0;sustained.invalid=false;stream(sustained,true,100);auto sample=snapshot(filter);uninterrupted&=sample.status=="ready"&&retry_count()==0;
            // After warm-up, every captured sample should be converted mono.
            double diff=0,power=0;for(size_t j=0;j<sustained.count;++j){diff+=std::pow(sustained.l[j]-sustained.r[j],2);power+=sustained.l[j]*sustained.l[j];}
            uninterrupted&=!sustained.invalid&&sustained.count>=rate*9/10&&diff<1e-6&&power>1;
            printf("RVC_STRESS_SAMPLE sec=%d status=%s hops=%lld ms=%.1f mono=%d\n",i+1,sample.status.c_str(),sample.hops,sample.ms,diff<1e-6);fflush(stdout);
        }
        const auto last=snapshot(filter);const bool ok=uninterrupted&&last.hops>=before.hops+seconds*100/15-2;
        printf("RVC_STRESS_TRACE_WINDOW begin=%lld end=%lld\n",before.hops,last.hops);
        printf("RVC_STRESS seconds=%d hops=%lld retries=%lld pass=%d\n",seconds,last.hops-before.hops,retry_count(),ok);return finish(ok,"rvc-stress");
    }
    if(std::getenv("SOUND_RVC_TIMESTAMP_GAP")){
        const auto before=snapshot(filter);
        // Advance both clocks; the next packet represents a genuine 200 ms
        // discontinuity, not faster-than-real-time dispatch or stale data.
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        timestamp+=200000000;wall+=std::chrono::milliseconds(200);
        Stats quiet(rate);stream(quiet,false,100);
        double peak=0;for(size_t i=0;i<std::min<size_t>(quiet.count,rate*450/1000);++i)peak=std::max(peak,double(std::max(std::abs(quiet.l[i]),std::abs(quiet.r[i]))));
        Stats resumed(rate*10);stream(resumed,true,1000);
        auto after=snapshot(filter);
        calldata_t c{};bool called=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_pipeline_faults_v1",&c);
        const char* last=calldata_string(&c,"last_fault");
        bool ok=called&&before.status=="ready"&&wet_tail(wet)&&quiet.count>=rate*9/10&&!quiet.invalid&&peak<1e-6&&after.status=="ready"&&wet_tail(resumed)&&retry_count()==1&&calldata_int(&c,"timestamp_gaps")==1&&calldata_int(&c,"wet_underruns")==0&&last&&std::string(last)=="timestamp_gap";
        printf("RVC_TIMESTAMP_GAP before=%s after=%s quiet_frames=%zu quiet_peak=%.8f retries=%lld gaps=%lld wet=%d last=%s pass=%d\n",before.status.c_str(),after.status.c_str(),quiet.count,peak,retry_count(),calldata_int(&c,"timestamp_gaps"),wet_tail(resumed),last?last:"unavailable",ok);
        calldata_free(&c);return finish(ok,"rvc-timestamp-gap");
    }
    if(expected_fault){
        calldata_t c{};bool called=proc_handler_call(obs_source_get_proc_handler(filter),"sound_rvc_streaming_fault_v1",&c);const char*code=calldata_string(&c,"code");
        bool ok=called&&code&&std::string(code)==expected_fault&&snapshot(filter).status=="error"&&snapshot(filter).hops==0&&rms(wet,rate,true)>.005;
        printf("RVC_STREAM_FAULT expected=%s actual=%s dry=%d pass=%d\n",expected_fault,code?code:"unavailable",rms(wet,rate,true)>.005,ok);calldata_free(&c);return finish(ok,"rvc-stream-fault");
    }
    if(explicit_test){
        const bool fallback=snapshot(filter).status=="error"&&rms(wet,rate,true)>.005;
        const bool accepted=recovery_fixture.repair(argv[3])&&explicit_recovery(filter);
        // Cold CUDA model startup is allowed up to 45 s. Continue paced
        // audio throughout startup, then separately qualify recovered wet output.
        Stats waiting(rate*2);
        for(int i=0;i<45&&(snapshot(filter).status=="loading"||snapshot(filter).status=="waiting_gpu");++i){waiting.count=0;stream(waiting,true,100);}
        const auto initialized=snapshot(filter);
        Stats recovered(rate*12);stream(recovered,true,1200);
        auto last=snapshot(filter);
        printf("RVC_EXPLICIT_INIT status=%s final=%s\n",initialized.status.c_str(),last.status.c_str());
        bool ok=picker&&fallback&&accepted&&initialized.status=="ready"&&last.status=="ready"&&last.hops>4&&wet_tail(recovered)&&retry_count()==0;
        printf("RVC_EXPLICIT_RECOVERY rate=%u dry=%d accepted=%d wet=%d hops=%lld automatic_retries=%lld last_ms=%.1f pass=%d\n",rate,fallback,accepted,wet_tail(recovered),last.hops,retry_count(),last.ms,ok);
        return finish(ok,"rvc-explicit");
    }
    if(std::getenv("SOUND_RVC_CRASH_RECOVER")){
        const auto before=snapshot(filter);
        bool killed=crash_owned_helper(argv[3]);
        Stats recovered(rate*20);stream(recovered,true,2000);
        auto last=snapshot(filter);
        bool ok=picker&&killed&&before.status=="ready"&&last.status=="ready"&&
            retry_count()==1&&last.hops>before.hops+4&&wet_tail(recovered);
        printf("RVC_CRASH_RECOVER killed=%d retries=%lld hops=%lld pass=%d\n",killed,(long long)retry_count(),last.hops,ok);
        return finish(ok,"rvc-crash");
    }
    obs_data_set_double(d,"mix",0);obs_source_update(filter,d);
    stream(dry,true,300);
    auto last=snapshot(filter);
    bool ok=picker&&!wet.invalid&&!dry.invalid&&wet.count>rate*5&&dry.count>rate*2;
    double wet_stereo=rms(wet,rate,true),dry_stereo=rms(dry,rate,true);
    // Ignore the initial 450 ms latency and 10 ms mix ramp.
    if(missing)ok=ok&&last.status=="error"&&last.hops==0&&wet_stereo>.005;
    else ok=ok&&last.status=="ready"&&last.hops>=50&&wet_tail(wet)&&dry_stereo>.005&&rms(wet,rate)>.005&&retry_count()==0;
    printf("RVC_OBS rate=%u status=%s hops=%lld last_ms=%.1f wet_rms=%.5f wet_stereo=%.5f dry_stereo=%.5f pass=%d\n",rate,last.status.c_str(),last.hops,last.ms,rms(wet,rate),wet_stereo,dry_stereo,ok);
    return finish(ok,"rvc-streaming");
}
