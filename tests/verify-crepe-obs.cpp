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
#include <cstdlib>
#include "interop/sound_signal_client.hpp"
static const char* name(void*){return "CREPE test";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static obs_source_info fixture={.id="crepe_test_source",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy};
struct Result{bool available=false,voiced=false;double hz=0,confidence=0;int64_t seq=0;};
struct Dry{std::atomic<size_t> frames{0};std::atomic<bool> bad{false};};
static void capture(void* ptr,obs_source_t*,const audio_data* p,bool){auto& d=*static_cast<Dry*>(ptr);if(!p->data[0]||!p->data[1]){d.bad=true;return;}auto l=reinterpret_cast<const float*>(p->data[0]),r=reinterpret_cast<const float*>(p->data[1]);for(size_t i=0;i<p->frames;++i)if(std::abs(l[i]-2*r[i])>1e-6)d.bad=true;d.frames+=p->frames;}
int main(int argc,char** argv){
 if(argc!=8||!obs_startup("en-US",nullptr,nullptr))return 2;
 int hz=atoi(argv[5]),frames=hz/100;
 obs_audio_info ai{};ai.samples_per_sec=hz;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 3;
 obs_module_t* mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 obs_module_t* client_module=nullptr;if(obs_open_module(&client_module,argv[7],argv[2])!=MODULE_SUCCESS||!obs_init_module(client_module))return 6;
 auto* client=obs_source_create_private("independent_sound_client_test","Independent pitch reader",nullptr);if(!client)return 7;
 obs_register_source(&fixture);
 auto* src=obs_source_create(fixture.id,"Pitch fixture",nullptr,nullptr);
 auto* cfg=obs_data_create();if(std::string(argv[3])!="-")obs_data_set_string(cfg,"helper",argv[3]);obs_data_set_string(cfg,"model",argv[4]);obs_data_set_string(cfg,"device",argv[6]);
 auto* filter=obs_source_create("lll.sound.crepe_pitch","CREPE",cfg,nullptr);if(!src||!filter)return 5;
 obs_source_filter_add(src,filter);obs_set_output_source(1,src);obs_source_set_audio_mixers(src,1);obs_source_inc_active(src);obs_source_set_audio_active(src,true);obs_source_set_async_unbuffered(src,true);
 const auto key=sound_signals::channel(src,filter);
 auto read=[&](){calldata_t c{};calldata_set_string(&c,"channel",key.c_str());bool ok=proc_handler_call(obs_source_get_proc_handler(client),"sound_signal_pitch_v1",&c);Result r;if(ok)r={calldata_bool(&c,"available"),calldata_bool(&c,"voiced"),calldata_float(&c,"hz"),calldata_float(&c,"confidence"),calldata_int(&c,"sequence")};calldata_free(&c);return r;};
 bool found=false;auto* inv=obs_data_create();calldata_t list{};calldata_set_ptr(&list,"inventory",inv);
 if(proc_handler_call(obs_source_get_proc_handler(client),"sound_signal_list_v1",&list)){
  auto* rows=obs_data_get_array(inv,"channels");for(size_t i=0;rows&&i<obs_data_array_count(rows);++i){auto* item=obs_data_array_item(rows,i);if(key==obs_data_get_string(item,"channel")&&std::string(obs_data_get_string(item,"kind"))=="pitch"&&std::string(obs_data_get_string(item,"read_proc"))=="sound_crepe_read_v1")found=true;obs_data_release(item);}if(rows)obs_data_array_release(rows);
 }calldata_free(&list);obs_data_release(inv);
 bool ready=false;for(int i=0;i<500&&!ready;++i){calldata_t d{};proc_handler_call(obs_source_get_proc_handler(filter),"sound_crepe_read_v1",&d);auto s=calldata_string(&d,"status");ready=s&&std::string(s)=="ready";calldata_free(&d);if(!ready)std::this_thread::sleep_for(std::chrono::milliseconds(20));}
 Dry dry;obs_source_add_audio_capture_callback(src,capture,&dry);
 auto send=[&](double tone,int blocks){auto start=os_gettime_ns();std::array<float,480> l{},r{};int good=0;for(int b=0;b<blocks;++b){for(int i=0;i<frames;++i){l[i]=tone?.3f*std::sin(6.283185307*tone*(b*frames+i)/hz):0.f;r[i]=l[i]*.5f;}obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());a.frames=frames;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=hz;a.timestamp=start+uint64_t(b)*10000000;obs_source_output_audio(src,&a);std::this_thread::sleep_for(std::chrono::milliseconds(10));auto p=read();if(b>25&&p.available&&(tone?p.voiced&&std::abs(p.hz-tone)/tone<.03:!p.voiced&&p.hz==0))++good;}auto last=read();printf("CREPE_TONE %g measured=%g confidence=%g good=%d sequence=%lld\n",tone,last.hz,last.confidence,good,(long long)last.seq);return good;};
 int a=send(220,100),b=send(440,100),c=send(0,80);auto before=read();obs_source_set_enabled(filter,false);bool disabled=!read().available;obs_source_set_enabled(filter,true);
 std::this_thread::sleep_for(std::chrono::milliseconds(400));bool stale=!read().available;int recovery=send(880,100);
 bool ok=ready&&found&&a>50&&b>50&&c>30&&recovery>50&&disabled&&stale&&before.seq>180&&dry.frames>size_t(hz*3)&&!dry.bad;
 obs_source_remove_audio_capture_callback(src,capture,&dry);obs_set_output_source(1,nullptr);obs_source_dec_active(src);obs_source_filter_remove(src,filter);ok=ok&&!read().available;
 obs_source_release(client);obs_source_release(filter);obs_source_release(src);obs_data_release(cfg);obs_wait_for_destroy_queue();obs_shutdown();
 printf("CREPE_OBS rate=%d device=%s ready=%d found=%d disabled=%d stale=%d frames=%zu pass=%d\n",hz,argv[6],ready,found,disabled,stale,dry.frames.load(),ok);return ok?0:1;
}
