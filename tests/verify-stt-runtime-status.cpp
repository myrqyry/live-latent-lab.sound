#include <obs.h>
#include <obs-module.h>
#include <chrono>
#include <thread>
#include <cstdio>
#include <string>
using namespace std::chrono_literals;
static const char* name(void*){return "STT status fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static void queue_ui(obs_task_t task,void* ptr,bool){task(ptr);}
static std::string legacy_status(obs_source_t* f){
    calldata_t d{};std::string value;
    if(proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_read_v1",&d)){
        const char* raw=calldata_string(&d,"status");if(raw)value=raw;
    }
    calldata_free(&d);return value;
}
static std::string read(obs_source_t* f,const char* key="reason"){
    calldata_t d{};
    std::string value;
    if(proc_handler_call(obs_source_get_proc_handler(f),"sound_stt_runtime_v1",&d)){
        const char* raw=calldata_string(&d,key);if(raw)value=raw;
    }
    calldata_free(&d);return value;
}
static bool wait_reason(obs_source_t* f,const char* expected){
    for(int i=0;i<800;++i){
        if(read(f)==expected)return true;
        std::this_thread::sleep_for(25ms);
    }
    fprintf(stderr,"Expected %s, got %s\n",expected,read(f).c_str());return false;
}
int main(int argc,char** argv){
    if((argc!=4&&argc!=5)||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_set_ui_task_handler(queue_ui);
    obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 3;
    obs_module_t* m=nullptr;
    if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
    obs_source_info info{};info.id="stt_status_fixture";info.type=OBS_SOURCE_TYPE_INPUT;
    info.output_flags=OBS_SOURCE_AUDIO;info.get_name=name;info.create=create;info.destroy=destroy;
    obs_register_source(&info);
    auto* parent=obs_source_create("stt_status_fixture","Status input",nullptr,nullptr);
    auto* settings=obs_data_create();obs_data_set_string(settings,"whisper_device","cpu");
    auto* f=obs_source_create_private("lll.sound.stt_filter","Status filter",settings);
    bool ok=parent&&f;
    if(ok){
        ok=read(f)=="detached"&&ok;
        obs_source_filter_add(parent,f);
        auto* props=obs_source_properties(f);
        auto* label=props?obs_properties_get(props,"runtime_status"):nullptr;
        auto* refresh=props?obs_properties_get(props,"refresh_runtime_status"):nullptr;
        ok=label&&refresh&&ok;
        // Don't spend the full timeout on a module without the procedure.
        if(label&&refresh){
            auto check=[&](const char* reason,const char* message){
                bool passed=wait_reason(f,reason)&&obs_property_button_clicked(refresh,nullptr)&&
                    std::string(obs_property_description(label)).find(message)!=std::string::npos;
                printf("STT_STATUS reason=%s pass=%d\n",reason,passed);return passed;
            };
            ok=check("model_unset","Choose a local model")&&ok;
            auto set=[&](const char* path){
                obs_data_set_string(settings,"model_path",path);
                obs_source_update(f,settings);
            };
            set("/nonexistent/sound-stt-status-model.bin");
            ok=check("model_missing","not available")&&ok;
            set(argv[3]);
            if(argc==5){
                ok=check("runtime_missing","runtime library is not available")&&ok;
            }else{
                ok=check("ready","Ready")&&read(f,"device")=="CPU"&&ok;
                obs_source_set_enabled(f,false);
                ok=check("disabled","Disabled")&&ok;
                obs_source_set_enabled(f,true);
                ok=check("ready","Ready")&&ok;
                obs_source_set_enabled(f,false);
                for(int i=0;i<400&&legacy_status(f)!="off";++i)std::this_thread::sleep_for(25ms);
                ok=legacy_status(f)=="off"&&ok;
                obs_source_set_enabled(f,true);
                ok=check("ready","Ready")&&ok;
                set("");
                ok=check("model_unset","Choose a local model")&&ok;
            }
        }
        if(props)obs_properties_destroy(props);
        obs_source_filter_remove(parent,f);
        ok=read(f)=="detached"&&ok;
    }
    if(f)obs_source_release(f);if(parent)obs_source_release(parent);
    obs_data_release(settings);obs_shutdown();
    printf("STT_RUNTIME_STATUS_PASS=%d\n",ok);return ok?0:1;
}
