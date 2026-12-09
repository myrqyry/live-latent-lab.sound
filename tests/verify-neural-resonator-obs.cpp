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
#include <fstream>
static const char* name(void*){return "Resonator fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static obs_source_info fixture={.id="resonator_test_source",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy};
struct Stats {std::atomic<uint64_t> n{0},bad{0};double energy[2]{},sum[2]{};};
static void capture(void* p,obs_source_t*,const audio_data* a,bool){
 auto& s=*static_cast<Stats*>(p);if(!a->data[0]||!a->data[1]){++s.bad;return;}
 for(unsigned c=0;c<2;++c){auto* x=reinterpret_cast<const float*>(a->data[c]);for(unsigned i=0;i<a->frames;++i){if(!std::isfinite(x[i]))++s.bad;else{s.energy[c]+=x[i]*x[i];s.sum[c]+=std::abs(x[i]);}}}s.n+=a->frames;
}
int main(int argc,char**argv){
 if(argc!=7||!obs_startup("en-US",nullptr,nullptr))return 2;
 int rate=atoi(argv[5]),frames=rate/100;obs_audio_info ai{};ai.samples_per_sec=rate;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;
 obs_module_t* mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 obs_register_source(&fixture);
 auto* src=obs_source_create(fixture.id,"Resonator input",nullptr,nullptr);auto* cfg=obs_data_create();
 if(std::string(argv[3])!="-")obs_data_set_string(cfg,"helper",argv[3]);obs_data_set_string(cfg,"models",argv[4]);obs_data_set_string(cfg,"device",argv[6]);
 auto* f=obs_source_create("lll.sound.neural_resonator","Resonator",cfg,nullptr);if(!src||!f)return 5;
 obs_source_filter_add(src,f);obs_set_output_source(1,src);obs_source_set_audio_mixers(src,1);obs_source_inc_active(src);obs_source_set_audio_active(src,true);obs_source_set_async_unbuffered(src,true);
 auto wait=[&](bool want){for(int i=0;i<1200;++i){calldata_t d{};proc_handler_call(obs_source_get_proc_handler(f),"sound_resonator_read_v1",&d);
  bool latest=calldata_int(&d,"revision")>0&&calldata_int(&d,"revision")==calldata_int(&d,"requested_revision");
  bool ready=calldata_bool(&d,"ready");auto status=std::string(calldata_string(&d,"status")?calldata_string(&d,"status"):"");
  calldata_free(&d);if(latest){printf("RESONATOR_STATUS %s\n",status.c_str());return ready==want;}std::this_thread::sleep_for(std::chrono::milliseconds(20));}return false;};
 Stats stats;obs_source_add_audio_capture_callback(src,capture,&stats);
 auto send=[&](bool impulse,int blocks=50){
  auto start=os_gettime_ns();std::array<float,480> l{},r{};
  stats.n=0;stats.bad=0;stats.energy[0]=stats.energy[1]=stats.sum[0]=stats.sum[1]=0;
  for(int b=0;b<blocks;++b){
   l.fill(0);if(impulse&&b==0)l[0]=.5f;
   obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());a.frames=frames;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=rate;a.timestamp=start+uint64_t(b)*10000000;
   obs_source_output_audio(src,&a);std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  printf("RESONATOR_AUDIO frames=%llu energy=%g,%g sum=%g,%g bad=%llu\n",(unsigned long long)stats.n.load(),stats.energy[0],stats.energy[1],stats.sum[0],stats.sum[1],(unsigned long long)stats.bad.load());
  return stats.n>=unsigned(frames*blocks)&&!stats.bad;
 };
 bool ok=wait(true);ok=send(false,15)&&ok;ok=send(true)&&ok;double first=stats.energy[0];ok=ok&&first>1e-6&&stats.energy[1]==0&&stats.sum[0]>.01;
 obs_data_set_string(cfg,"polygon","-.8,-.8;.8,-.5;0,.9");obs_data_set_double(cfg,"density",.5);obs_data_set_double(cfg,"x",.3);obs_source_update(f,cfg);
 ok=wait(true)&&ok;ok=send(false,100)&&ok;ok=send(true)&&ok;double second=stats.energy[0];ok=ok&&second>1e-6&&stats.energy[1]==0&&std::abs(first-second)>1e-6;
 calldata_t hit{};calldata_set_float(&hit,"strength",.5);proc_handler_call(obs_source_get_proc_handler(f),"sound_resonator_strike_v1",&hit);ok=calldata_bool(&hit,"accepted")&&ok;calldata_free(&hit);
 ok=send(false)&&ok;ok=ok&&stats.energy[0]>1e-6&&stats.energy[1]>1e-6;
 obs_data_set_double(cfg,"mix",0);obs_source_update(f,cfg);ok=send(true)&&ok;ok=ok&&stats.energy[0]==.25&&stats.energy[1]==0;
 obs_data_set_double(cfg,"mix",100);obs_data_set_string(cfg,"polygon","0,0;0,0;0,0");obs_source_update(f,cfg);
 ok=wait(false)&&ok;ok=send(false,20)&&ok;ok=send(true)&&ok;ok=ok&&stats.energy[0]==.25&&stats.energy[1]==0;
 obs_source_remove_audio_capture_callback(src,capture,&stats);obs_set_output_source(1,nullptr);obs_source_dec_active(src);obs_source_filter_remove(src,f);obs_source_release(f);obs_source_release(src);obs_data_release(cfg);obs_wait_for_destroy_queue();obs_shutdown();
 printf("RESONATOR_OBS_PASS=%d device=%s rate=%d first=%g second=%g\n",ok,argv[6],rate,first,second);return ok?0:1;
}
