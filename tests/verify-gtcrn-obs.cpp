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
 if(argc!=5||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;
 obs_module_t*m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 std::ifstream file(argv[4],std::ios::binary|std::ios::ate);
 if(!file||file.tellg()<48000*4)return 5;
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
 auto send=[&](const std::vector<float>&pcm){
  std::array<float,480> l{},r{};
  size_t start=0;{std::lock_guard lock(cap.mutex);start=cap.l.size();}
  for(size_t base=0;base<pcm.size();base+=480){
   for(size_t i=0;i<480;++i){l[i]=base+i<pcm.size()?pcm[base+i]:0;r[i]=.5f*l[i];}
   obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());a.frames=480;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=48000;a.timestamp=stamp+blocks*10000000;
   obs_source_output_audio(src,&a);++blocks;std::this_thread::sleep_until(clock+10ms*blocks);
  }
  return start;
 };
 std::vector<float> pad(24000,0.f);send(pad);
 size_t dry=send(input);
 double dry_max=0;{
  std::lock_guard lock(cap.mutex);
  for(size_t i=5760;i<input.size();++i){
   if(dry+i>=cap.l.size()){ok=false;break;}
   dry_max=std::max(dry_max,double(std::abs(cap.l[dry+i]-input[i-5760])));
   dry_max=std::max(dry_max,double(std::abs(cap.r[dry+i]-.5f*input[i-5760])));
  }
 }
 obs_data_set_double(cfg,"mix",1);obs_source_update(f,cfg);send(pad);
 size_t wet=send(input);
 double noise=0,voice=0,stereo_diff=0;{
  std::lock_guard lock(cap.mutex);
  for(size_t i=24000;i<42000;++i){size_t j=wet+5760+i;if(j>=cap.l.size()){ok=false;break;}noise+=cap.l[j]*cap.l[j];stereo_diff=std::max(stereo_diff,double(std::abs(cap.l[j]-cap.r[j])));}
  for(size_t i=48000;i<150000&&wet+5760+i<cap.l.size();++i)voice+=cap.l[wet+5760+i]*cap.l[wet+5760+i];
 }
 auto state=read(f);noise=std::sqrt(noise/18000);
 ok=ok&&dry_max<1e-6&&noise<.005&&voice>.1&&stereo_diff<1e-6&&state.status=="ready"&&state.underruns==0&&state.hops>400&&!cap.bad;
 // A short disable/re-enable must revoke the old wet epoch.
 obs_source_set_enabled(f,false);ok=wait("disabled")&&ok;
 std::vector<float> block(480,.125f);size_t bypass=send(block);
 {std::lock_guard lock(cap.mutex);ok=ok&&bypass+480<=cap.l.size()&&cap.l[bypass]==.125f&&cap.r[bypass]==.0625f;}
 obs_source_set_enabled(f,true);ok=wait("ready")&&ok;
 clock=std::chrono::steady_clock::now()-10ms*blocks;
 send(pad);auto resumed=read(f);ok=ok&&resumed.status=="ready"&&resumed.hops>state.hops;
  obs_data_set_string(cfg,"model","/missing/gtcrn.onnx");obs_source_update(f,cfg);ok=wait("error")&&ok;
 // Once latency is established the failed path retains delayed dry.
 send(pad);size_t fallback=send(input);double error=0;{
  std::lock_guard lock(cap.mutex);
  for(size_t i=5760;i<input.size()&&fallback+i<cap.l.size();++i)error=std::max(error,double(std::abs(cap.l[fallback+i]-input[i-5760])));
 }
 ok=ok&&error<1e-6;
 obs_source_remove_audio_capture_callback(src,capture,&cap);obs_set_output_source(1,nullptr);obs_source_dec_active(src);obs_source_filter_remove(src,f);obs_source_release(f);obs_source_release(src);obs_data_release(cfg);obs_wait_for_destroy_queue();obs_shutdown();
 printf("GTCRN_OBS dry_max=%g wet_noise_rms=%g voice_energy=%g stereo_diff=%g hops=%lld underruns=%lld processing_ms=%g fail_dry=%g pass=%d\n",dry_max,noise,voice,stereo_diff,state.hops,state.underruns,state.ms,error,ok);
 return ok?0:1;
}
