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
#include <fstream>
#include <thread>
#include <vector>
static constexpr size_t delay=24576;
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
 if(argc!=8)return 2;
 const uint32_t rate=std::stoul(argv[7]);if(rate!=44100&&rate!=48000)return 2;
 total=rate*4;const size_t packet=rate/100;
 const std::string mode=argv[5];float latent=std::stof(argv[6]);
 std::ifstream in(argv[3],std::ios::binary);std::vector<float> pcm(total);
 if(!in.read(reinterpret_cast<char*>(pcm.data()),total*sizeof(float)))return 3;
 if(!obs_startup("en-US",nullptr,nullptr))return 4;
 obs_audio_info ai{};ai.samples_per_sec=rate;ai.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&ai))return 5;
 obs_module_t* m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 6;
 obs_source_info si{};si.id="rave_fixture_input";si.type=OBS_SOURCE_TYPE_INPUT;si.output_flags=OBS_SOURCE_AUDIO;si.get_name=name;si.create=create;si.destroy=destroy;obs_register_source(&si);
 auto* src=obs_source_create(si.id,"fixture",nullptr,nullptr);
 auto* s=obs_data_create();obs_data_set_string(s,"socket_path",argv[4]);obs_data_set_double(s,"mix",mode=="dry"?0:1);obs_data_set_double(s,"width",mode=="wide"?1:0);obs_data_set_double(s,"latent_2",latent);
 auto* f=obs_source_create("lll.sound.rave_filter","rave",s,nullptr);
 if(!src||!f)return 7;
 obs_source_filter_add(src,f);obs_set_output_source(1,src);obs_source_set_audio_mixers(src,1);obs_source_inc_active(src);obs_source_set_audio_active(src,true);obs_source_set_async_unbuffered(src,true);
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
 bool pass=n==total&&early<1e-6&&(mode=="missing"?late<1e-6:late>1)&&(mode!="dry"||dryerr/(n-delay)<1e-6)&&(mode!="wide"||diff>1);
 std::printf("RAVE_OBS rate=%u mode=%s frames=%zu early=%g late=%g stereo_diff=%g dry_mae=%g pass=%d\n",rate,mode.c_str(),n,early,late,diff,dryerr/std::max<size_t>(1,n-delay),pass);
 std::ofstream out(std::string(argv[3])+"."+mode+".out",std::ios::binary);out.write(reinterpret_cast<char*>(result.l.data()),n*sizeof(float));out.write(reinterpret_cast<char*>(result.r.data()),n*sizeof(float));
 obs_set_output_source(1,nullptr);obs_source_dec_active(src);obs_source_filter_remove(src,f);obs_source_release(f);obs_source_release(src);obs_data_release(s);obs_shutdown();return pass?0:1;
}
