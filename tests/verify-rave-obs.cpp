#include <obs.h>
#include <obs-module.h>
#include <util/platform.h>
#include <array>
#include <algorithm>
#include <chrono>
#include <string>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>
#include <vector>
#ifdef SOUND_RAVE_TEST_ALSA
#include <alsa/asoundlib.h>
#endif
static size_t delay=24576;
static size_t total=48000*4;
struct Result {
 std::vector<float> l=std::vector<float>(total),r=std::vector<float>(total);
 std::atomic<size_t> n{0};
};
static void capture(void* p,obs_source_t*,const audio_data* a,bool){
 auto& x=*static_cast<Result*>(p);auto l=reinterpret_cast<const float*>(a->data[0]),r=reinterpret_cast<const float*>(a->data[1]);
 if(!l||!r)return;size_t at=x.n.load();
 if(at+a->frames>total)return;
 std::copy_n(l,a->frames,x.l.data()+at);std::copy_n(r,a->frames,x.r.data()+at);x.n.store(at+a->frames);
}
static const char* name(void*){return "RAVE input fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
int main(int argc,char**argv){
 if(argc!=8&&argc!=10)return 2;
 const uint32_t rate=std::stoul(argv[7]);if(rate!=44100&&rate!=48000)return 2;
 unsigned seconds=4;
 if(const char* value=std::getenv("SOUND_RAVE_TEST_SECONDS"))seconds=std::stoul(value);
 if(seconds<4||seconds>60)return 2;
 total=rate*seconds;const size_t packet=rate/100;
 const std::string mode=argv[5];float latent=std::stof(argv[6]);
 const bool context=mode.rfind("context",0)==0;
 const bool managed=context||mode=="managed"||mode=="managed-lfo"||mode=="managed-midi";
 if(context)delay=4096;
 if(managed&&argc!=10)return 2;
 std::ifstream in(argv[3],std::ios::binary);std::vector<float> pcm(total);
 if(!in.read(reinterpret_cast<char*>(pcm.data()),total*sizeof(float)))return 3;
 if(!obs_startup("en-US",nullptr,nullptr))return 4;
 obs_audio_info ai{};ai.samples_per_sec=rate;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 5;
 obs_module_t* m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 6;
 obs_source_info si{};si.id="rave_fixture_input";si.type=OBS_SOURCE_TYPE_INPUT;si.output_flags=OBS_SOURCE_AUDIO;si.get_name=name;si.create=create;si.destroy=destroy;obs_register_source(&si);
 auto* src=obs_source_create(si.id,"fixture",nullptr,nullptr);
 auto* s=obs_data_create();obs_data_set_string(s,"socket_path",argv[4]);obs_data_set_double(s,"mix",(mode=="dry"||mode=="context-dry")?0:1);obs_data_set_double(s,"width",mode=="wide"?1:0);obs_data_set_double(s,"latent_2",latent);
 if(managed){obs_data_set_bool(s,"managed",true);}
 if(context)obs_data_set_bool(s,"context_mode",true);
 if(mode=="managed-midi"){obs_data_set_bool(s,"midi_enabled",true);obs_data_set_int(s,"midi_channel",1);obs_data_set_int(s,"midi_base",20);obs_data_set_double(s,"midi_depth",1.5);}
 if(mode=="managed-lfo"||mode=="context-lfo"){obs_data_set_int(s,"lfo_shape",1);obs_data_set_int(s,"lfo_axis",2);obs_data_set_double(s,"lfo_depth",1.5);obs_data_set_double(s,"lfo_rate",.5);}
 auto* f=obs_source_create("lll.sound.rave_filter","rave",s,nullptr);
 if(!src||!f)return 7;
 obs_source_filter_add(src,f);obs_set_output_source(1,src);obs_source_set_audio_mixers(src,1);obs_source_inc_active(src);obs_source_set_audio_active(src,true);obs_source_set_async_unbuffered(src,true);
 if(managed){
  // Configure after filter creation, exactly as the properties dialog does.
  auto wait_status=[&](const char* wanted){
   auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);
   while(std::chrono::steady_clock::now()<until){
    auto* props=obs_source_properties(f);auto* field=props?obs_properties_get(props,"status"):nullptr;
    bool match=field&&std::string(obs_property_description(field)).find(wanted)!=std::string::npos;
    if(props)obs_properties_destroy(props);
    if(match)return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
   }
   return false;
  };
  if(!std::getenv("SOUND_RAVE_TEST_USE_DEFAULT_HELPER"))obs_data_set_string(s,context?"context_helper":"helper",argv[8]);
  obs_data_set_string(s,"model","/missing-rave-model");
  obs_source_update(f,s);
  if(!wait_status("failed")){std::fprintf(stderr,"missing model did not fail visibly\n");return 9;}
  obs_data_set_string(s,"model",argv[9]);obs_source_update(f,s);
  if(!wait_status("Worker ready")){std::fprintf(stderr,"managed worker did not become ready\n");return 10;}
  std::puts("RAVE_MANAGED_SETTINGS_RECOVERY_PASS");
  // Exercise the actual OBS button callback, then wait for fresh readiness.
  auto* props=obs_source_properties(f);
  auto* button=props?obs_properties_get(props,"retry"):nullptr;
  bool clicked=button&&obs_property_button_clicked(button,f);
  if(props)obs_properties_destroy(props);
  if(!clicked||!wait_status("Worker ready"))return 16;
  std::puts("RAVE_MANAGED_RETRY_BUTTON_PASS");
  if(mode=="managed-midi"){
#ifdef SOUND_RAVE_TEST_ALSA
   snd_seq_t* out=nullptr;
   if(snd_seq_open(&out,"default",SND_SEQ_OPEN_OUTPUT,SND_SEQ_NONBLOCK)<0)return 11;
   snd_seq_set_client_name(out,"RAVE acceptance sender");
   int source=snd_seq_create_simple_port(out,"CC test",SND_SEQ_PORT_CAP_READ|SND_SEQ_PORT_CAP_SUBS_READ,SND_SEQ_PORT_TYPE_APPLICATION);
   int dest_client=-1,dest_port=-1;
   auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);
   while(source>=0&&std::chrono::steady_clock::now()<end){
    snd_seq_client_info_t* ci;snd_seq_client_info_alloca(&ci);
    snd_seq_port_info_t* pi;snd_seq_port_info_alloca(&pi);
    int matches=0;
    snd_seq_client_info_set_client(ci,-1);
    while(snd_seq_query_next_client(out,ci)>=0){
     if(std::string(snd_seq_client_info_get_name(ci))!="lll.sound RAVE")continue;
     int client=snd_seq_client_info_get_client(ci);
     snd_seq_port_info_set_client(pi,client);snd_seq_port_info_set_port(pi,-1);
     while(snd_seq_query_next_port(out,pi)>=0)
      if(std::string(snd_seq_port_info_get_name(pi))=="Latent CC"){dest_client=client;dest_port=snd_seq_port_info_get_port(pi);++matches;}
    }
    if(matches==1)break;
    dest_client=-1;std::this_thread::sleep_for(std::chrono::milliseconds(20));
   }
   if(dest_client<0){snd_seq_close(out);return 12;}
   // Explicit subscription exercises real ALSA routing. Never target an
   // ambiguous port if another RAVE instance is already running.
   if(snd_seq_connect_to(out,source,dest_client,dest_port)<0){snd_seq_close(out);return 13;}
   snd_seq_event_t event;snd_seq_ev_clear(&event);snd_seq_ev_set_source(&event,source);
   snd_seq_ev_set_subs(&event);snd_seq_ev_set_direct(&event);snd_seq_ev_set_controller(&event,0,22,127);
   int sent=snd_seq_event_output_direct(out,&event);
   std::this_thread::sleep_for(std::chrono::milliseconds(60));snd_seq_close(out);
   if(sent<0)return 14;
   std::puts("RAVE_ALSA_CC_SENT");
#else
   return 15;
#endif
  }
 }
 Result result;obs_source_add_audio_capture_callback(src,capture,&result);
 std::array<float,480> l{},r{};auto start=os_gettime_ns();
 for(size_t j=0;j<total/packet;++j){
  for(size_t i=0;i<packet;++i){l[i]=pcm[j*packet+i];r[i]=.5f*l[i];}
  obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());a.frames=packet;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=rate;a.timestamp=start+j*10000000ULL;obs_source_output_audio(src,&a);std::this_thread::sleep_until(std::chrono::steady_clock::now()+std::chrono::milliseconds(10));
 }
 obs_source_remove_audio_capture_callback(src,capture,&result);
 size_t n=result.n.load();double early=0,late=0,diff=0,dryerr=0;
 for(size_t i=0;i<n;++i){
  float a=result.l[i],b=result.r[i];if(!std::isfinite(a)||!std::isfinite(b))return 8;
  if(i<delay)early+=std::abs(a)+std::abs(b);
  else{late+=std::abs(a)+std::abs(b);diff+=std::abs(a-b);dryerr+=std::abs(a-pcm[i-delay])+std::abs(b-.5f*pcm[i-delay]);}
 }
 bool pass=n==total&&early<1e-6&&(mode=="missing"?late<1e-6:late>1)&&((mode!="dry"&&mode!="context-dry")||dryerr/(n-delay)<1e-6)&&(mode!="wide"||diff>1);
 if(seconds>4&&mode!="missing"){
  for(size_t i=delay;i+rate<=n;i+=rate){
   double energy=0;
   for(size_t j=i;j<i+rate;++j)energy+=std::abs(result.l[j])+std::abs(result.r[j]);
   if(energy<1){std::fprintf(stderr,"RAVE_SUSTAINED_SILENCE frame=%zu\n",i);pass=false;}
  }
 }
 std::printf("RAVE_OBS rate=%u mode=%s frames=%zu early=%g late=%g stereo_diff=%g dry_mae=%g pass=%d\n",rate,mode.c_str(),n,early,late,diff,dryerr/std::max<size_t>(1,n-delay),pass);
 std::ofstream out(std::string(argv[3])+"."+mode+".out",std::ios::binary);out.write(reinterpret_cast<char*>(result.l.data()),n*sizeof(float));out.write(reinterpret_cast<char*>(result.r.data()),n*sizeof(float));
 obs_set_output_source(1,nullptr);obs_source_dec_active(src);obs_source_filter_remove(src,f);obs_source_release(f);obs_source_release(src);obs_data_release(s);obs_shutdown();return pass?0:1;
}
