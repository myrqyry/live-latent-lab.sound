#include "framework/gpu-init-admission.hpp"
#include <obs-module.h>
#include <media-io/audio-io.h>
#include "framework/preferences.hpp"
#include "framework/dac_window.hpp"
#include "framework/dac_worker_slot.hpp"
#include "framework/rt_wake.hpp"
#include <thread>
#include <mutex>
#include <memory>
#include <chrono>
#include <sys/socket.h>
#include <sys/wait.h>
#include <spawn.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
extern char** environ;
namespace {
using namespace sound_dac;
using namespace std::chrono_literals;
enum Status{Loading,Ready,Error,Suspended,WaitingGpu};
struct Config {
    std::string helper,model;
    bool operator==(const Config&o)const{return helper==o.helper&&model==o.model;}
};
struct State {
    Pipeline pipeline;
    stts::RtWake wake;
    std::atomic<bool> stop{false};
    std::atomic<int> status{Loading},codebooks{2};
    std::atomic<float> mix{1},ms{0};
    // Publish all edit controls in one word to avoid torn parameter sets.
    std::atomic<uint64_t> token_effect{uint64_t(42)<<16};
    std::atomic<uint32_t> applied_effect{0};
    std::atomic<uint64_t> revision{0},hops{0},activity{0};
    std::atomic<int> idle_seconds{30},worker_pid{0};
    std::mutex mutex;
    Config config;
    std::thread worker;
    bool started=false;
    uint64_t expected=0;
};
using sound_codec::gpu_slot;
class Child {
    State&s;uint64_t rev;int fd=-1;pid_t pid=0;uint32_t seq=0;
    bool transfer(void*ptr,size_t n,bool write,std::chrono::steady_clock::time_point deadline,bool warm){
        auto*p=static_cast<char*>(ptr);
        while(n&&!s.stop.load()&&s.revision.load()==rev&&(warm||!s.pipeline.failed())&&std::chrono::steady_clock::now()<deadline){
            pollfd e{fd,short(write?POLLOUT:POLLIN),0};
            int z=poll(&e,1,10);if(z<0&&errno==EINTR)continue;if(z<0)return false;if(!z)continue;
            if(!(e.revents&(write?POLLOUT:POLLIN)))return false;
            auto m=write?send(fd,p,n,MSG_NOSIGNAL|MSG_DONTWAIT):recv(fd,p,n,MSG_DONTWAIT);
            if(m<0&&(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK))continue;
            if(m<=0)return false;p+=m;n-=size_t(m);
        }
        return n==0;
    }
public:
    Child(State&state,uint64_t revision):s(state),rev(revision){}
    ~Child(){
        if(fd>=0)close(fd);
        if(pid>0){int status;pid_t n;do{n=waitpid(pid,&status,WNOHANG);}while(n<0&&errno==EINTR);
            if(n==0){kill(pid,SIGKILL);do{n=waitpid(pid,&status,0);}while(n<0&&errno==EINTR);}}
        s.worker_pid=0;
    }
    void start(const Config&c){
        namespace fs=std::filesystem;
        if(!fs::path(c.helper).is_absolute()||!fs::is_regular_file(c.helper)||!fs::path(c.model).is_absolute()||!fs::is_regular_file(c.model))
            throw std::runtime_error("Select native helper and DAC model");
        int fds[2];if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,fds))throw std::runtime_error("DAC socketpair");
        fd=fds[0];struct Close{int fd;~Close(){close(fd);}} other{fds[1]};
        if(fd<3||other.fd<3)throw std::runtime_error("DAC invalid socket");
        posix_spawn_file_actions_t a;
        if(posix_spawn_file_actions_init(&a))throw std::runtime_error("DAC spawn init");
        struct Actions{posix_spawn_file_actions_t*p;~Actions(){posix_spawn_file_actions_destroy(p);}} cleanup{&a};
        if(posix_spawn_file_actions_adddup2(&a,other.fd,0)||posix_spawn_file_actions_addopen(&a,1,"/dev/null",O_WRONLY,0)||posix_spawn_file_actions_adddup2(&a,1,2))
            throw std::runtime_error("DAC spawn setup");
        std::vector<std::string> env;
        for(char**p=environ;*p;++p){
            std::string e=*p;
            if(e.rfind("LD_LIBRARY_PATH=",0)&&e.rfind("LD_PRELOAD=",0)&&e.rfind("LD_AUDIT=",0))env.push_back(std::move(e));
        }
        env.emplace_back("LD_LIBRARY_PATH=" SOUND_DAC_LIB_DIR);
        std::vector<char*> ep;for(auto&e:env)ep.push_back(e.data());ep.push_back(nullptr);
        std::array<std::string,3> args{c.helper,c.model,"vulkan"};
        std::array<char*,4> argv{args[0].data(),args[1].data(),args[2].data(),nullptr};
        if(posix_spawn(&pid,args[0].c_str(),&a,nullptr,argv.data(),ep.data())){pid=0;throw std::runtime_error("DAC spawn failed");}
        s.worker_pid=int(pid);
    }
    void convert(const std::array<float,window>&input,uint32_t q,bool warm,std::array<float,window>&out,TokenEffect edit={}){
        Request r{magic,++seq,uint32_t(window),q,edit.mode,edit.amount,edit.seed};Reply reply{};
        auto end=std::chrono::steady_clock::now()+(warm?40s:150ms);
        if(!transfer(&r,sizeof r,true,end,warm)||!transfer(const_cast<float*>(input.data()),sizeof(input),true,end,warm)||
           !transfer(&reply,sizeof reply,false,end,warm)||reply.magic!=magic||reply.sequence!=r.sequence||reply.status||reply.frames!=window||
           !transfer(out.data(),sizeof(out),false,end,warm)||
           !std::all_of(out.begin(),out.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1.f;}))
            throw std::runtime_error("DAC worker failed or exceeded deadline");
    }
};
void run(State*s){
    while(!s->stop.load()){
        Config c;uint64_t rev;
        {std::lock_guard lock(s->mutex);c=s->config;rev=s->revision.load();s->status=Loading;}
        bool suspend=false;uint64_t suspended_at=0;
        try{
            // Contention is not a model fault. Park the worker (never the
            // audio callback) without spawning a competing native session.
            std::unique_lock slot(gpu_slot,std::defer_lock);
            while(!slot.try_lock()){
                {std::lock_guard lock(s->mutex);
                    if(s->stop.load()||s->revision.load()!=rev)break;
                    s->status=WaitingGpu;
                }
                std::this_thread::sleep_for(50ms);
            }
            {std::lock_guard lock(s->mutex);
                if(s->stop.load()||s->revision.load()!=rev)continue;
                s->status=Loading;
            }
            lll_gpu_init::Lease admission;
            for(;;){
                if(s->stop.load()||s->revision.load()!=rev)break;
                const auto admitted=admission.try_acquire();
                if(admitted==lll_gpu_init::Admission::acquired)break;
                if(admitted!=lll_gpu_init::Admission::busy)throw std::runtime_error(lll_gpu_init::error(admitted));
                {std::lock_guard lock(s->mutex);
                    if(s->stop.load()||s->revision.load()!=rev)break;
                    s->status=WaitingGpu;
                }
                std::this_thread::sleep_for(50ms);
            }
            {std::lock_guard lock(s->mutex);
                if(s->stop.load()||s->revision.load()!=rev)continue;
                s->status=Loading;
            }
            Child worker(*s,rev);worker.start(c);
            std::array<float,window> warm{},decoded{};
            for(size_t i=0;i<warm.size();++i)warm[i]=.12f*std::sin(6.2831853*220*i/48000.);
            // Prewarm both codebook modes, then demand real processing headroom.
            for(unsigned q:{2u,1u})worker.convert(warm,q,true,decoded);
            for(unsigned q:{2u,1u}){
                auto t=std::chrono::steady_clock::now();worker.convert(warm,q,true,decoded);
                if(std::chrono::steady_clock::now()-t>std::chrono::milliseconds(warm_budget_ms))throw std::runtime_error("DAC warm processing too slow for live audio");
                if(std::none_of(decoded.begin(),decoded.end(),[](float v){return std::abs(v)>.001f;}))throw std::runtime_error("DAC warm output silent");
            }
            admission.release(); // Cold load and warmup only; inference remains concurrent.
            Window input;
            stts::CodecOverlap stitch(hop,context,overlap);
            std::array<float,first> l{},r{};std::array<float,hop> out{};
            {std::lock_guard lock(s->mutex);
                if(s->stop.load()||s->revision.load()!=rev)continue;
                if(!s->pipeline.restart())throw std::runtime_error("DAC restart failed");
                s->status=Ready;
            }
            auto last_activity=std::chrono::steady_clock::now();
            auto seen=s->activity.load();
            while(!s->stop.load()&&s->revision.load()==rev&&!s->pipeline.failed()){
                const auto now=std::chrono::steady_clock::now();
                const auto activity=s->activity.load();
                if(activity!=seen){seen=activity;last_activity=now;}
                const auto idle=s->idle_seconds.load();
                if(idle>0&&now-last_activity>=std::chrono::seconds(idle)){
                    // Commit a suspended epoch only if no new callback has
                    // been observed. A racing callback wakes the next loop.
                    if(s->activity.load()==seen){
                        suspended_at=seen;suspend=true;s->pipeline.fail();break;
                    }
                }
                auto ticket=s->wake.sequence();auto n=input.needed();
                if(!s->pipeline.worker_prepare()||!s->pipeline.read(l.data(),r.data(),n)){
                    s->wake.wait(ticket,100);continue;
                }
                auto t=std::chrono::steady_clock::now();
                const auto packed=s->token_effect.load();
                TokenEffect edit{uint32_t(packed&255),uint32_t((packed>>8)&255),uint32_t(packed>>16)};
                worker.convert(input.push(l.data(),r.data(),n),uint32_t(s->codebooks.load()),false,decoded,edit);
                if(!stitch.push(decoded.data(),decoded.size(),out.data())||!s->pipeline.write(out.data()))break;
                s->ms=float(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());s->applied_effect=edit.mode;++s->hops;
            }
        }catch(const std::exception&e){if(!s->stop.load()&&s->revision.load()==rev)blog(LOG_WARNING,"[Sound DAC] %s",e.what());}
        catch(...){if(!s->stop.load())blog(LOG_WARNING,"[Sound DAC] unknown error");}
        if(s->stop.load())return;
        {
            std::lock_guard lock(s->mutex);
            if(s->revision.load()!=rev)continue;
            s->pipeline.fail();s->status=suspend?Suspended:Error;
        }
        if(suspend){
            // The Child and GPU slot are already destroyed/released.
            // Activity uses a separate sequence, so no lost wake if audio
            // arrives between the idle decision and publishing Suspended.
            while(!s->stop.load()&&s->revision.load()==rev&&
                  s->activity.load()==suspended_at&&s->idle_seconds.load()>0){
                auto ticket=s->wake.sequence();
                if(s->activity.load()==suspended_at)s->wake.wait(ticket,100);
            }
            continue;
        }

        // Fail to aligned dry; retry only by explicit action or model change.
        while(!s->stop.load()&&s->revision.load()==rev){auto ticket=s->wake.sequence();if(!s->stop.load()&&s->revision.load()==rev)s->wake.wait(ticket,100);}
    }
}
const char* name(void*){return "lll.sound Neural Codec (DAC)";}
void defaults(obs_data_t*d){
    // The normal installed helper is discoverable without a manual file picker.
    char* helper=obs_module_file("dac-native/sound-dac-native");
    if(helper){obs_data_set_default_string(d,"helper",helper);bfree(helper);}
    obs_data_set_default_int(d,"codebooks",2);obs_data_set_default_double(d,"mix",1);obs_data_set_default_int(d,"token_mode",0);obs_data_set_default_int(d,"token_scatter",25);obs_data_set_default_int(d,"token_hold",4);obs_data_set_default_int(d,"token_seed",42);obs_data_set_default_int(d,"idle_seconds",30);}
void update(void*ptr,obs_data_t*d){
    auto*s=static_cast<State*>(ptr);s->idle_seconds=int(std::clamp<int64_t>(obs_data_get_int(d,"idle_seconds"),0,600));s->codebooks=int(std::clamp<int64_t>(obs_data_get_int(d,"codebooks"),1,2));
    auto mode=uint64_t(std::clamp<int64_t>(obs_data_get_int(d,"token_mode"),0,4));
    auto amount=uint64_t(mode>=2?std::clamp<int64_t>(obs_data_get_int(d,"token_hold"),2,8):std::clamp<int64_t>(obs_data_get_int(d,"token_scatter"),0,100));
    auto seed=uint64_t(std::clamp<int64_t>(obs_data_get_int(d,"token_seed"),0,2147483647));
    s->token_effect=mode|(amount<<8)|(seed<<16);
    double mix=obs_data_get_double(d,"mix");s->mix=std::isfinite(mix)?float(std::clamp(mix,0.,1.)):0;
    Config next{sound_preferences::runtime_value(d,"dac_helper","helper"),obs_data_get_string(d,"model")};
    std::lock_guard lock(s->mutex);
    if(!s->revision.load()||!(next==s->config)){
        s->pipeline.fail();s->config=std::move(next);++s->revision;s->status=Loading;s->wake.notify();
    }
}
bool retry(obs_properties_t*,obs_property_t*,void*ptr){
    auto*s=static_cast<State*>(ptr);if(!s)return false;std::lock_guard lock(s->mutex);
    s->pipeline.fail();++s->revision;s->status=Loading;s->wake.notify();return true;
}
obs_properties_t* props(void*ptr){
    auto*p=obs_properties_create();
    obs_properties_add_path(p,"helper","Native DAC worker",OBS_PATH_FILE,"All files (*.*)",sound_preferences::directory(true).c_str());
    sound_preferences::hide_managed_runtime(p,"dac_helper","helper");
    obs_properties_add_path(p,"model","DAC speech GGUF",OBS_PATH_FILE,"GGUF (*.gguf)",sound_preferences::model_directory("dac","DAC").c_str());
    auto*q=obs_properties_add_list(p,"codebooks","Codebooks",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(q,"1 — stronger compression",1);obs_property_list_add_int(q,"2 — full model",2);
    auto* mode=obs_properties_add_list(p,"token_mode","Token effect",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(mode,"None",0);obs_property_list_add_int(mode,"Scatter (residual codebook)",1);obs_property_list_add_int(mode,"Hold (stepped tokens)",2);
    obs_property_list_add_int(mode,"Freeze (captured token loop)",3);obs_property_list_add_int(mode,"Reverse (token groups)",4);
    obs_properties_add_int_slider(p,"token_scatter","Scatter density (%)",0,100,1);
    obs_properties_add_int_slider(p,"token_hold","Token group length (13.3 ms steps)",2,8,1);
    obs_properties_add_int(p,"token_seed","Scatter seed",0,2147483647,1);
    obs_properties_add_float_slider(p,"mix","Wet / dry",0,1,.01);
    obs_properties_add_int(p,"idle_seconds","Unload after no audio (seconds; 0 = keep loaded)",0,600,1);
    const std::string note="Experimental 48 kHz mono/stereo host, mono wet, Vulkan requested, warm-speed gated. "+std::to_string(delay_ms)+" ms fixed delay after first readiness. Occupied GPU slot waits dry; slow/failed worker restores delayed dry. No cloud fallback. Retry actual failures explicitly.";
    obs_properties_add_text(p,"note",note.c_str(),OBS_TEXT_INFO);
    obs_properties_add_button2(p,"retry","Retry model",retry,ptr);return p;
}
void snapshot(void*ptr,calldata_t*d){
    auto*s=static_cast<State*>(ptr);auto status=s->status.load();
    calldata_set_string(d,"status",status==Loading?"loading":status==WaitingGpu?"waiting_gpu":status==Suspended?"suspended":status==Ready&&!s->pipeline.failed()?"ready":"error");
    calldata_set_int(d,"hops",s->hops.load());calldata_set_float(d,"processing_ms",s->ms.load());calldata_set_int(d,"delay_ms",delay_ms);calldata_set_int(d,"applied_token_mode",s->applied_effect.load());
}
void worker_snapshot(void*ptr,calldata_t*d){
    auto*s=static_cast<State*>(ptr);
    calldata_set_int(d,"pid",s->worker_pid.load());
}
void* create(obs_data_t*d,obs_source_t*source){
    auto*a=obs_get_audio();if(!a||audio_output_get_sample_rate(a)!=48000)return nullptr;
    auto ch=audio_output_get_channels(a);if(ch!=1&&ch!=2)return nullptr;
    try{
        auto s=std::make_unique<State>();update(s.get(),d);
        s->worker=std::thread(run,s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void mqr_inference_recovery_v1(in bool execute, in int revision, in bool confirm, out bool available, out bool clear_required, out int current_revision, out bool accepted)",[](void*data,calldata_t*c){
            auto*s=static_cast<State*>(data);std::lock_guard lock(s->mutex);
            const auto rev=s->revision.load();
            const bool available=!s->stop.load()&&s->status.load()==Error;
            const bool accepted=available&&calldata_bool(c,"execute")&&calldata_int(c,"revision")==static_cast<long long>(rev);
            calldata_set_bool(c,"available",available);calldata_set_bool(c,"clear_required",false);calldata_set_int(c,"current_revision",rev);calldata_set_bool(c,"accepted",accepted);
            if(accepted){s->pipeline.fail();++s->revision;s->status=Loading;s->wake.notify();}
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_dac_native_v1(out string status, out int hops, out float processing_ms, out int delay_ms, out int applied_token_mode)",snapshot,s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_dac_worker_v1(out int pid)",worker_snapshot,s.get());
        return s.release();
    }catch(...){return nullptr;}
}
void destroy(void*ptr){auto*s=static_cast<State*>(ptr);s->stop=true;s->wake.notify();if(s->worker.joinable())s->worker.join();delete s;}
obs_audio_data* audio(void*ptr,obs_audio_data*a){
    auto*s=static_cast<State*>(ptr);if(!a||!a->data[0]||!a->frames)return a;
    s->activity.fetch_add(1);
    if(s->status.load()==Suspended)s->wake.notify();
    if(!s->started){if(s->status.load()!=Ready)return a;s->started=true;}
    const bool failed=s->pipeline.failed();
    if(s->expected&&(a->timestamp>s->expected?a->timestamp-s->expected:s->expected-a->timestamp)>80000000){
        s->pipeline.fail();
        s->pipeline.clear_dry_history();
    }
    s->expected=a->timestamp+uint64_t(a->frames)*1000000000/48000;
    s->pipeline.process(reinterpret_cast<float*>(a->data[0]),reinterpret_cast<float*>(a->data[1]),a->frames,s->mix.load());
    if((!failed&&s->pipeline.failed())||s->pipeline.input_ready())s->wake.notify();
    return a;
}
}
void register_sound_dac(){
    obs_source_info x{};x.id="lll.sound.dac_filter";x.type=OBS_SOURCE_TYPE_FILTER;x.output_flags=OBS_SOURCE_AUDIO;
    x.get_name=name;x.create=create;x.destroy=destroy;x.get_defaults=defaults;x.get_properties=props;x.update=update;x.filter_audio=audio;
    obs_register_source(&x);
}
