#include <obs.h>
#include <obs-module.h>
#include <callback/proc.h>
#include <util/platform.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>
#include <vector>
static const char* name(void*){return "Micro VAD fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static obs_source_info fixture={
 .id="sound_micro_vad_test_source",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_AUDIO,
 .get_name=name,.create=create,.destroy=destroy
};
struct State{bool available=false;int64_t score=0,count=0;};
State snapshot(obs_source_t* filter){
 calldata_t d{};State s;
 if(proc_handler_call(obs_source_get_proc_handler(filter),"sound_micro_vad_read_v1",&d)){
  s.available=calldata_bool(&d,"available");s.score=calldata_int(&d,"score");s.count=calldata_int(&d,"scores");
 }
 calldata_free(&d);return s;
}
struct Capture {std::atomic<size_t> frames{0};std::atomic<bool> bad{false};};
void capture(void* ptr,obs_source_t*,const audio_data* packet,bool){
 auto& s=*static_cast<Capture*>(ptr);
 if(!packet->data[0]||!packet->data[1]){s.bad=true;return;}
 auto* l=reinterpret_cast<const float*>(packet->data[0]);
 auto* r=reinterpret_cast<const float*>(packet->data[1]);
 for(size_t i=0;i<packet->frames;++i)if(std::abs(l[i]-2*r[i])>1e-6f)s.bad=true;
 s.frames+=packet->frames;
}
int main(int argc,char** argv){
 if(argc!=4||!obs_startup("en-US",nullptr,nullptr))return 2;
 const int hz=std::getenv("SOUND_MICRO_VAD_TEST_RATE")?std::atoi(std::getenv("SOUND_MICRO_VAD_TEST_RATE")):48000;
 if(hz!=48000&&hz!=44100)return 2;
 const int frames=hz/100;
 obs_audio_info ai{};ai.samples_per_sec=hz;ai.speakers=SPEAKERS_STEREO;
 if(!obs_reset_audio(&ai))return 3;
 obs_module_t* mod=nullptr;
 if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 obs_register_source(&fixture);
 auto* src=obs_source_create(fixture.id,"fixture",nullptr,nullptr);
 auto* f=obs_source_create("lll.sound.micro_vad","Micro VAD",nullptr,nullptr);
 if(!src||!f)return 5;
 obs_source_filter_add(src,f);obs_set_output_source(1,src);obs_source_set_audio_mixers(src,1);
 obs_source_inc_active(src);obs_source_set_audio_active(src,true);obs_source_set_async_unbuffered(src,true);
 Capture dry;obs_source_add_audio_capture_callback(src,capture,&dry);
 std::ifstream file(argv[3],std::ios::binary);
 std::vector<int16_t> pcm(48000);
 file.read(reinterpret_cast<char*>(pcm.data()),96000);
 if(file.gcount()!=96000)return 6;
 auto send=[&](bool speech){
  auto start=os_gettime_ns();
  std::array<float,480> l{},r{};
  int64_t peak=0;
  for(int block=0;block<(speech?300:100);++block){
   for(int i=0;i<frames;++i){l[i]=speech?pcm[(block*frames+i)*16000/hz]/32768.f:0.f;r[i]=l[i]*.5f;}
   obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());
   a.frames=frames;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=hz;a.timestamp=start+uint64_t(block)*10000000;
   obs_source_output_audio(src,&a);
   std::this_thread::sleep_for(std::chrono::milliseconds(10));
   auto s=snapshot(f);if(s.available)peak=std::max(peak,s.score);
  }
  return peak;
 };
 auto silence=send(false);auto silent_result=snapshot(f);auto speech=send(true);auto result=snapshot(f);
 std::this_thread::sleep_for(std::chrono::milliseconds(700));
 bool expired=!snapshot(f).available;
 auto silence_again=send(false);
 bool recovered=snapshot(f).available&&snapshot(f).count>result.count&&silence_again<100;
 bool ok=silent_result.available&&silent_result.count>0&&silence<100&&speech>127&&result.count>50&&expired&&recovered&&dry.frames>size_t(hz*4)&&!dry.bad;
 printf("MICRO_VAD_OBS silence=%lld speech=%lld scores=%lld dry_frames=%zu stale=%d recovered=%d pass=%d\n",(long long)silence,(long long)speech,(long long)result.count,dry.frames.load(),expired,recovered,ok);
 obs_source_remove_audio_capture_callback(src,capture,&dry);
 obs_set_output_source(1,nullptr);obs_source_dec_active(src);obs_source_filter_remove(src,f);
 obs_source_release(f);obs_source_release(src);obs_wait_for_destroy_queue();obs_shutdown();
 return ok?0:1;
}
