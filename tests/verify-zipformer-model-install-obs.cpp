#include <obs.h>
#include <obs-module.h>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <mutex>
#include <vector>
#include <cstdlib>
using namespace std::chrono_literals;
static std::mutex ui_mutex;
static std::vector<std::pair<obs_task_t,void*>> ui_tasks;
static void queue_ui(obs_task_t task,void* ptr,bool wait){
 if(wait)std::abort();
 std::lock_guard lock(ui_mutex);ui_tasks.emplace_back(task,ptr);
}
static void drain_ui(){
 std::vector<std::pair<obs_task_t,void*>> tasks;
 {std::lock_guard lock(ui_mutex);tasks.swap(ui_tasks);}
 for(auto& t:tasks)t.first(t.second);
}
static std::string status(obs_source_t* s) {
 auto* props=obs_source_properties(s);
 auto* p=props?obs_properties_get(props,"zipformer_model_install_status"):nullptr;
 std::string v=p?obs_property_description(p):"";
 if(props)obs_properties_destroy(props);
 return v;
}
static bool click(obs_source_t* s,const char* key){
 auto* p=obs_source_properties(s);auto* b=p?obs_properties_get(p,key):nullptr;
 bool ok=b&&obs_property_enabled(b)&&obs_property_button_clicked(b,s);
 if(p)obs_properties_destroy(p);return ok;
}
int main(int argc,char** argv){
 if(argc!=5||!obs_startup("en-US",argv[3],nullptr))return 2;
 obs_set_ui_task_handler(queue_ui);
 obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;
 obs_module_t* m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 auto* d=obs_data_create();obs_data_set_string(d,"backend","zipformer");obs_data_set_string(d,"zipformer_model_dir",argv[4]);
 auto* f=obs_source_create_private("lll.sound.stt_filter","Zipformer cached package fixture",d);obs_data_release(d);if(!f)return 5;
 bool started=click(f,"zipformer_install_model");std::string result;
 for(int i=0;started&&i<400;++i){drain_ui();result=status(f);if(result.find("Verified model ready")!=std::string::npos||result.find("Error:")!=std::string::npos)break;std::this_thread::sleep_for(25ms);}
 bool ready=result.find("Verified model ready")!=std::string::npos,applied=ready&&click(f,"zipformer_use_installed_model");
 auto* settings=obs_source_get_settings(f);bool path=std::string(obs_data_get_string(settings,"zipformer_model_dir"))==argv[4];obs_data_release(settings);
 bool ok=started&&ready&&applied&&path;
 std::printf("ZIPFORMER_INSTALL_CACHE started=%d ready=%d applied=%d path=%d pass=%d status=%s\n",started,ready,applied,path,ok,result.c_str());
 drain_ui();obs_source_release(f);obs_wait_for_destroy_queue();drain_ui();obs_shutdown();return ok?0:1;
}
