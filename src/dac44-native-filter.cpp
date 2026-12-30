#include "framework/gpu-init-admission.hpp"
#include "framework/audio-pressure.hpp"
#include "framework/gpu-droop-bus.hpp"
#include <obs-module.h>
#include <media-io/audio-io.h>
#include "framework/preferences.hpp"
#include "framework/dac44_live_protocol.hpp"
#include "framework/dac44-transport.hpp"
#include "framework/dac44-hop-trace.hpp"
#include "framework/fixed_delay_mono_pipeline.hpp"
#include "framework/dac_worker_slot.hpp"
#include "framework/rt_wake.hpp"
#include "interop/sound_signal_client.hpp"
#include "runtime/posix-child.hpp"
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
#include <string_view>
extern char** environ;
namespace {
using namespace sound_dac44;
using namespace std::chrono_literals;
enum Status{Loading,Ready,Error,Suspended,WaitingGpu};
// Optional qualification only. Flush after the live loop retires, not
// during processing or from the audio callback. Explicit overflow count.
struct WorkerHopTrace {
    std::unique_ptr<HopTrace<2048>> trace;
    explicit WorkerHopTrace(){
        const char* flag=std::getenv("SOUND_DAC44_HOP_TRACE");
        if(flag&&std::string_view(flag)=="1")trace=std::make_unique<HopTrace<2048>>();
    }
    ~WorkerHopTrace(){
        if(!trace)return;
        for(size_t i=0;i<trace->size();++i){
            const auto& s=(*trace)[i];
            const auto& t=s.transport;
            blog(LOG_INFO,"DAC_HOP_TRACE hop=%llu finished_ns=%llu ms=%.6f sequence=%llu request_ns=%llu sent_ns=%llu header_ns=%llu reply_ns=%llu",
                (unsigned long long)s.hop,(unsigned long long)s.finished_ns,s.ms,
                (unsigned long long)t.sequence,(unsigned long long)t.begin_ns,(unsigned long long)t.sent_ns,
                (unsigned long long)t.header_ns,(unsigned long long)t.end_ns);
        }
        blog(LOG_INFO,"DAC_HOP_TRACE_END count=%zu dropped=%zu",trace->size(),trace->dropped());
    }
};

bool optimized_flag(std::string_view entry){
    return entry.rfind("SOUND_DAC44_LIVE_CROP=",0)==0||entry.rfind("SOUND_DAC44_LIVE_ENCODER=",0)==0||
        entry.rfind("SOUND_DAC44_COMPACT_ARENA=",0)==0||entry.rfind("SOUND_DAC44_SHARED_ARENA=",0)==0;
}
// A prepared model root is the normal fast path. A partial or dangling
// preparation must fail verification, never silently downgrade.
bool prepared_profile(const std::string& model){
    namespace fs=std::filesystem;
    for(const char* name:{"live-crop-v1","live-encoder-v1"}){
        std::error_code ec;
        const auto st=fs::symlink_status(fs::u8path(model)/"split-v1"/name,ec);
        if(fs::exists(st)||(ec&&ec!=std::errc::no_such_file_or_directory))return true;
    }
    return false;
}
struct Config {
    std::string helper,model;
    bool optimized_live=false;
    bool operator==(const Config&o)const{return helper==o.helper&&model==o.model&&optimized_live==o.optimized_live;}
};
struct State {
    stts::FixedDelayMonoPipeline pipeline{max_output,delay_samples,initial_read(),96000,48000,100.f/48000};
    stts::RtWake wake;
    std::atomic<bool> stop{false};
    std::atomic<int> status{Loading};
    std::atomic<float> mix{1},ms{0};
    // Publish all edit controls in one word to avoid torn parameter sets.
    std::atomic<uint64_t> token_effect{900ull|(4ull<<16)|(100ull<<24)};
    std::atomic<uint32_t> applied_effect{0};
    std::atomic<uint64_t> revision{0},hops{0},activity{0};
    std::atomic<uint64_t> timestamp_gaps{0};
    std::atomic<int> idle_seconds{30},worker_pid{0};
    std::mutex mutex;
    Config config;
    struct TransportFailure {
        std::string reason,stage;
        uint64_t sequence=0,bytes=0,revision=0;
        int error=0;
        double elapsed_ms=0;
        bool warm=false;
    } transport_failure;
    std::thread worker;
    bool started=false;
    uint64_t expected=0;
};
using sound_codec::gpu_slot;
class Child {
    State&s;uint64_t rev;int fd=-1;starter::runtime::PosixChild child_;uint32_t seq=0;
    void failure(const char*reason,const char*stage,size_t bytes,int err,TransportClock::time_point begin,bool warm){
        const double elapsed=std::chrono::duration<double,std::milli>(TransportClock::now()-begin).count();
        {
            std::lock_guard lock(s.mutex);
            if(s.stop.load()||s.revision.load()!=rev)return;
            s.transport_failure={reason,stage,seq,bytes,rev,err,elapsed,warm};
        }
        blog(LOG_WARNING,"[Sound DAC44] transport reason=%s stage=%s sequence=%u bytes=%zu errno=%d elapsed_ms=%.3f warm=%d begin_ns=%llu end_ns=%llu",
             reason,stage,seq,bytes,err,elapsed,int(warm),
             (unsigned long long)std::chrono::duration_cast<std::chrono::nanoseconds>(begin.time_since_epoch()).count(),
             (unsigned long long)std::chrono::duration_cast<std::chrono::nanoseconds>(TransportClock::now().time_since_epoch()).count());
    }
public:
    Child(State&state,uint64_t revision):s(state),rev(revision){}
    ~Child(){
        if(fd>=0)close(fd);
        child_.stop({});
        s.worker_pid=0;
    }
    void start(const Config&c){
        namespace fs=std::filesystem;
        if(!fs::path(c.helper).is_absolute()||!fs::is_regular_file(c.helper)||!fs::path(c.model).is_absolute()||!fs::is_directory(c.model))
            throw std::runtime_error("Select native helper and prepared DAC44 model directory");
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
            if(e.rfind("LD_LIBRARY_PATH=",0)&&e.rfind("LD_PRELOAD=",0)&&e.rfind("LD_AUDIT=",0)&&
                (!c.optimized_live||!optimized_flag(e)))env.push_back(std::move(e));
        }
        env.emplace_back("LD_LIBRARY_PATH=" SOUND_DAC44_LIB_DIR);
        // Source-local opt-in overrides inherited flags only for this child.
        // The worker still verifies both exact model manifests before inference.
        if(c.optimized_live){
            env.emplace_back("SOUND_DAC44_LIVE_CROP=1");
            env.emplace_back("SOUND_DAC44_LIVE_ENCODER=1");
            env.emplace_back("SOUND_DAC44_COMPACT_ARENA=1");
            env.emplace_back("SOUND_DAC44_SHARED_ARENA=1");
        }
        std::vector<char*> ep;for(auto&e:env)ep.push_back(e.data());ep.push_back(nullptr);
        std::array<std::string,3> args{c.helper,c.model,"cuda"};
        std::array<char*,4> argv{args[0].data(),args[1].data(),args[2].data(),nullptr};
        pid_t pid=-1;
        if(posix_spawn(&pid,args[0].c_str(),&a,nullptr,argv.data(),ep.data()))throw std::runtime_error("DAC spawn failed");
        child_.adopt(pid);
        s.worker_pid=int(child_.pid());
    }
    void convert(const std::array<float,live_window>&input,bool warm,std::array<float,live_window>&out,Edit edit={},HopTrace<2048>::Transport* trace=nullptr){
        Request r{magic,++seq,uint32_t(live_window),edit.quality,edit.mode,edit.length,edit.amount};Reply reply{};
        const auto begin=TransportClock::now(),end=begin+(warm?40s:85ms);
        auto ns=[](TransportClock::time_point t){return std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count();};
        if(trace){*trace={};trace->sequence=seq;trace->begin_ns=ns(begin);}
        auto cancel=[&]{
            if(s.stop.load()||s.revision.load()!=rev)return TransferCode::cancelled;
            if(!warm&&s.pipeline.failed())return TransferCode::pipeline_failed;
            return TransferCode::ok;
        };
        auto exchange=[&](void*ptr,size_t n,bool write,const char*stage){
            const auto result=transfer_exact(fd,ptr,n,write,end,cancel);
            if(result.code==TransferCode::ok)return;
            if(result.code!=TransferCode::cancelled)
                failure(transfer_name(result.code),stage,result.bytes,result.error,begin,warm);
            throw std::runtime_error("DAC44 transport interrupted");
        };
        exchange(&r,sizeof r,true,"request_header");
        exchange(const_cast<float*>(input.data()),sizeof(input),true,"request_pcm");
        if(trace)trace->sent_ns=ns(TransportClock::now());
        exchange(&reply,sizeof reply,false,"reply_header");
        if(trace)trace->header_ns=ns(TransportClock::now());
        if(const char*reason=reply_error(reply,r.sequence)){
            failure(reason,"reply_header",sizeof reply,0,begin,warm);
            throw std::runtime_error("DAC44 invalid reply");
        }
        exchange(out.data(),sizeof(out),false,"reply_pcm");
        if(trace)trace->end_ns=ns(TransportClock::now());
        if(!std::all_of(out.begin(),out.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1.f;})){
            failure("invalid_pcm","reply_pcm",sizeof(out),0,begin,warm);
            throw std::runtime_error("DAC44 invalid PCM");
        }
    }
};
void run(State*s){
    while(!s->stop.load()){
        Config c;uint64_t rev;
        {std::lock_guard lock(s->mutex);c=s->config;rev=s->revision.load();s->status=Loading;}
        bool suspend=false;uint64_t suspended_at=0;
        const auto in_before=s->pipeline.input_overflows(),under_before=s->pipeline.wet_underruns(),
                   out_before=s->pipeline.wet_overflows(),gaps_before=s->timestamp_gaps.load();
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
            std::array<float,live_window> warm{},decoded{};
            for(size_t i=0;i<warm.size();++i)warm[i]=.12f*std::sin(6.2831853*220*i/44100.);
            // All allowed integer/half-book output selections prewarmed.
            for(unsigned q=100;q<=900;q+=50)worker.convert(warm,true,decoded,{q,0,4,100});
            worker.convert(warm,true,decoded,{900,1,4,100});
            worker.convert(warm,true,decoded);
            for(unsigned q:{100u,150u,900u}){
                auto t=std::chrono::steady_clock::now();worker.convert(warm,true,decoded,{q,0,4,100});
                const auto elapsed=std::chrono::steady_clock::now()-t;
                blog(LOG_INFO,"[Sound DAC44] warm quality=%u elapsed_ms=%.3f optimized=%d limit_ms=75",q,std::chrono::duration<double,std::milli>(elapsed).count(),int(c.optimized_live));
                if(elapsed>75ms)throw std::runtime_error("DAC44 warm processing too slow for live audio");
                if(std::none_of(decoded.begin(),decoded.end(),[](float v){return std::abs(v)>.001f;}))throw std::runtime_error("DAC44 warm output silent");
            }
            // The ordinary repeated warm window cannot exercise partial
            // encoder reuse. Warm the exact shifted-window path before
            // accepting deadline-bound live audio, without changing the
            // original warm checks or live deadline.
            const char* partial_encoder=std::getenv("SOUND_DAC44_LIVE_ENCODER");
            if(c.optimized_live||(partial_encoder&&std::string_view(partial_encoder)=="1")){
                for(size_t i=0;i<4;++i){
                    std::move(warm.begin()+live_hop,warm.end(),warm.begin());
                    for(size_t j=warm.size()-live_hop;j<warm.size();++j)
                        warm[j]=.12f*std::sin(6.2831853*220*(j+(i+1)*live_hop)/44100.);
                    const auto t=std::chrono::steady_clock::now();
                    worker.convert(warm,true,decoded);
                    const auto elapsed=std::chrono::steady_clock::now()-t;
                    blog(LOG_INFO,"[Sound DAC44] shifted warm index=%zu elapsed_ms=%.3f optimized=%d limit_ms=75",i,std::chrono::duration<double,std::milli>(elapsed).count(),int(c.optimized_live));
                    if(i>=2&&elapsed>75ms)
                        throw std::runtime_error("DAC44 partial encoder warm processing too slow for live audio");
                    if(std::none_of(decoded.begin(),decoded.end(),[](float v){return std::abs(v)>.001f;}))
                        throw std::runtime_error("DAC44 partial encoder warm output silent");
                }
            }
            // Opt-in conservative policy: retain admission until the codec
            // child is retired. Destruction order releases it after Child.
            const char* protect=std::getenv("LLL_GPU_AUDIO_PRIORITY");
            if(!protect||std::string_view(protect)!="1")admission.release();
            const char* adaptive=std::getenv("LLL_GPU_ADAPTIVE_CADENCE");
            const bool signal_pressure=lll_gpu_init::adaptive_cadence_enabled(adaptive);
            lll_gpu_init::AudioPressure pressure;
            bool pressure_published=false;
            // Opt-in droop prototype: shared contention field + quality
            // governor. Measured RVQ elasticity is small (~2ms/hop), so
            // this publishes pressure for peers and sheds quality as a
            // minor lever; it is not a deadline rescue by itself.
            const char* droop_env=std::getenv("LLL_GPU_DROOP");
            const bool droop_enabled=droop_env&&std::string_view(droop_env)=="1";
            lll_gpu_droop::DroopBus droop_bus;
            lll_gpu_droop::Governor droop_governor;
            uint32_t droop_applied=900;
            if(droop_enabled&&droop_bus.open())
                blog(LOG_INFO,"[Sound DAC44] GPU droop bus enabled (prototype)");
            WorkerHopTrace hop_trace;
            auto last_hop=std::chrono::steady_clock::now();
            LiveWindow input;
            std::array<float,max_input> l{},r{};std::array<float,max_output> out{};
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
                if(signal_pressure&&now-last_hop>1s){
                    pressure.reset();
                    if(pressure_published)blog(LOG_INFO,"[Sound DAC44] Audio pressure released (idle)");
                    pressure_published=false;
                }
                auto ticket=s->wake.sequence();auto n=input.needed();
                if(!s->pipeline.worker_prepare()||!s->pipeline.read_variable(l.data(),r.data(),n,input.next_needed())){
                    s->wake.wait(ticket,100);continue;
                }
                auto t=std::chrono::steady_clock::now();
                const auto packed=s->token_effect.load();
                Edit edit{uint32_t(packed&1023),uint32_t((packed>>10)&1),uint32_t((packed>>16)&255),uint32_t((packed>>24)&255)};
                if(droop_enabled&&droop_bus.ready()){
                    const double slack=double(s->pipeline.wet_available())/double(delay_samples);
                    edit.quality=droop_governor.update(edit.quality,droop_bus.read(),slack);
                    if(edit.quality!=droop_applied){
                        blog(LOG_INFO,"[Sound DAC44] droop quality=%u slack=%.2f bus=%.2f",edit.quality,slack,droop_bus.read());
                        droop_applied=edit.quality;
                    }
                }
                HopTrace<2048>::Transport transport;
                worker.convert(input.push(l.data(),r.data(),n),false,decoded,edit,hop_trace.trace?&transport:nullptr);
                auto produced=input.render(decoded.data(),decoded.size(),out.data(),out.size());
                if(!s->pipeline.write_variable(out.data(),produced))break;
                last_hop=std::chrono::steady_clock::now();
                const double elapsed=std::chrono::duration<double,std::milli>(last_hop-t).count();
                s->ms=float(elapsed);s->applied_effect=edit.mode;const auto hop=++s->hops;
                if(hop_trace.trace)hop_trace.trace->record(hop,
                    std::chrono::duration_cast<std::chrono::nanoseconds>(last_hop.time_since_epoch()).count(),elapsed,transport);
                if(droop_enabled&&droop_bus.ready())
                    droop_bus.publish(lll_gpu_droop::pressure_for_utilization(elapsed/92.9));
                if(signal_pressure){
                    const bool published=pressure.observe(elapsed);
                    if(published!=pressure_published)
                        blog(LOG_INFO,"[Sound DAC44] Audio pressure %s (%.1f ms hop)",published?"published":"released",elapsed);
                    pressure_published=published;
                }
            }
        }catch(const std::exception&e){if(!s->stop.load()&&s->revision.load()==rev)blog(LOG_WARNING,"[Sound DAC44] %s",e.what());}
        catch(...){if(!s->stop.load())blog(LOG_WARNING,"[Sound DAC44] unknown error");}
        if(s->stop.load())return;
        {
            std::lock_guard lock(s->mutex);
            if(s->revision.load()!=rev)continue;
            if(!suspend){
                blog(LOG_WARNING,"[Sound DAC44] fault epoch revision=%llu input_overflow=%llu wet_underrun=%llu wet_overflow=%llu timestamp_gap=%llu",
                    (unsigned long long)rev,
                    (unsigned long long)(s->pipeline.input_overflows()-in_before),
                    (unsigned long long)(s->pipeline.wet_underruns()-under_before),
                    (unsigned long long)(s->pipeline.wet_overflows()-out_before),
                    (unsigned long long)(s->timestamp_gaps.load()-gaps_before));
            }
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
const char* name(void*){return "lll.sound Neural Codec (DAC44)";}
void defaults(obs_data_t*d){
    // The normal installed helper is discoverable without a manual file picker.
    char* helper=obs_module_file("dac44-native/sound-dac44-native");
    if(helper){obs_data_set_default_string(d,"helper",helper);bfree(helper);}
    obs_data_set_default_double(d,"quality",9);obs_data_set_default_double(d,"mix",1);
    obs_data_set_default_int(d,"latent_mode",0);obs_data_set_default_int(d,"freeze_length",4);
    obs_data_set_default_int(d,"freeze_amount",100);obs_data_set_default_int(d,"idle_seconds",30);
    obs_data_set_default_string(d,"model",sound_preferences::model_directory("dac44","DAC44").c_str());
}
void update(void*ptr,obs_data_t*d){
    auto*s=static_cast<State*>(ptr);s->idle_seconds=int(std::clamp<int64_t>(obs_data_get_int(d,"idle_seconds"),0,600));
    double q=obs_data_get_double(d,"quality");if(!std::isfinite(q))q=9;
    uint64_t quality=uint64_t(std::lround(std::clamp(q,1.,9.)*2))*50;
    auto mode=uint64_t(std::clamp<int64_t>(obs_data_get_int(d,"latent_mode"),0,1));
    auto length=uint64_t(std::clamp<int64_t>(obs_data_get_int(d,"freeze_length"),2,8));
    auto amount=uint64_t(std::clamp<int64_t>(obs_data_get_int(d,"freeze_amount"),0,100));
    s->token_effect=quality|(mode<<10)|(length<<16)|(amount<<24);
    double mix=obs_data_get_double(d,"mix");s->mix=std::isfinite(mix)?float(std::clamp(mix,0.,1.)):0;
    Config next{sound_preferences::runtime_value(d,"dac44_helper","helper"),obs_data_get_string(d,"model")};
    next.optimized_live=obs_data_get_bool(d,"optimized_live")||prepared_profile(next.model);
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
    obs_properties_add_path(p,"helper","Native DAC44 worker",OBS_PATH_FILE,"All files (*.*)",sound_preferences::directory(true).c_str());
    sound_preferences::hide_managed_runtime(p,"dac44_helper","helper");
    obs_properties_add_path(p,"model","Prepared DAC44 model directory",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("dac44","DAC44").c_str());
    obs_properties_add_float_slider(p,"quality","Residual codebook quality",1,9,.5);
    auto* mode=obs_properties_add_list(p,"latent_mode","Latent effect",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(mode,"Live reconstruction",0);obs_property_list_add_int(mode,"Latent freeze / morph",1);
    obs_properties_add_int_slider(p,"freeze_length","Freeze length (11.6 ms frames)",2,8,1);
    obs_properties_add_int_slider(p,"freeze_amount","Morph toward frozen latent (%)",0,100,1);
    obs_properties_add_float_slider(p,"mix","Wet / dry",0,1,.01);
    obs_properties_add_int(p,"idle_seconds","Unload after no audio (seconds; 0 = keep loaded)",0,600,1);
    const std::string note="Prepared crop/partial encoder selected automatically. 48 kHz mono/stereo host, 44.1 kHz neural model, mono wet, CUDA required, prewarmed. "+std::to_string(delay_ms)+" ms fixed delay after first readiness. Occupied GPU slot waits dry; slow/failed worker restores delayed dry. No cloud fallback. Retry actual failures explicitly.";
    obs_properties_add_text(p,"note",note.c_str(),OBS_TEXT_INFO);
    obs_properties_add_button2(p,"retry","Retry model",retry,ptr);return p;
}
void snapshot(void*ptr,calldata_t*d){
    auto*s=static_cast<State*>(ptr);auto status=s->status.load();
    calldata_set_string(d,"status",status==Loading?"loading":status==WaitingGpu?"waiting_gpu":status==Suspended?"suspended":status==Ready&&!s->pipeline.failed()?"ready":"error");
    {std::lock_guard lock(s->mutex);calldata_set_bool(d,"optimized_live",s->config.optimized_live);}
    calldata_set_int(d,"hops",s->hops.load());calldata_set_float(d,"processing_ms",s->ms.load());calldata_set_int(d,"delay_ms",delay_ms);calldata_set_int(d,"applied_latent_mode",s->applied_effect.load());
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
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_dac44_native_v1(out string status, out int hops, out float processing_ms, out int delay_ms, out int applied_latent_mode, out bool optimized_live)",snapshot,s.get());
        sound_signals::register_filter_telemetry(source,[](void*data,calldata_t*c){
            auto*s=static_cast<State*>(data);auto status=s->status.load();
            const char* label=status==Loading?"loading":status==WaitingGpu?"waiting_gpu":status==Suspended?"suspended":status==Ready&&!s->pipeline.failed()?"ready":"error";
            sound_signals::write_filter_telemetry(c,{label,static_cast<int64_t>(s->hops.load()),s->ms.load(),delay_ms,
                static_cast<int64_t>(s->pipeline.input_overflows()),static_cast<int64_t>(s->pipeline.wet_underruns()),
                static_cast<int64_t>(s->pipeline.wet_overflows()),static_cast<int64_t>(s->timestamp_gaps.load())});
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_dac44_worker_v1(out int pid)",worker_snapshot,s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_dac44_pipeline_faults_v1(out int input_overflows, out int wet_underruns, out int wet_overflows, out int timestamp_gaps)",[](void*data,calldata_t*c){
            auto*s=static_cast<State*>(data);
            calldata_set_int(c,"input_overflows",s->pipeline.input_overflows());
            calldata_set_int(c,"wet_underruns",s->pipeline.wet_underruns());
            calldata_set_int(c,"wet_overflows",s->pipeline.wet_overflows());
            calldata_set_int(c,"timestamp_gaps",s->timestamp_gaps.load());
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_dac44_transport_failure_v1(out string reason, out string stage, out int sequence, out int bytes, out int errno_value, out float elapsed_ms, out bool warm, out int revision)",[](void*data,calldata_t*c){
            auto*s=static_cast<State*>(data);std::lock_guard lock(s->mutex);
            const auto&f=s->transport_failure;
            calldata_set_string(c,"reason",f.reason.c_str());calldata_set_string(c,"stage",f.stage.c_str());
            calldata_set_int(c,"sequence",f.sequence);calldata_set_int(c,"bytes",f.bytes);
            calldata_set_int(c,"errno_value",f.error);calldata_set_float(c,"elapsed_ms",f.elapsed_ms);
            calldata_set_bool(c,"warm",f.warm);calldata_set_int(c,"revision",f.revision);
        },s.get());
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
        s->timestamp_gaps.fetch_add(1,std::memory_order_relaxed);
        s->pipeline.fail();
        s->pipeline.clear_dry_history();
    }
    s->expected=a->timestamp+uint64_t(a->frames)*1000000000/48000;
    s->pipeline.process(reinterpret_cast<float*>(a->data[0]),reinterpret_cast<float*>(a->data[1]),a->frames,s->mix.load());
    if((!failed&&s->pipeline.failed())||s->pipeline.input_ready())s->wake.notify();
    return a;
}
}
void register_sound_dac44(){
    obs_source_info x{};x.id="lll.sound.dac44_filter";x.type=OBS_SOURCE_TYPE_FILTER;x.output_flags=OBS_SOURCE_AUDIO;
    x.get_name=name;x.create=create;x.destroy=destroy;x.get_defaults=defaults;x.get_properties=props;x.update=update;x.filter_audio=audio;
    obs_register_source(&x);
}
