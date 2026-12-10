#include <obs.h>
#include <callback/proc.h>
#include <util/platform.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using namespace std::chrono_literals;
struct Capture{
 std::mutex mutex;
 std::vector<float> l,r;
 bool bad=false;
};
static void capture(void*p,obs_source_t*,const audio_data*a,bool){
 auto&s=*static_cast<Capture*>(p);std::lock_guard lock(s.mutex);
 if(!a->data[0]||!a->data[1]){s.bad=true;return;}
 auto*l=reinterpret_cast<const float*>(a->data[0]),*r=reinterpret_cast<const float*>(a->data[1]);
 for(size_t i=0;i<a->frames;++i){if(!std::isfinite(l[i])||!std::isfinite(r[i]))s.bad=true;s.l.push_back(l[i]);s.r.push_back(r[i]);}
}
static const char* name(void*){return "GTCRN fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static obs_source_info fixture={.id="gtcrn_fixture",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy};
struct Status{std::string status;long long hops=0,underruns=0,delay=0;double ms=0;};
Status read(obs_source_t*f){
 calldata_t d{};Status r;
 if(proc_handler_call(obs_source_get_proc_handler(f),"sound_gtcrn_read_v1",&d)){
  r.status=calldata_string(&d,"status");r.hops=calldata_int(&d,"hops");r.underruns=calldata_int(&d,"underruns");r.delay=calldata_int(&d,"delay_ms");r.ms=calldata_float(&d,"processing_ms");
 }
 calldata_free(&d);return r;
}
int main(int argc,char**argv){
 if((argc!=5&&argc!=6&&argc!=7)||!obs_startup("en-US",nullptr,nullptr))return 2;
 const unsigned rate=argc>=6?unsigned(std::stoul(argv[5])):48000,frames=rate/100,delay=rate*120/1000;
 if(rate!=44100&&rate!=48000)return 2;
 const bool stereo=argc==7&&std::string(argv[6])=="stereo";
 if(argc==7&&!stereo)return 2;
 obs_audio_info ai{};ai.samples_per_sec=rate;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;
 obs_module_t*m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 std::ifstream file(argv[4],std::ios::binary|std::ios::ate);
 if(!file||file.tellg()<rate*4)return 5;
 std::vector<float> input(size_t(file.tellg())/sizeof(float));file.seekg(0);file.read(reinterpret_cast<char*>(input.data()),input.size()*sizeof(float));
 obs_register_source(&fixture);
 auto*src=obs_source_create(fixture.id,"Speech",nullptr,nullptr);auto*cfg=obs_data_create();
 obs_data_set_string(cfg,"model",argv[3]);obs_data_set_double(cfg,"mix",0);
 auto*f=obs_source_create("lll.sound.gtcrn","GTCRN",cfg,nullptr);if(!src||!f)return 6;
 obs_source_filter_add(src,f);obs_set_output_source(1,src);obs_source_set_audio_mixers(src,1);obs_source_inc_active(src);obs_source_set_audio_active(src,true);obs_source_set_async_unbuffered(src,true);
 auto wait=[&](const char* wanted){for(int i=0;i<500;++i){if(read(f).status==wanted)return true;std::this_thread::sleep_for(10ms);}return false;};
 bool ok=wait("ready");
 Capture cap;cap.l.reserve(input.size()*4);cap.r.reserve(input.size()*4);
 obs_source_add_audio_capture_callback(src,capture,&cap);
 auto clock=std::chrono::steady_clock::now();auto stamp=os_gettime_ns();uint64_t blocks=0;
 auto send=[&](const std::vector<float>&pcm,int route=0){
  std::array<float,480> l{},r{};
  size_t start=0;{std::lock_guard lock(cap.mutex);start=cap.l.size();}
  for(size_t base=0;base<pcm.size();base+=frames){
   for(size_t i=0;i<frames;++i){l[i]=base+i<pcm.size()?pcm[base+i]:0;r[i]=route==1?0:route==2?l[i]:.5f*l[i];if(route==2)l[i]=0;}
   obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());a.frames=frames;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=rate;a.timestamp=stamp+blocks*10000000;
   obs_source_output_audio(src,&a);++blocks;std::this_thread::sleep_until(clock+10ms*blocks);
  }
  return start;
 };
 std::vector<float> pad(rate/2,0.f);send(pad);
 size_t dry=send(input);
 double dry_max=0;{
  std::lock_guard lock(cap.mutex);
  for(size_t i=delay;i<input.size();++i){
   if(dry+i>=cap.l.size()){ok=false;break;}
   dry_max=std::max(dry_max,double(std::abs(cap.l[dry+i]-input[i-delay])));
   dry_max=std::max(dry_max,double(std::abs(cap.r[dry+i]-.5f*input[i-delay])));
  }
 }
 obs_data_set_double(cfg,"mix",1);
 obs_data_set_bool(cfg,"independent_stereo",stereo);
 obs_source_update(f,cfg);ok=wait("ready")&&ok;
 clock=std::chrono::steady_clock::now()-10ms*blocks;
 send(pad);
 size_t wet=send(input,stereo?1:0);
 double noise=0,voice=0,stereo_diff=0,crosstalk=0,reverse_voice=0,reverse_crosstalk=0;{
  std::lock_guard lock(cap.mutex);
  for(size_t i=rate/2;i<rate*7/8;++i){size_t j=wet+delay+i;if(j>=cap.l.size()){ok=false;break;}noise+=cap.l[j]*cap.l[j];stereo_diff=std::max(stereo_diff,double(std::abs(cap.l[j]-cap.r[j])));}
  for(size_t i=rate;i<rate*25/8&&wet+delay+i<cap.l.size();++i){voice+=cap.l[wet+delay+i]*cap.l[wet+delay+i];crosstalk+=cap.r[wet+delay+i]*cap.r[wet+delay+i];}
 }
 if(stereo){
  send(pad);size_t reverse=send(input,2);
  std::lock_guard lock(cap.mutex);
  for(size_t i=rate;i<rate*25/8&&reverse+delay+i<cap.r.size();++i){
   reverse_voice+=cap.r[reverse+delay+i]*cap.r[reverse+delay+i];
   reverse_crosstalk+=cap.l[reverse+delay+i]*cap.l[reverse+delay+i];
  }
 }
 auto state=read(f);noise=std::sqrt(noise/(rate*7/8-rate/2));
 ok=ok&&dry_max<1e-6&&noise<.005&&voice>.1&&(stereo?(reverse_voice>.1&&crosstalk<voice*1e-4&&reverse_crosstalk<reverse_voice*1e-4):stereo_diff<1e-6)&&state.status=="ready"&&state.underruns==0&&state.hops>400&&!cap.bad;
 // A short disable/re-enable must revoke the old wet epoch.
 obs_source_set_enabled(f,false);ok=wait("disabled")&&ok;
 std::vector<float> block(frames,.125f);size_t bypass=send(block);
 {std::lock_guard lock(cap.mutex);ok=ok&&bypass+frames<=cap.l.size()&&cap.l[bypass]==.125f&&cap.r[bypass]==.0625f;}
 obs_source_set_enabled(f,true);ok=wait("ready")&&ok;
 clock=std::chrono::steady_clock::now()-10ms*blocks;
 send(pad);auto resumed=read(f);ok=ok&&resumed.status=="ready"&&resumed.hops>state.hops;
  obs_data_set_string(cfg,"model","/missing/gtcrn.onnx");obs_source_update(f,cfg);ok=wait("error")&&ok;
 // Once latency is established the failed path retains delayed dry.
 send(pad);size_t fallback=send(input);double error=0;{
  std::lock_guard lock(cap.mutex);
  for(size_t i=delay;i<input.size()&&fallback+i<cap.l.size();++i)error=std::max(error,double(std::abs(cap.l[fallback+i]-input[i-delay])));
 }
 ok=ok&&error<1e-6;
 obs_source_remove_audio_capture_callback(src,capture,&cap);obs_set_output_source(1,nullptr);obs_source_dec_active(src);obs_source_filter_remove(src,f);obs_source_release(f);obs_source_release(src);obs_data_release(cfg);obs_wait_for_destroy_queue();obs_shutdown();
 printf("GTCRN_OBS rate=%u stereo=%d cross=%g reverse_cross=%g reverse_voice=%g dry_max=%g wet_noise_rms=%g voice_energy=%g stereo_diff=%g hops=%lld underruns=%lld processing_ms=%g fail_dry=%g pass=%d\n",rate,stereo,crosstalk,reverse_crosstalk,reverse_voice,dry_max,noise,voice,stereo_diff,state.hops,state.underruns,state.ms,error,ok);
 return ok?0:1;
}
