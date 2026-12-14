#include <obs.h>
#include <obs-module.h>
#include <chrono>
#include <thread>
#include <filesystem>
#include <cstdio>
#include <cstring>
#include <cstdlib>
using namespace std::chrono_literals;
static bool click(obs_source_t* f,const char* key){
 auto* p=obs_source_properties(f);auto* b=p?obs_properties_get(p,key):nullptr;
 bool ok=b&&obs_property_enabled(b)&&obs_property_button_clicked(b,f);
 if(p)obs_properties_destroy(p);return ok;
}
static std::string status(obs_source_t* f,const char* key){
 auto* p=obs_source_properties(f);auto* b=p?obs_properties_get(p,key):nullptr;
 std::string v=b?obs_property_description(b):"";if(p)obs_properties_destroy(p);return v;
}
int main(int argc,char**argv){
 if(argc!=4||!obs_startup("en-US",argv[3],nullptr))return 2;
 obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;
 obs_module_t* m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 auto* f=obs_source_create_private("lll.sound.gtcrn","Model installer fixture",nullptr);
 auto* rvc=obs_source_create_private("lll.sound.stts_rvc_filter","RVC installer fixture",nullptr);
 bool ok=f&&rvc;
 auto* props=rvc?obs_source_properties(rvc):nullptr;
 bool rvc_ui=props&&obs_properties_get(props,"install_model")&&obs_properties_get(props,"use_installed_model")&&obs_properties_get(props,"cancel_model_install");
 if(props)obs_properties_destroy(props);
 std::printf("RVC_INSTALL_UI pass=%d\n",rvc_ui);
 ok=ok&&rvc_ui;
 if(f){
  obs_source_set_enabled(f,true);
  bool started=click(f,"install_model");
  std::printf("GTCRN_INSTALL_START pass=%d\n",started);
  bool ready=false;
  for(int i=0;started&&i<600;++i){
   auto v=status(f,"model_install_status");
   if(v.find("Verified model ready")!=std::string::npos){ready=true;break;}
   if(v.find("Error:")!=std::string::npos){std::puts(v.c_str());break;}
   std::this_thread::sleep_for(100ms);
  }
  auto* before=obs_source_get_settings(f);bool unselected=!*obs_data_get_string(before,"model");obs_data_release(before);
  bool applied=ready&&click(f,"use_installed_model");
  auto* settings=obs_source_get_settings(f);std::string path=obs_data_get_string(settings,"model");obs_data_release(settings);
  bool exists=!path.empty()&&std::filesystem::is_regular_file(path)&&std::filesystem::file_size(path)==535638;
  bool active=false;
  for(int i=0;applied&&i<500;++i){if(status(f,"status")=="Status: ready"){active=true;break;}std::this_thread::sleep_for(10ms);}
  std::printf("GTCRN_FINAL_STATUS %s\n",status(f,"status").c_str());
  std::printf("GTCRN_INSTALL ready=%d explicit_selection=%d file=%d inference_ready=%d\n",ready,unselected&&applied,exists,active);
  ok=ok&&started&&ready&&unselected&&applied&&exists&&active;
 }
 if(rvc&&std::getenv("SOUND_TEST_RVC_EXISTING_MODEL")){
  const std::filesystem::path local=std::getenv("SOUND_TEST_RVC_EXISTING_MODEL");
  if(!local.is_absolute()||local.filename()!="rvc-f16.gguf"||!std::filesystem::is_regular_file(local))ok=false;
  else{
   auto* d=obs_data_create();obs_data_set_string(d,"model",local.c_str());
   // Prevent launching the real CUDA worker while testing cache admission.
   obs_data_set_string(d,"helper","/nonexistent-rvc-install-fixture");
   obs_source_update(rvc,d);obs_data_release(d);
   const auto stamp=std::filesystem::last_write_time(local);
   bool hit=click(rvc,"install_model"),ready=false;
   for(int i=0;hit&&i<1200;++i){
    const auto v=status(rvc,"model_install_status");
    if(v.find("Verified model ready")!=std::string::npos){ready=true;break;}
    if(v.find("Error:")!=std::string::npos)break;
    std::this_thread::sleep_for(100ms);
   }
   bool cached=ready&&std::filesystem::last_write_time(local)==stamp&&click(rvc,"use_installed_model");
   std::printf("RVC_EXISTING_CACHE pass=%d\n",cached);ok&=cached;
  }
 }
 if(f)obs_source_release(f);if(rvc)obs_source_release(rvc);
 obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
