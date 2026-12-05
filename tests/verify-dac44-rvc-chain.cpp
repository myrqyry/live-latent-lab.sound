// Real libobs two-native-filter chain; one private profile, no installed changes.
#include <obs.h>
// Layer test-only destruction observation over the existing callback probe.
#define obs_register_source_s chain_rt_register
#include "rt-callback-probe.hpp"
#undef obs_register_source_s
#include "audio-dispatch-timing.hpp"
#include <util/platform.h>
#include <array>
#include <atomic>
#include <filesystem>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <cmath>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using namespace std::chrono_literals;
#ifdef SOUND_CHAIN_WITH_SIGHT
#include "native-chain-sight.hpp"
#endif
static void (*destroy_original[2])(void*){};
static std::atomic<unsigned> destroy_completed[2]{};
template<int I> static void observed_destroy(void* state){
    destroy_original[I](state);
    destroy_completed[I].fetch_add(1,std::memory_order_release);
}
extern "C" void obs_register_source_s(const obs_source_info* info,size_t size){
    if(size==sizeof(obs_source_info)&&info->destroy){
        for(int i=0;i<2;++i){
            if(std::strcmp(info->id,rt_probe::stats[8+i].id)==0){
                destroy_original[i]=info->destroy;
                auto copy=*info;copy.destroy=i==0?observed_destroy<0>:observed_destroy<1>;
                chain_rt_register(&copy,size);return;
            }
        }
    }
    chain_rt_register(info,size);
}
static bool destroyed(int i,unsigned count){return destroy_completed[i].load(std::memory_order_acquire)>=count;}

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
// Inspect only this fixture process's direct children, including children
// spawned by worker threads. Match the actual executable, not a process name.
static std::vector<pid_t> children_of(const std::filesystem::path& executable){
    std::vector<pid_t> result;
    const auto expected=std::filesystem::canonical(executable);
    for(const auto& task:std::filesystem::directory_iterator("/proc/self/task")){
        std::ifstream children(task.path()/"children");pid_t pid;
        while(children>>pid){
            std::error_code ec;
            auto exe=std::filesystem::canonical("/proc/"+std::to_string(pid)+"/exe",ec);
            if(!ec&&exe==expected)result.push_back(pid);
        }
    }
    std::sort(result.begin(),result.end());result.erase(std::unique(result.begin(),result.end()),result.end());
    return result;
}
struct PidWatch{
    int fd=-1;
    explicit PidWatch(pid_t pid):fd(int(syscall(SYS_pidfd_open,pid,0))){}
    ~PidWatch(){if(fd>=0)close(fd);}
    bool exited()const{pollfd p{fd,POLLIN,0};return fd>=0&&poll(&p,1,0)==1&&(p.revents&POLLIN);}
};
int main(int argc,char**argv){
    // module data DAC helper/model RVC helper/model 48k speech order seconds
    if(argc!=10)return 2;
    const std::string order=argv[8];const int seconds=std::atoi(argv[9]);
    const char* lifecycle_env=std::getenv("SOUND_CHAIN_LIFECYCLE");
    const std::string lifecycle=lifecycle_env?lifecycle_env:"";
    if(!lifecycle.empty()&&lifecycle!="waiting"&&lifecycle!="dac"&&lifecycle!="rvc")return 2;
    if((order!="dac-rvc"&&order!="rvc-dac")||seconds<5||seconds>50)return 2;
    std::setvbuf(stdout,nullptr,_IOLBF,0);
    if(!obs_startup("en-US",std::getenv("SOUND_CHAIN_TEST_CONFIG"),nullptr))return 3;
    obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai)){obs_shutdown();return 3;}
    obs_module_t*m=nullptr;
    if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m)){obs_shutdown();return 4;}
    original[0]=rt_probe::stats[8].original;original[1]=rt_probe::stats[9].original;
    if(!original[0]||!original[1]||!destroy_original[0]||!destroy_original[1]){obs_shutdown();return 4;}
    rt_probe::stats[8].original=observe<0>;rt_probe::stats[9].original=observe<1>;
#ifdef SOUND_CHAIN_WITH_SIGHT
    chain_sight::Motion sight;
    if(!lifecycle.empty()||!sight.init()){sight.shutdown();obs_shutdown();return 12;}
#endif
    obs_register_source(&fixture);
    auto*s=obs_source_create(fixture.id,"Native chain",nullptr,nullptr);
    obs_source_t*dac=nullptr,*rvc=nullptr;
    auto cleanup=[&]{
#ifdef SOUND_CHAIN_WITH_SIGHT
        sight.shutdown();
#endif
        if(s){obs_set_output_source(1,nullptr);for(auto*f:{dac,rvc})if(f){obs_source_filter_remove(s,f);obs_source_release(f);}obs_source_dec_active(s);obs_source_release(s);}
        obs_wait_for_destroy_queue();obs_shutdown();
    };
    if(!s){cleanup();return 5;}
    obs_set_output_source(1,s);obs_source_set_audio_mixers(s,1);obs_source_inc_active(s);obs_source_set_audio_active(s,true);obs_source_set_async_unbuffered(s,true);
    auto make=[&](bool is_dac){
        auto*d=obs_data_create();obs_data_set_string(d,"helper",argv[is_dac?3:5]);obs_data_set_string(d,"model",argv[is_dac?4:6]);obs_data_set_double(d,"mix",0);
        if(is_dac)obs_data_set_double(d,"quality",9);
        auto*f=obs_source_create(is_dac?"lll.sound.dac44_filter":"lll.sound.stts_rvc_streaming_filter",is_dac?"DAC":"RVC",d,nullptr);
        obs_data_release(d);return f;
    };
    auto add=[&](bool is_dac){auto*f=make(is_dac);if(f)obs_source_filter_add(s,f);return f;};
    // Hold the test's own private lease before either worker is created.
    // This exercises cancellation without loading either CUDA model.
    int blocker=-1;
    if(lifecycle=="waiting"){
        const char* root=std::getenv("LLL_GPU_INIT_LOCK_DIR");
        if(!root||std::string_view(root).find("/tmp/sound-chain-")!=0){cleanup();return 5;}
        auto path=std::filesystem::path(root)/"lll-gpu-init-v1.lock";
        blocker=open(path.c_str(),O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
        if(blocker<0||flock(blocker,LOCK_EX|LOCK_NB)){if(blocker>=0)close(blocker);cleanup();return 5;}
    }
    // Both workers are started before waiting: actual common lease contention.
    if(order=="dac-rvc"){dac=add(true);rvc=add(false);}else{rvc=add(false);dac=add(true);}
    if(!dac||!rvc){cleanup();if(blocker>=0)close(blocker);return 5;}
    if(lifecycle=="waiting"){
        bool parked=false;
        for(int i=0;i<200;++i){
            if(read(dac,true).status=="waiting_gpu"&&read(rvc,false).status=="waiting_gpu"){parked=true;break;}
            std::this_thread::sleep_for(10ms);
        }
        const bool no_children=children_of(argv[3]).empty()&&children_of(argv[5]).empty();
        const auto begin=std::chrono::steady_clock::now();
        for(auto**f:{&dac,&rvc}){obs_source_filter_remove(s,*f);obs_source_release(*f);*f=nullptr;}
        obs_wait_for_destroy_queue();
        for(int i=0;i<200&&(!destroyed(0,1)||!destroyed(1,1));++i)std::this_thread::sleep_for(10ms);
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        const bool retired=destroyed(0,1)&&destroyed(1,1)&&children_of(argv[3]).empty()&&children_of(argv[5]).empty();
        // The external test lease stays held through both destructions.
        const bool ok=parked&&no_children&&retired&&ms<2000;
        printf("NATIVE_CHAIN_WAIT_CANCEL parked=%d no_children=%d retired=%d retire_ms=%.3f pass=%d\n",parked,no_children,retired,ms,ok);
        cleanup();close(blocker);return ok?0:1;
    }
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
    int first=order=="dac-rvc"?0:1, second=1-first;
    int survivor_id=-1;
    bool transitioning=false;
    auto valid_order=[&]{
        const bool both=observed_count==2&&observed[0]==first&&observed[1]==second;
        const bool single=observed_count==1&&observed[0]==survivor_id;
        return transitioning?(both||single):survivor_id>=0?single:both;
    };
    auto stream=[&](Capture& c,int packets,bool marker,bool silence=false){
        obs_source_add_audio_capture_callback(s,capture,&c);
        for(int k=0;k<packets;++k){
            std::array<float,480> l{},r{};
            if(marker){if(k==0){l[17]=.7f;r[17]=-.35f;}}
            else if(!silence) for(size_t i=0;i<480;++i){l[i]=pcm[(sent+i)%pcm.size()];r[i]=l[i]*.5f;}
            obs_source_audio p{};p.data[0]=reinterpret_cast<uint8_t*>(l.data());p.data[1]=reinterpret_cast<uint8_t*>(r.data());
            p.frames=480;p.speakers=SPEAKERS_STEREO;p.format=AUDIO_FORMAT_FLOAT_PLANAR;p.samples_per_sec=48000;p.timestamp=stamp+sent*1000000000ULL/48000;
            observed_count=0;watching=true;
            timing.measure(10000000,[&]{obs_source_output_audio(s,&p);});
            watching=false;
            if(!valid_order())++order_errors;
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
#ifdef SOUND_CHAIN_WITH_SIGHT
    sight.begin();
#endif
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
#ifdef SOUND_CHAIN_WITH_SIGHT
    const bool sight_ok=sight.end(seconds);
#else
    const bool sight_ok=true;
#endif
    const bool functional=sight_ok&&aligned&&healthy&&!order_errors&&stress.l.size()==size_t(seconds)*48000&&!stress.invalid&&power>1&&diff<1e-6&&
        end_d.hops-da.hops>=seconds*48000/4459-3&&end_r.hops-rb.hops>=seconds*100/15-3;
    printf("NATIVE_CHAIN_STRESS order=%s frames=%zu dac_hops=%lld rvc_hops=%lld energy=%.6f stereo_diff=%.9f pass=%d\n",order.c_str(),stress.l.size(),end_d.hops-da.hops,end_r.hops-rb.hops,power,diff,functional);
    printf("NATIVE_CHAIN_ORDER packets=%llu errors=%zu pass=%d\n",(unsigned long long)(sent/480),order_errors,!order_errors);
    printf("NATIVE_CHAIN_TRACE_WINDOW dac_begin=%lld dac_end=%lld rvc_begin=%lld rvc_end=%lld\n",da.hops,end_d.hops,rb.hops,end_r.hops);
    bool lifecycle_ok=true;
    if(functional&&!lifecycle.empty()){
        const bool remove_dac=lifecycle=="dac";
        auto*& victim=remove_dac?dac:rvc;
        auto* survivor=remove_dac?rvc:dac;
        const auto* victim_exe=argv[remove_dac?3:5];
        const auto* survivor_exe=argv[remove_dac?5:3];
        const auto old=children_of(victim_exe),alive=children_of(survivor_exe);
        if(old.size()!=1||alive.size()!=1){cleanup();return 11;}
        PidWatch removed(old[0]),remaining(alive[0]);
        if(removed.fd<0||remaining.fd<0){cleanup();return 11;}
        const auto before=read(survivor,!remove_dac);
        // Keep sending packets on the single dispatch thread while the
        // management thread removes the filter and drains its destruction.
        auto* retiring=victim;victim=nullptr;
        survivor_id=remove_dac?1:0;transitioning=true;
        std::atomic<bool> done=false;
        const auto retire_start=std::chrono::steady_clock::now();
        double retire_ms=0;
        std::thread manager([&]{
            obs_source_filter_remove(s,retiring);obs_source_release(retiring);
            obs_wait_for_destroy_queue();
            for(int i=0;i<200&&(!destroyed(remove_dac?0:1,1)||!removed.exited());++i)
                std::this_thread::sleep_for(10ms);
            retire_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-retire_start).count();
            done.store(true,std::memory_order_release);
        });
        Capture during;
        for(int i=0;i<30&&!done.load(std::memory_order_acquire);++i)stream(during,10,false);
        manager.join();transitioning=false;
        auto healthy_survivor=[&]{
            auto st=read(survivor,!remove_dac);
            return st.status=="ready"&&st.faults&&!remaining.exited()&&
                children_of(survivor_exe)==alive&&(remove_dac?recovery_clean(survivor):true);
        };
        auto wet_ok=[](const Capture& c,size_t expected){
            double energy=0,diff=0;
            for(size_t i=0;i<c.l.size();++i){energy+=double(c.l[i])*c.l[i];double e=c.l[i]-c.r[i];diff+=e*e;}
            return !c.invalid&&c.l.size()==expected&&c.r.size()==expected&&energy>1&&diff<1e-6;
        };
        Capture single;stream(single,200,false);
        const bool retired=destroyed(remove_dac?0:1,1)&&removed.exited()&&children_of(victim_exe).empty()&&retire_ms<2000;
        const bool survived=healthy_survivor()&&read(survivor,!remove_dac).hops>before.hops&&wet_ok(single,96000);
        auto mix=[](obs_source_t*f,double value){auto*d=obs_source_get_settings(f);obs_data_set_double(d,"mix",value);obs_source_update(f,d);obs_data_release(d);};
        auto dry_check=[&](size_t samples){
            Capture quiet;stream(quiet,200,false,true);
            Capture mark;stream(mark,150,true);
            if(mark.invalid||mark.l.size()!=72000||mark.r.size()!=72000)return false;
            for(size_t i=0;i<mark.l.size();++i)if(mark.l[i]!=(i==samples+17?.7f:0)||mark.r[i]!=(i==samples+17?-.35f:0))return false;
            return true;
        };
        mix(survivor,0);
        const bool single_delay=dry_check(remove_dac?21600:23040);
        mix(survivor,1);Capture settle;stream(settle,200,false);
        // Create the new filter off-chain; feed the surviving worker
        // during cold initialization so no timestamp or packet gap is hidden.
        victim=make(remove_dac);
        bool replacement_ready=false;
        if(victim)for(int i=0;i<450;++i){
            auto st=read(victim,remove_dac);
            if(st.status=="ready"){replacement_ready=true;break;}
            if(st.status=="error")break;
            Capture wait;stream(wait,10,false);
            if(!healthy_survivor())break;
        }
        const auto replacement=children_of(victim_exe);
        const bool replaced=replacement_ready&&replacement.size()==1&&replacement[0]!=old[0];
        if(replacement_ready){
            obs_source_filter_add(s,victim);
            first=survivor_id;second=1-first;survivor_id=-1;
            mix(survivor,0); // newly created victim already has mix=0
        }
        bool combined_delay=false,rewet=false;
        if(replacement_ready){
            combined_delay=dry_check(44640);
            mix(survivor,1);mix(victim,1);
            Capture settle2;stream(settle2,300,false);
            const auto d0=read(dac,true),r0=read(rvc,false);
            Capture final;stream(final,500,false);
            const auto d1=read(dac,true),r1=read(rvc,false);
            rewet=healthy_survivor()&&d1.status=="ready"&&r1.status=="ready"&&d1.faults&&r1.faults&&recovery_clean(rvc)&&
                d1.hops-d0.hops>=50&&r1.hops-r0.hops>=30&&wet_ok(final,240000);
        }else if(victim){obs_source_release(victim);victim=nullptr;obs_wait_for_destroy_queue();}
        lifecycle_ok=retired&&survived&&single_delay&&replaced&&combined_delay&&rewet&&!during.invalid&&during.l.size()==during.r.size()&&!order_errors;
        printf("NATIVE_CHAIN_LIFECYCLE removed=%s old_pid=%d survivor_pid=%d replacement_pid=%d retire_ms=%.3f transition_frames=%zu retired=%d survived=%d single_delay=%d combined_delay=%d rewet=%d order_errors=%zu pass=%d\n",
            lifecycle.c_str(),old[0],alive[0],replacement.size()==1?replacement[0]:-1,retire_ms,during.l.size(),retired,survived,single_delay,combined_delay,rewet,order_errors,lifecycle_ok);
    }
    timing.report(order.c_str());
    const bool rt=rt_probe::report(size_t(seconds+4)*100,{8,9});
    cleanup();printf("NATIVE_CHAIN_PASS=%d\n",functional&&rt&&lifecycle_ok);return functional&&rt&&lifecycle_ok?0:1;
}
