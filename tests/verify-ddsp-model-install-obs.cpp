#include <obs.h>
#include <obs-module.h>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
using namespace std::chrono_literals;
static std::string status(obs_source_t* s) {
 auto* props=obs_source_properties(s);
 auto* p=props?obs_properties_get(props,"model_install_status"):nullptr;
 std::string v=p?obs_property_description(p):"";
 if(props)obs_properties_destroy(props);
 return v;
}
static bool enabled(obs_source_t* s,const char* key) {
 auto* p=obs_source_properties(s);auto* b=p?obs_properties_get(p,key):nullptr;
 bool ok=b&&obs_property_enabled(b);
 if(p)obs_properties_destroy(p);return ok;
}
static bool click(obs_source_t* s,const char* key) {
 auto* p=obs_source_properties(s);auto* b=p?obs_properties_get(p,key):nullptr;
 bool ok=b&&obs_property_enabled(b)&&obs_property_button_clicked(b,s);
 if(p)obs_properties_destroy(p);return ok;
}
static bool check(obs_source_t* filter,const char* path,bool expect_ready){
 auto* data=obs_data_create();obs_data_set_string(data,"models",path);obs_source_update(filter,data);obs_data_release(data);
 if(!click(filter,"install_model"))return false;
 std::string result;
 for(int i=0;i<200;++i){
  result=status(filter);
  if(result.find("Verified model ready")!=std::string::npos||result.find("Error:")!=std::string::npos)break;
  std::this_thread::sleep_for(25ms);
 }
 bool use=enabled(filter,"use_installed_model");
 bool applied=expect_ready&&use&&click(filter,"use_installed_model");
 bool ok=expect_ready?result.find("Verified model ready")!=std::string::npos&&applied:result.find("Error:")!=std::string::npos&&result.find("Bassoon.tflite")!=std::string::npos&&!use;
 std::printf("DDSP_PACK expected_ready=%d use_enabled=%d result=%s pass=%d\n",expect_ready,use,result.c_str(),ok);
 return ok;
}
int main(int argc,char** argv){
 if(argc!=6||!obs_startup("en-US",argv[3],nullptr))return 2;
 obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;
 obs_module_t* m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 auto* d=obs_data_create();obs_data_set_string(d,"runtime","/nonexistent-sound-model-installer-fixture");obs_data_set_string(d,"models",argv[4]);
 auto* f=obs_source_create_private("lll.sound.ddsp_filter","DDSP package fixture",d);obs_data_release(d);if(!f)return 5;
 bool a=check(f,argv[4],false),b=check(f,argv[5],true);
 obs_source_release(f);obs_wait_for_destroy_queue();obs_shutdown();return a&&b?0:1;
}
