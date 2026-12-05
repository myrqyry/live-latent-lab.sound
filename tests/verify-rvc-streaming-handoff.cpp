#include <obs.h>
#include <obs-module.h>
#include <chrono>
#include <thread>
#include <string>
#include <cstdio>
using namespace std::chrono_literals;
std::string status(obs_source_t*s,bool stream){calldata_t c{};std::string v; if(proc_handler_call(obs_source_get_proc_handler(s),stream?"sound_rvc_streaming_v1":"sound_rvc_native_v1",&c)){const char*p=calldata_string(&c,"status");if(p)v=p;}calldata_free(&c);return v;}
bool wait(obs_source_t*s,bool stream,const char*expected){for(int i=0;i<500;++i){auto v=status(s,stream);if(v==expected)return true;if(v=="error")return false;std::this_thread::sleep_for(10ms);}return false;}
obs_source_t* make(bool stream,const char*helper,const char*model){auto*d=obs_data_create();obs_data_set_string(d,"helper",helper);obs_data_set_string(d,"model",model);auto*s=obs_source_create_private(stream?"lll.sound.stts_rvc_streaming_filter":"lll.sound.stts_rvc_filter",stream?"stream":"legacy",d);obs_data_release(d);return s;}
void release(obs_source_t*s){if(s)obs_source_release(s);obs_wait_for_destroy_queue();}
int main(int argc,char**argv){if(argc!=6||!obs_startup("en-US",nullptr,nullptr))return 2;obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;obs_module_t*m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 bool all=true;for(bool stream:{false,true}){auto*a=make(stream,argv[stream?4:3],argv[5]);bool owner=a&&wait(a,stream,"ready");auto*b=make(!stream,argv[stream?3:4],argv[5]);auto*c=make(!stream,argv[stream?3:4],argv[5]);bool waiting=b&&c&&wait(b,!stream,"waiting_gpu")&&wait(c,!stream,"waiting_gpu");auto cancel_start=std::chrono::steady_clock::now();release(c);bool cancelled=c&&std::chrono::steady_clock::now()-cancel_start<2s;bool no_preemption=owner&&status(a,stream)=="ready"&&b&&status(b,!stream)=="waiting_gpu";release(a);bool handed=b&&wait(b,!stream,"ready");release(b);bool ok=owner&&waiting&&cancelled&&no_preemption&&handed;printf("RVC_STREAM_HANDOFF owner=%s ready=%d waiting=%d cancelled=%d no_preemption=%d handed=%d pass=%d\n",stream?"stream":"legacy",owner,waiting,cancelled,no_preemption,handed,ok);all&=ok;}
 obs_shutdown();return all?0:1;}
