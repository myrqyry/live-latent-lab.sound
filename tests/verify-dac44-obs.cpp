#include <obs.h>
#include <util/platform.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <chrono>
#include <thread>
#include <string>
#include <vector>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <cstdlib>
#include <signal.h>
#include <cerrno>
#include <sys/file.h>
#include <sys/syscall.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <filesystem>
#ifdef SOUND_RT_PROBE
#include "rt-callback-probe.hpp"
#endif
using namespace std::chrono_literals;
struct Capture{std::mutex mutex;std::vector<float> l,r;bool invalid=false;uint64_t last=0;};
static void capture(void*p,obs_source_t*,const audio_data*a,bool){
    auto&s=*static_cast<Capture*>(p);std::lock_guard lock(s.mutex);
    if(!a->data[0]||!a->data[1]||a->timestamp<s.last){s.invalid=true;return;}s.last=a->timestamp;
    auto*l=reinterpret_cast<const float*>(a->data[0]);auto*r=reinterpret_cast<const float*>(a->data[1]);
    for(unsigned i=0;i<a->frames;++i){
        if(!std::isfinite(l[i])||!std::isfinite(r[i])||std::abs(l[i])>1||std::abs(r[i])>1)s.invalid=true;
        s.l.push_back(l[i]);s.r.push_back(r[i]);
    }
}
static const char* name(void*){return "DAC fixture";}
static void* create(obs_data_t*,obs_source_t*){return reinterpret_cast<void*>(1);}
static void destroy(void*){}
static obs_source_info fixture={.id="dac_fixture",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_AUDIO,.get_name=name,.create=create,.destroy=destroy};
struct Status{std::string name;long long hops=0;double ms=0;int mode=0,delay=0,pid=0;};
static Status read(obs_source_t*f){
    calldata_t a{};Status s;
    if(proc_handler_call(obs_source_get_proc_handler(f),"sound_dac44_native_v1",&a)){
        s.name=calldata_string(&a,"status");s.hops=calldata_int(&a,"hops");s.ms=calldata_float(&a,"processing_ms");s.mode=int(calldata_int(&a,"applied_latent_mode"));s.delay=int(calldata_int(&a,"delay_ms"));
    }
    calldata_free(&a);
    calldata_t worker{};
    if(proc_handler_call(obs_source_get_proc_handler(f),"sound_dac44_worker_v1",&worker))
        s.pid=int(calldata_int(&worker,"pid"));
    calldata_free(&worker);return s;
}
int main(int argc,char**argv){
    if((argc!=6&&argc!=7)||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 3;
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
    v.base_width=v.output_width=64;v.base_height=v.output_height=64;v.output_format=VIDEO_FORMAT_RGBA;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
    obs_module_t*m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
    obs_register_source(&fixture);
    auto*s=obs_source_create("dac_fixture","DAC input",nullptr,nullptr);auto*d=obs_data_create();
    obs_data_set_string(d,"helper",argv[3]);obs_data_set_string(d,"model",argv[4]);obs_data_set_double(d,"quality",9);
    const bool optimized_profile=std::getenv("SOUND_DAC44_TEST_OPTIMIZED_PROFILE")!=nullptr;
    // No opt-in setting: a prepared directory must choose the fast profile.
    const bool idle_test=std::getenv("SOUND_DAC44_IDLE_TEST")!=nullptr;
    if(idle_test)obs_data_set_int(d,"idle_seconds",2);
    int admission_fd=-1;
    std::filesystem::path admission_dir;
    if(std::getenv("SOUND_GPU_INIT_LOCK_TEST")){
        char tmp[]="/tmp/sound-gpu-admission-XXXXXX";
        if(!mkdtemp(tmp))return 20;
        admission_dir=tmp;setenv("LLL_GPU_INIT_LOCK_DIR",tmp,1);
        admission_fd=open((admission_dir/"lll-gpu-init-v1.lock").c_str(),O_CREAT|O_RDWR|O_CLOEXEC,0600);
        if(admission_fd<0||flock(admission_fd,LOCK_EX|LOCK_NB))return 21;
    }
    auto*f=obs_source_create("lll.sound.dac44_filter","DAC test",d,nullptr);if(!s||!f)return 5;
    if(optimized_profile){
        calldata_t profile{};
        const bool automatic=proc_handler_call(obs_source_get_proc_handler(f),"sound_dac44_native_v1",&profile)&&calldata_bool(&profile,"optimized_live");
        calldata_free(&profile);
        std::printf("DAC44_AUTOMATIC_PROFILE selected=%d PASS=%d\n",automatic,automatic);
        if(!automatic)return 42;
    }
    obs_source_filter_add(s,f);obs_set_output_source(1,s);obs_source_set_audio_mixers(s,1);obs_source_set_audio_active(s,true);obs_source_inc_active(s);obs_source_set_async_unbuffered(s,true);
    auto*props=obs_source_properties(f);bool picker=props&&obs_properties_get(props,"quality")&&obs_properties_get(props,"mix")&&obs_properties_get(props,"latent_mode")&&obs_properties_get(props,"freeze_length")&&obs_properties_get(props,"freeze_amount");if(props)obs_properties_destroy(props);
    if(admission_fd>=0){
        Status blocked;
        for(int i=0;i<80;++i){blocked=read(f);if(blocked.name=="waiting_gpu"||blocked.pid>0||blocked.name=="error")break;std::this_thread::sleep_for(25ms);}
        const bool waiting=blocked.name=="waiting_gpu"&&blocked.pid==0;
        close(admission_fd);admission_fd=-1;
        if(!waiting){std::printf("SOUND_SHARED_GPU_INIT waiting=0 PASS=0\n");return 22;}
    }
    Status state;
    for(int i=0;i<1600;++i){state=read(f);if(state.name=="ready"||state.name=="error")break;std::this_thread::sleep_for(25ms);}
    if(state.name!="ready"){std::printf("DAC44_OBS init=%s\n",state.name.c_str());return 6;}
    if(!admission_dir.empty()){
        int fd=open((admission_dir/"lll-gpu-init-v1.lock").c_str(),O_RDWR|O_CLOEXEC);
        const bool released=fd>=0&&flock(fd,LOCK_EX|LOCK_NB)==0;
        if(fd>=0)close(fd);
        std::printf("SOUND_SHARED_GPU_INIT waiting=1 ready=1 released=%d PASS=%d\n",released,released);
        obs_set_output_source(1,nullptr);obs_source_filter_remove(s,f);obs_source_release(f);obs_source_release(s);obs_data_release(d);obs_wait_for_destroy_queue();obs_shutdown();
        std::filesystem::remove_all(admission_dir);return released?0:23;
    }
    if(std::getenv("SOUND_DAC_HANDOFF_TEST")){
        obs_data_set_int(d,"idle_seconds",0);obs_source_update(f,d);
        auto* waiting=obs_source_create("lll.sound.dac44_filter","Waiting codec",d,nullptr);
        auto* cancelled=obs_source_create("lll.sound.dac44_filter","Cancelled codec",d,nullptr);
        auto wait_for=[&](obs_source_t* target,const char* expected){
            Status st;
            for(int i=0;i<1600;++i){st=read(target);if(st.name==expected||st.name=="error")break;std::this_thread::sleep_for(25ms);}
            return st;
        };
        auto w=wait_for(waiting,"waiting_gpu"),c=wait_for(cancelled,"waiting_gpu");
        const bool parked=w.name=="waiting_gpu"&&w.pid==0&&c.name=="waiting_gpu"&&c.pid==0&&read(f).pid==state.pid;
        const auto begin=std::chrono::steady_clock::now();
        obs_source_release(cancelled);obs_wait_for_destroy_queue();
        const bool cancelled_promptly=std::chrono::steady_clock::now()-begin<2s;
        obs_set_output_source(1,nullptr);obs_source_filter_remove(s,f);obs_source_release(f);obs_wait_for_destroy_queue();
        auto resumed=wait_for(waiting,"ready");
        const bool handed_off=resumed.name=="ready"&&resumed.pid>0&&resumed.pid!=state.pid&&kill(state.pid,0)==-1&&errno==ESRCH;
        const bool ok=parked&&cancelled_promptly&&handed_off;
        std::printf("DAC_GPU_HANDOFF parked=%d cancelled=%d resumed=%d PASS=%d\n",parked,cancelled_promptly,handed_off,ok);
        obs_source_release(waiting);obs_source_release(s);obs_data_release(d);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
    }
    if(std::getenv("SOUND_EXPECT_AUDIO_PRIORITY")){
        const char* root=std::getenv("LLL_GPU_INIT_LOCK_DIR");
        int fd=root?open((std::filesystem::path(root)/"lll-gpu-init-v1.lock").c_str(),O_RDWR|O_CLOEXEC):-1;
        const bool held=fd>=0&&flock(fd,LOCK_EX|LOCK_NB)!=0&&(errno==EWOULDBLOCK||errno==EAGAIN);
        if(fd>=0)close(fd);
        std::printf("DAC_AUDIO_PRIORITY held=%d PASS=%d\n",held,held);
        std::fflush(stdout);
        if(!held){
            obs_set_output_source(1,nullptr);obs_source_filter_remove(s,f);obs_source_release(f);
            obs_source_release(s);obs_data_release(d);obs_wait_for_destroy_queue();obs_shutdown();return 24;
        }
    }
    const int expected_delay=argc==7?std::stoi(argv[6]):480;
    if(state.delay!=expected_delay){
        std::printf("DAC_DELAY expected=%d actual=%d PASS=0\n",expected_delay,state.delay);
        obs_set_output_source(1,nullptr);obs_source_filter_remove(s,f);obs_source_release(f);obs_source_release(s);obs_data_release(d);obs_wait_for_destroy_queue();obs_shutdown();return 8;
    }
    std::ifstream in(argv[5],std::ios::binary);std::vector<float>pcm;float value;
    while(in.read(reinterpret_cast<char*>(&value),4))pcm.push_back(value);
    if(pcm.size()<48000)return 7;
    auto wall=std::chrono::steady_clock::now();auto stamp=os_gettime_ns();uint64_t sent=0;
    auto stream=[&](Capture& c,int blocks){
        obs_source_add_audio_capture_callback(s,capture,&c);
        for(int k=0;k<blocks;++k){
            std::array<float,480>l{},r{};
            for(size_t i=0;i<l.size();++i){l[i]=pcm[(sent+i)%pcm.size()];r[i]=l[i]*.5f;}
            obs_source_audio a{};a.data[0]=reinterpret_cast<uint8_t*>(l.data());a.data[1]=reinterpret_cast<uint8_t*>(r.data());
            a.frames=480;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.samples_per_sec=48000;a.timestamp=stamp+sent*1000000000/48000;
            obs_source_output_audio(s,&a);sent+=480;std::this_thread::sleep_until(wall+std::chrono::nanoseconds(sent*1000000000/48000));
        }
        obs_source_remove_audio_capture_callback(s,capture,&c);
    };
    auto rms=[](const Capture&c,bool diff){double power=0;size_t n=0;for(size_t i=48000;i<c.l.size();++i){double v=diff?c.l[i]-c.r[i]:c.l[i];power+=v*v;++n;}return n?std::sqrt(power/n):0.;};
    // Optional sustained test interval; ordinary reconstruction, not Freeze.
    const char* long_run=std::getenv("SOUND_DAC44_STRESS_SECONDS");
    if(long_run){
        const int seconds=std::clamp(std::stoi(long_run),5,120);
        Capture sustained;std::vector<double> times;
        const auto begin=read(f).hops;
        bool healthy=true;
        const bool stress_only=std::getenv("SOUND_DAC44_STRESS_ONLY")!=nullptr;
        if(stress_only){std::puts("DAC_STRESS_READY");std::fflush(stdout);}
        for(int i=0;i<seconds;++i){
            stream(sustained,100);auto st=read(f);
            healthy &= st.name=="ready";
            times.push_back(st.ms);
            if(stress_only){
                std::printf("DAC_STRESS_SAMPLE second=%d hops=%lld ms=%.3f ready=%d\n",i+1,st.hops-begin,st.ms,healthy);
                std::fflush(stdout);
            }
            if(!healthy)break;
        }
        auto st=read(f);
        std::sort(times.begin(),times.end());
        const auto processed=st.hops-begin;
        const bool stable=healthy&&!sustained.invalid&&sustained.l.size()==size_t(seconds)*48000&&
            processed>=seconds*48000/4459-6&&rms(sustained,false)>.005&&rms(sustained,true)<.0001;
        std::printf("DAC_SUSTAINED seconds=%d frames=%zu hops=%lld sampled_median_ms=%.3f sampled_max_ms=%.3f PASS=%d\n",
            seconds,sustained.l.size(),processed,times[times.size()/2],times.back(),stable);
        if(stress_only)std::printf("DAC_STRESS_TRACE_WINDOW begin=%lld end=%lld\n",begin,st.hops);
        if(!stable||stress_only){
            obs_set_output_source(1,nullptr);obs_source_filter_remove(s,f);obs_source_release(f);
            obs_source_release(s);obs_data_release(d);obs_wait_for_destroy_queue();obs_shutdown();return stable?0:9;
        }
    }
    if(const char* fault_mode=std::getenv("SOUND_TRANSPORT_TARGETED_TEST")){
        const bool stall=std::string(fault_mode)=="deadline";
        // For peer closure, send just one packet (below the first read
        // threshold) and confirm process exit before offering a request.
        // SIGKILL alone does not prove socket closure within a deadline.
        Capture warm;stream(warm,stall?50:1);const auto live=read(f);
        const bool ready=live.name=="ready"&&live.pid>0&&(stall?live.hops>0:live.hops==0)&&!warm.invalid;
        int pidfd=-1;
#ifdef SYS_pidfd_open
        if(ready&&!stall)pidfd=int(syscall(SYS_pidfd_open,live.pid,0));
#endif
        bool injected=ready&&(stall||pidfd>=0)&&kill(live.pid,stall?SIGSTOP:SIGKILL)==0;
        if(pidfd>=0){
            pollfd p{pidfd,POLLIN,0};
            injected=injected&&poll(&p,1,200)==1&&(p.revents&POLLIN);
            close(pidfd);
        }
        const auto dry_start=sent;Capture dry;stream(dry,180);const auto state=read(f);
        calldata_t c{};
        const bool called=proc_handler_call(obs_source_get_proc_handler(f),"sound_dac44_transport_failure_v1",&c);
        const char* reason=called?calldata_string(&c,"reason"):nullptr;
        const char* stage=called?calldata_string(&c,"stage"):nullptr;
        const double elapsed=called?calldata_float(&c,"elapsed_ms"):0.;
        const bool classified=reason&&stage&&calldata_int(&c,"sequence")>0&&!calldata_bool(&c,"warm")&&
            std::string(reason)==(stall?"deadline":"peer_closed")&&(!stall||elapsed>=85.);
        bool aligned=dry.l.size()==180*480&&dry.r.size()==dry.l.size()&&!dry.invalid;
        for(size_t i=48000;aligned&&i<dry.l.size();++i){
            const float expected=pcm[(dry_start+i-size_t(state.delay)*48)%pcm.size()];
            aligned=std::abs(dry.l[i]-expected)<1e-6f&&std::abs(dry.r[i]-expected*.5f)<1e-6f;
        }
        const bool ok=injected&&classified&&aligned&&state.name=="error"&&state.pid==0;
        std::printf("DAC44_TARGETED_FAULT expected=%s observed=%s stage=%s elapsed_ms=%.3f injected=%d aligned=%d PASS=%d\n",
            stall?"deadline":"peer_closed",reason?reason:"missing",stage?stage:"missing",elapsed,injected,aligned,ok);
        calldata_free(&c);
        obs_set_output_source(1,nullptr);obs_source_filter_remove(s,f);obs_source_release(f);obs_source_release(s);obs_data_release(d);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:25;
    }
    Capture wet;stream(wet,350);auto before=read(f);
    bool live=before.name=="ready"&&before.hops>=25&&before.ms<92.88&&rms(wet,false)>.005&&rms(wet,true)<.0001&&!wet.invalid;
    obs_data_set_double(d,"quality",2.5);obs_source_update(f,d);Capture one;stream(one,180);auto after=read(f);
    bool codes=after.name=="ready"&&after.hops>=before.hops+12&&rms(one,false)>.005&&rms(one,true)<.0001&&!one.invalid;
    obs_data_set_int(d,"latent_mode",1);obs_data_set_int(d,"freeze_length",4);obs_data_set_int(d,"freeze_amount",100);obs_source_update(f,d);
    Capture frozen;stream(frozen,180);auto freeze_status=read(f);
    bool freeze=freeze_status.name=="ready"&&freeze_status.mode==1&&freeze_status.hops>=after.hops+12&&rms(frozen,false)>.001&&rms(frozen,true)<.0001&&!frozen.invalid;
    obs_data_set_int(d,"freeze_amount",50);obs_source_update(f,d);
    Capture morphed;stream(morphed,180);auto morph_status=read(f);
    bool morph=morph_status.name=="ready"&&morph_status.mode==1&&morph_status.hops>=freeze_status.hops+12&&rms(morphed,false)>.001&&rms(morphed,true)<.0001&&!morphed.invalid;
    obs_data_set_int(d,"latent_mode",0);obs_source_update(f,d);
    Capture ordinary;stream(ordinary,180);auto normal=read(f);
    bool normal_ok=normal.name=="ready"&&normal.mode==0&&normal.hops>=morph_status.hops+12&&rms(ordinary,false)>.005&&!ordinary.invalid;
    const bool recovery_proc=std::getenv("SOUND_RECOVERY_PROC_TEST")!=nullptr;
    const bool killed=normal.pid>0&&kill(normal.pid,SIGKILL)==0;
    const auto dry_start=sent;Capture dry;stream(dry,180);auto failure=read(f);
    bool fallback=killed&&failure.name=="error"&&rms(dry,false)>.005&&rms(dry,true)>.002&&!dry.invalid;
    // Compare settled stereo dry sample-for-sample against the input timeline.
    bool aligned=dry.l.size()==180*480&&dry.r.size()==dry.l.size();
    for(size_t i=48000;aligned&&i<dry.l.size();++i){
        const auto expected=pcm[(dry_start+i-size_t(state.delay)*48)%pcm.size()];
        aligned=std::abs(dry.l[i]-expected)<1e-6f&&std::abs(dry.r[i]-expected*.5f)<1e-6f;
    }
    std::printf("DAC_DELAY expected=%d actual=%d dry_aligned=%d\n",expected_delay,state.delay,aligned);
    if(recovery_proc){
        auto call=[&](bool execute,long long rev,long long* current=nullptr){
            calldata_t c;calldata_init(&c);calldata_set_bool(&c,"execute",execute);calldata_set_int(&c,"revision",rev);calldata_set_bool(&c,"confirm",false);
            const bool called=proc_handler_call(obs_source_get_proc_handler(f),"mqr_inference_recovery_v1",&c);
            if(current)*current=calldata_int(&c,"current_revision");
            const bool ok=called&&(execute?calldata_bool(&c,"accepted"):calldata_bool(&c,"available")&&!calldata_bool(&c,"clear_required"));calldata_free(&c);return ok;
        };
        long long rev=0;const bool available=call(false,0,&rev);const bool stale=!call(true,rev-1);const bool accepted=call(true,rev);const bool duplicate=!call(true,rev);
        const bool ok=killed&&available&&stale&&accepted&&duplicate;
        std::printf("SOUND_RECOVERY_PROC available=%d stale=%d accepted=%d duplicate=%d PASS=%d\n",available,stale,accepted,duplicate,ok);
        fallback=fallback&&ok;
    }else{
    auto* retry_props=obs_source_properties(f);
    auto* retry=obs_properties_get(retry_props,"retry");
    if(retry)obs_property_button_clicked(retry,f);
    obs_properties_destroy(retry_props);
    }
    Capture recovery;
    Status recovered;
    // Keep input moving at the real-time clock throughout model reload.
    // Sleeping without sending packets, then catching up in a burst,
    // can fault the newly restarted pipeline and is not continuous audio.
    for(int i=0;i<24;++i){
        stream(recovery,50);recovered=read(f);
        if(recovered.name=="error")break;
        if(i>=4&&recovered.name=="ready"&&recovered.hops>=normal.hops+12)break;
    }
    std::printf("DAC_RECOVERY status=%s new_hops=%lld frames=%zu\n",recovered.name.c_str(),recovered.hops-normal.hops,recovery.l.size());
    bool restored=recovered.name=="ready"&&recovered.hops>=normal.hops+12&&rms(recovery,false)>.005&&!recovery.invalid;
    if(restored){
        Capture settled;stream(settled,150);
        restored=read(f).name=="ready"&&rms(settled,true)<.0001&&rms(settled,false)>.005&&!settled.invalid;
    }
    bool idle_ok=true;
    if(idle_test&&restored){
        auto resident=read(f);
        obs_data_set_double(d,"mix",0);obs_source_update(f,d);
        Status asleep;
        for(int i=0;i<160;++i){
            std::this_thread::sleep_for(25ms);asleep=read(f);
            if(asleep.name=="suspended")break;
        }
        const bool evicted=resident.pid>0&&asleep.name=="suspended"&&asleep.pid==0&&
            kill(resident.pid,0)==-1&&errno==ESRCH;
        // A real timestamp gap, not a burst of catch-up packets.
        wall=std::chrono::steady_clock::now()-std::chrono::nanoseconds(sent*1000000000/48000);
        stamp=os_gettime_ns()-sent*1000000000/48000;
        const auto start=sent;
        Capture resume;
        Status awake;
        for(int i=0;i<24;++i){
            stream(resume,50);awake=read(f);
            if(awake.name=="error")break;
            if(i>=4&&awake.name=="ready"&&awake.hops>=resident.hops+12)break;
        }
        const size_t delay_samples=size_t(state.delay)*48;
        bool exact=resume.l.size()>=delay_samples+48000&&!resume.invalid;
        for(size_t i=0;exact&&i<resume.l.size();++i){
            const float expected=i<delay_samples?0.f:pcm[(start+i-delay_samples)%pcm.size()];
            exact=std::abs(resume.l[i]-expected)<1e-6f&&std::abs(resume.r[i]-expected*.5f)<1e-6f;
        }
        obs_data_set_double(d,"mix",1);obs_source_update(f,d);
        Capture wet_again;stream(wet_again,180);auto final=read(f);
        const bool resumed=awake.name=="ready"&&awake.pid>0&&awake.pid!=resident.pid&&
            awake.hops>=resident.hops+12&&final.name=="ready"&&rms(wet_again,true)<.0001&&
            rms(wet_again,false)>.005&&!wet_again.invalid;
        obs_data_set_int(d,"idle_seconds",0);obs_source_update(f,d);
        std::this_thread::sleep_for(2500ms);
        const auto retained=read(f);
        const bool keep=retained.name=="ready"&&retained.pid==awake.pid;
        idle_ok=evicted&&exact&&resumed&&keep;
        std::printf("DAC_IDLE_KEEP_LOADED=%d\n",keep);
        std::printf("DAC_IDLE evicted=%d old_pid=%d new_pid=%d dry_exact=%d resumed=%d PASS=%d\n",evicted,resident.pid,awake.pid,exact,resumed,idle_ok);
    }
    bool ok=picker&&live&&codes&&freeze&&morph&&normal_ok&&fallback&&aligned&&restored&&idle_ok;
#ifdef SOUND_RT_PROBE
    ok=rt_probe::report(100,{8})&&ok;
#endif
    std::printf("DAC44_OBS picker=%d live=%d hops=%lld ms=%.3f wet_rms=%.5f stereo_diff=%.5f codebooks=%d freeze=%d morph=%d normal=%d fallback=%d dry_diff=%.5f recovered=%d PASS=%d\n",picker,live,before.hops,before.ms,rms(wet,false),rms(wet,true),codes,freeze,morph,normal_ok,fallback,rms(dry,true),restored,ok);
    obs_set_output_source(1,nullptr);obs_source_filter_remove(s,f);obs_source_release(f);obs_source_release(s);obs_data_release(d);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
