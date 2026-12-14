#include <obs.h>
#include <obs-module.h>
#include <filesystem>
#include <cstdio>
#include <string>
int main(int argc,char** argv){
 if(argc!=4||!obs_startup("en-US",argv[3],nullptr))return 2;
 obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
 if(!obs_reset_audio(&ai))return 3;
 obs_module_t* m=nullptr;
 if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 auto* data=obs_get_source_defaults("lll.sound.stts_rvc_streaming_filter");
 if(!data)return 5;
 const auto expected=(std::filesystem::path(argv[2])/"rvc-streaming/sound-rvc-streaming-native").string();
 bool helper=std::string(obs_data_get_string(data,"helper"))==expected;
 bool library=std::string(obs_data_get_string(data,"library_rmvpe_worker"))==expected;
 bool import=std::string(obs_data_get_string(data,"import_worker"))==expected;
 bool no_voice=!*obs_data_get_string(data,"model");
 std::printf("RVC_DEFAULTS helper=%d library=%d import=%d no_voice=%d\n",helper,library,import,no_voice);
 obs_data_release(data);obs_shutdown();return helper&&library&&import&&no_voice?0:1;
}
