#include <obs.h>
#include <obs-module.h>
#include <callback/proc.h>
#include <util/platform.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>
#include <string>
static const char* name(void*){return "Anira fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static obs_source_info fixture={.id="anira_test_source",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy};
struct Stats {std::atomic<uint64_t> n{0},changed{0},bad{0};};
void capture(void* p,obs_source_t*,const audio_data* packet,bool){
 auto& s=*static_cast<Stats*>(p);if(!packet->data[0]||!packet->data[1]){++s.bad;return;}
 auto* l=reinterpret_cast<const float*>(packet->data[0]);auto* r=reinterpret_cast<const float*>(packet->data[1]);
 uint64_t delta=0,bad=0;
 for(size_t i=0;i<packet->frames;++i){if(!std::isfinite(l[i])||!std::isfinite(r[i]))++bad;if(std::abs(l[i]-2*r[i])>1e-5f)++delta;}
 s.n+=packet->frames;s.changed+=delta;s.bad+=bad;
}
int main(int argc,char** argv){
 if((argc!=4&&argc!=5)||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;
 obs_module_t* mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 obs_register_source(&fixture);
 auto* src=obs_source_create(fixture.id,"Anira fixture",nullptr,nullptr);
 auto* cfg=obs_data_create();obs_data_set_string(cfg,"model",argv[3]);obs_data_set_double(cfg,"mix",1);if(argc==5)obs_data_set_string(cfg,"helper",argv[4]);
 auto* f=obs_source_create("lll.sound.neural_inference","Neural Capture",cfg,nullptr);
 if(!src||!f)return 5;
 obs_source_filter_add(src,f);obs_set_output_source(1,src);obs_source_set_audio_mixers(src,1);
 obs_source_inc_active(src);obs_source_set_audio_active(src,true);obs_source_set_async_unbuffered(src,true);
 auto status=[&](){calldata_t c{};std::string out;if(proc_handler_call(obs_source_get_proc_handler(f),"sound_anira_status_v1",&c)){auto* s=calldata_string(&c,"status");if(s)out=s;}calldata_free(&c);return out;};
 auto wait=[&](const char* prefix){for(int i=0;i<2000;++i){auto text=status();if(text.rfind(prefix,0)==0){printf("ANIRA_STATUS %s\n",text.c_str());return true;}std::this_thread::sleep_for(std::chrono::milliseconds(10));}printf("ANIRA_STATUS_TIMEOUT %s\n",status().c_str());return false;};
 bool ready=wait("Ready");
 Stats stats;obs_source_add_audio_capture_callback(src,capture,&stats);
 auto send=[&](const char* label,bool wantWet){
  stats.n=0;stats.changed=0;stats.bad=0;
  auto start=os_gettime_ns();std::array<float,480> l{},r{};
  for(int b=0;b<100;++b){
   for(int i=0;i<480;++i){l[i]=.2f*std::sin(6.283185307*440*(b*480+i)/48000);r[i]=l[i]*.5f;}
   obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());a.frames=480;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=48000;a.timestamp=start+uint64_t(b)*10000000;
   obs_source_output_audio(src,&a);std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  auto n=stats.n.load(),changed=stats.changed.load();
  calldata_t q{};bool called=proc_handler_call(obs_source_get_proc_handler(f),"sound_anira_status_v1",&q);
  auto hops=calldata_int(&q,"hops");auto latency=calldata_int(&q,"latency_samples");bool isReady=calldata_bool(&q,"ready");calldata_free(&q);
  bool ok=called&&latency==4096&&n>=47000&&stats.bad==0&&(wantWet?changed>n*.8&&isReady&&hops>100:changed<1000);
  printf("ANIRA_HOPS %lld ready=%d latency=%lld\n",(long long)hops,isReady,(long long)latency);
  printf("ANIRA_AUDIO %s frames=%llu changed=%llu pass=%d\n",label,(unsigned long long)n,(unsigned long long)changed,ok);return ok;
 };
 bool wet=send("wet",true);
 auto engine=status();
 bool actual_engine=engine.rfind("Ready: ONNX Runtime CPU;",0)==0||engine.rfind("Ready: LibTorch CPU;",0)==0;
 printf("ANIRA_ACTUAL_ENGINE %s pass=%d\n",engine.c_str(),actual_engine);
 calldata_t faults{};bool telemetry=proc_handler_call(obs_source_get_proc_handler(f),"sound_anira_faults_v1",&faults)&&
     calldata_int(&faults,"input_overflows")==0&&calldata_int(&faults,"wet_underruns")==0&&calldata_int(&faults,"wet_overflows")==0;
 calldata_free(&faults);wet&=actual_engine&&telemetry;
 obs_data_set_double(cfg,"mix",0);obs_source_update(f,cfg);
 bool dry=send("mix-zero",false);
 obs_data_set_double(cfg,"mix",1);obs_data_set_string(cfg,"model","/nonexistent.model.json");obs_source_update(f,cfg);
 bool invalid=wait("Bypassed")&&send("invalid-model",false);
 obs_data_set_string(cfg,"model",argv[3]);obs_source_update(f,cfg);
 bool recovered=wait("Ready")&&send("reloaded",true);
 obs_source_remove_audio_capture_callback(src,capture,&stats);obs_set_output_source(1,nullptr);obs_source_dec_active(src);obs_source_filter_remove(src,f);
 obs_source_release(f);obs_source_release(src);obs_data_release(cfg);obs_wait_for_destroy_queue();obs_shutdown();
 bool ok=ready&&wet&&dry&&invalid&&recovered;printf("ANIRA_OBS_PASS=%d\n",ok);return ok?0:1;
}
