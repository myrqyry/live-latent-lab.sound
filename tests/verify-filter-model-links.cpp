#include <obs.h>
#include <obs-module.h>
#include <cstdio>
#include <cstring>
struct Link { const char* source; const char* field; const char* url; };
int main(int argc,char**argv){
 if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
 if(!obs_reset_audio(&ai))return 3;
 obs_module_t* module=nullptr;
 if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 4;
 const Link links[]={
  {"lll.sound.gtcrn","download_model","https://github.com/k2-fsa/sherpa-onnx/releases/download/speech-enhancement-models/gtcrn_simple.onnx"},
  {"lll.sound.stts_rvc_filter","download_model","https://huggingface.co/audio-cpp/audio.cpp-gguf/resolve/46877f63ff8a2e4704b4925176a40e9b3e9d456e/RVC-GGUF/rvc-f16.gguf"},
  {"lll.sound.stts_rvc_streaming_filter","download_models","https://huggingface.co/lj1995/VoiceConversionWebUI/tree/main"},
  {"lll.sound.rave_filter","download_models","https://huggingface.co/Intelligent-Instruments-Lab/rave-models/tree/c25a03d625840c40cd3a48779ed72f2a1947d7b4"},
  {"lll.sound.rave_filter","model_setup","https://github.com/myrqyry/live-latent-lab.sound/blob/main/docs/rave.md"}
 };
 bool all=true;
 for(const auto& l:links){
  auto* p=obs_get_source_properties(l.source);
  auto* b=p?obs_properties_get(p,l.field):nullptr;
  bool ok=b&&obs_property_get_type(b)==OBS_PROPERTY_BUTTON&&obs_property_button_type(b)==OBS_BUTTON_URL&&obs_property_button_url(b)&&!std::strcmp(obs_property_button_url(b),l.url)&&obs_property_visible(b);
  std::printf("MODEL_LINK %s %s pass=%d\n",l.source,l.field,ok);
  auto* notice=p?obs_properties_get(p,"model_responsibility"):nullptr;
  bool terms=notice&&obs_property_get_type(notice)==OBS_PROPERTY_TEXT&&obs_property_visible(notice);
  all&=ok&&terms;if(p)obs_properties_destroy(p);
 }
 auto* defaults=obs_get_source_defaults("lll.sound.rave_filter");
 bool managed=defaults&&obs_data_get_bool(defaults,"managed");
 std::printf("RAVE_MANAGED_DEFAULT pass=%d\n",managed);
 if(defaults)obs_data_release(defaults);
 // Exercise actual source creation/settings, not just the defaults table.
 for(int scenario=0;scenario<3;++scenario){
  auto* settings=obs_data_create();
  if(scenario==1)obs_data_set_string(settings,"socket_path","/tmp/sound-rave-legacy-fixture.sock");
  if(scenario==2){obs_data_set_string(settings,"socket_path","/tmp/sound-rave-legacy-fixture.sock");obs_data_set_bool(settings,"managed",true);}
  auto* source=obs_source_create_private("lll.sound.rave_filter","RAVE model setup fixture",settings);
  auto* saved=source?obs_source_get_settings(source):nullptr;
  bool ok=saved&&obs_data_get_bool(saved,"managed")== (scenario!=1);
  std::printf("RAVE_MODE scenario=%d pass=%d\n",scenario,ok);
  all&=ok;
  if(saved)obs_data_release(saved);
  if(source)obs_source_release(source);
  obs_data_release(settings);
 }
 obs_wait_for_destroy_queue();
 obs_shutdown();return all&&managed?0:1;
}
