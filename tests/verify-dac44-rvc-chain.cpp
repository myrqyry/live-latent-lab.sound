// Real libobs two-native-filter chain; one private profile, no installed changes.
#include "rt-callback-probe.hpp"
#include "audio-dispatch-timing.hpp"
#include <util/platform.h>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using namespace std::chrono_literals;
static const char* name(void*){return "Native audio chain fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static obs_source_info fixture={.id="native_audio_chain_fixture",.type=OBS_SOURCE_TYPE_INPUT,
    .output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy};
struct Capture{
    std::mutex mutex;
    std::vector<float> l,r;
    uint64_t stamp=0;bool invalid=false;
};
static void capture(void*ptr,obs_source_t*,const audio_data*a,bool){
    auto& c=*static_cast<Capture*>(ptr);std::lock_guard lock(c.mutex);
    if(!a->data[0]||!a->data[1]||a->timestamp<c.stamp){c.invalid=true;return;}
    c.stamp=a->timestamp;
    auto*l=reinterpret_cast<const float*>(a->data[0]);auto*r=reinterpret_cast<const float*>(a->data[1]);
    for(unsigned i=0;i<a->frames;++i){
        if(!std::isfinite(l[i])||!std::isfinite(r[i])||std::abs(l[i])>1||std::abs(r[i])>1)c.invalid=true;
        c.l.push_back(l[i]);c.r.push_back(r[i]);
    }
}
struct Status{std::string status;long long hops=-1,delay=-1;double ms=0;bool faults=false;};
static Status read(obs_source_t*f,bool dac){
    Status s;calldata_t a{};auto*h=obs_source_get_proc_handler(f);
    if(proc_handler_call(h,dac?"sound_dac44_native_v1":"sound_rvc_streaming_v1",&a)){
        if(auto*t=calldata_string(&a,"status"))s.status=t;
        s.hops=calldata_int(&a,"hops");s.delay=calldata_int(&a,"delay_ms");s.ms=calldata_float(&a,"processing_ms");
    }
    calldata_free(&a);calldata_t b{};
    s.faults=proc_handler_call(h,dac?"sound_dac44_pipeline_faults_v1":"sound_rvc_streaming_pipeline_faults_v1",&b);
    for(auto*k:{"input_overflows","wet_underruns","wet_overflows","timestamp_gaps"}){
        long long n=-1;s.faults=s.faults&&calldata_get_int(&b,k,&n)&&n==0;
    }
    calldata_free(&b);return s;
}
static bool recovery_clean(obs_source_t*f){
    calldata_t a{};long long n=-1;
    bool ok=proc_handler_call(obs_source_get_proc_handler(f),"sound_rvc_streaming_recovery_v1",&a)&&calldata_get_int(&a,"automatic_retries",&n)&&n==0;
    calldata_free(&a);return ok;
}
// Observe actual callback order on the fixture's dispatch thread, without
// allocations or synchronization in either measured callback.
static rt_probe::Callback original[2]{};
static thread_local bool watching=false;
static thread_local int observed[2]{},observed_count=0;
template<int I> static obs_audio_data* observe(void*state,obs_audio_data*a){
    if(watching){if(observed_count<2)observed[observed_count]=I;++observed_count;}
    return original[I](state,a);
}
int main(int argc,char**argv){
    // module data DAC helper/model RVC helper/model 48k speech order seconds
    if(argc!=10)return 2;
    const std::string order=argv[8];const int seconds=std::atoi(argv[9]);
    if((order!="dac-rvc"&&order!="rvc-dac")||seconds<5||seconds>50)return 2;
    std::setvbuf(stdout,nullptr,_IOLBF,0);
    if(!obs_startup("en-US",std::getenv("SOUND_CHAIN_TEST_CONFIG"),nullptr))return 3;
    obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai)){obs_shutdown();return 3;}
    obs_module_t*m=nullptr;
    if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m)){obs_shutdown();return 4;}
    original[0]=rt_probe::stats[8].original;original[1]=rt_probe::stats[9].original;
    if(!original[0]||!original[1]){obs_shutdown();return 4;}
    rt_probe::stats[8].original=observe<0>;rt_probe::stats[9].original=observe<1>;
    obs_register_source(&fixture);
    auto*s=obs_source_create(fixture.id,"Native chain",nullptr,nullptr);
    obs_source_t*dac=nullptr,*rvc=nullptr;
    auto cleanup=[&]{
        if(s){obs_set_output_source(1,nullptr);for(auto*f:{dac,rvc})if(f){obs_source_filter_remove(s,f);obs_source_release(f);}obs_source_dec_active(s);obs_source_release(s);}
        obs_wait_for_destroy_queue();obs_shutdown();
    };
    if(!s){cleanup();return 5;}
    obs_set_output_source(1,s);obs_source_set_audio_mixers(s,1);obs_source_inc_active(s);obs_source_set_audio_active(s,true);obs_source_set_async_unbuffered(s,true);
    auto add=[&](bool is_dac){
        auto*d=obs_data_create();obs_data_set_string(d,"helper",argv[is_dac?3:5]);obs_data_set_string(d,"model",argv[is_dac?4:6]);obs_data_set_double(d,"mix",0);
        if(is_dac)obs_data_set_double(d,"quality",9);
        auto*f=obs_source_create(is_dac?"lll.sound.dac44_filter":"lll.sound.stts_rvc_streaming_filter",is_dac?"DAC":"RVC",d,nullptr);
        obs_data_release(d);if(f)obs_source_filter_add(s,f);return f;
    };
    // Both workers are started before waiting: actual common lease contention.
    if(order=="dac-rvc"){dac=add(true);rvc=add(false);}else{rvc=add(false);dac=add(true);}
    if(!dac||!rvc){cleanup();return 5;}
    bool waited=false,ready=false;
    for(int i=0;i<1800;++i){
        auto a=read(dac,true),b=read(rvc,false);waited|=a.status=="waiting_gpu"||b.status=="waiting_gpu";
        if(a.status=="ready"&&b.status=="ready"){ready=true;break;}
        if(a.status=="error"||b.status=="error")break;
        std::this_thread::sleep_for(25ms);
    }
    auto a=read(dac,true),b=read(rvc,false);
    printf("NATIVE_CHAIN_READY order=%s dac=%s rvc=%s waited=%d delays=%lld/%lld\n",order.c_str(),a.status.c_str(),b.status.c_str(),waited,a.delay,b.delay);
    if(!ready||!waited||a.delay!=480||b.delay!=450){cleanup();return 6;}
    std::ifstream in(argv[7],std::ios::binary);std::vector<float> pcm;float sample;
    while(in.read(reinterpret_cast<char*>(&sample),4))pcm.push_back(sample);
    if(pcm.size()<48000){cleanup();return 7;}
    const auto wall=std::chrono::steady_clock::now();const auto stamp=os_gettime_ns();uint64_t sent=0;
    AudioDispatchTiming timing;
    size_t order_errors=0;
    auto stream=[&](Capture& c,int packets,bool marker){
        obs_source_add_audio_capture_callback(s,capture,&c);
        for(int k=0;k<packets;++k){
            std::array<float,480> l{},r{};
            if(marker){if(k==0){l[17]=.7f;r[17]=-.35f;}}
            else for(size_t i=0;i<480;++i){l[i]=pcm[(sent+i)%pcm.size()];r[i]=l[i]*.5f;}
            obs_source_audio p{};p.data[0]=reinterpret_cast<uint8_t*>(l.data());p.data[1]=reinterpret_cast<uint8_t*>(r.data());
            p.frames=480;p.speakers=SPEAKERS_STEREO;p.format=AUDIO_FORMAT_FLOAT_PLANAR;p.samples_per_sec=48000;p.timestamp=stamp+sent*1000000000ULL/48000;
            observed_count=0;watching=true;
            timing.measure(10000000,[&]{obs_source_output_audio(s,&p);});
            watching=false;
            if(observed_count!=2||observed[0]!=(order=="dac-rvc"?0:1)||observed[1]!=(order=="dac-rvc"?1:0))++order_errors;
            sent+=480;
            std::this_thread::sleep_until(wall+std::chrono::nanoseconds(sent*1000000000ULL/48000));
        }
        obs_source_remove_audio_capture_callback(s,capture,&c);
    };
    Capture dry;stream(dry,150,true);
    size_t unequal=0;const size_t index=17+44640;
    for(size_t i=0;i<dry.l.size();++i)unequal+=(dry.l[i]!=(i==index?.7f:0))||(dry.r[i]!=(i==index?-.35f:0));
    const bool aligned=!dry.invalid&&dry.l.size()==72000&&dry.r.size()==72000&&!unequal;
    printf("NATIVE_CHAIN_DRY frames=%zu delay_samples=44640 unequal=%zu pass=%d\n",dry.l.size(),unequal,aligned);
    for(auto*f:{dac,rvc}){auto*d=obs_source_get_settings(f);obs_data_set_double(d,"mix",1);obs_source_update(f,d);obs_data_release(d);}
    Capture wet;stream(wet,300,false); // settle both fixed-delay pipelines
    const auto da=read(dac,true),rb=read(rvc,false);
    Capture stress;bool healthy=true;
    for(int i=0;i<seconds;++i){
        stream(stress,100,false);auto x=read(dac,true),y=read(rvc,false);
        healthy&=x.status=="ready"&&y.status=="ready"&&x.faults&&y.faults&&recovery_clean(rvc);
        printf("NATIVE_CHAIN_SAMPLE sec=%d dac_hops=%lld dac_ms=%.3f rvc_hops=%lld rvc_ms=%.3f healthy=%d\n",i+1,x.hops-da.hops,x.ms,y.hops-rb.hops,y.ms,healthy);
        if(!healthy)break;
    }
    double power=0,diff=0;
    for(size_t i=0;i<stress.l.size();++i){power+=double(stress.l[i])*stress.l[i];double e=stress.l[i]-stress.r[i];diff+=e*e;}
    auto end_d=read(dac,true),end_r=read(rvc,false);
    const bool functional=aligned&&healthy&&!order_errors&&stress.l.size()==size_t(seconds)*48000&&!stress.invalid&&power>1&&diff<1e-6&&
        end_d.hops-da.hops>=seconds*48000/4459-3&&end_r.hops-rb.hops>=seconds*100/15-3;
    printf("NATIVE_CHAIN_STRESS order=%s frames=%zu dac_hops=%lld rvc_hops=%lld energy=%.6f stereo_diff=%.9f pass=%d\n",order.c_str(),stress.l.size(),end_d.hops-da.hops,end_r.hops-rb.hops,power,diff,functional);
    printf("NATIVE_CHAIN_ORDER packets=%llu errors=%zu pass=%d\n",(unsigned long long)(sent/480),order_errors,!order_errors);
    printf("NATIVE_CHAIN_TRACE_WINDOW dac_begin=%lld dac_end=%lld rvc_begin=%lld rvc_end=%lld\n",da.hops,end_d.hops,rb.hops,end_r.hops);
    timing.report(order.c_str());
    const bool rt=rt_probe::report(size_t(seconds+4)*100,{8,9});
    cleanup();printf("NATIVE_CHAIN_PASS=%d\n",functional&&rt);return functional&&rt?0:1;
}
