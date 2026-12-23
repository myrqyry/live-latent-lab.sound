#include "framework/preferences.hpp"
// Opt-in native RVC. The GPU runtime lives in a private child process.
#include <obs-module.h>
#include "framework/model_links.hpp"
#include <media-io/audio-io.h>
#include "framework/rvc_native_protocol.hpp"
#include "framework/rvc_streaming_host.hpp"
#include "framework/rvc_streaming_protocol.hpp"
#include "framework/rvc_import_job.hpp"
#include "framework/rvc_voice_library.hpp"
#include "framework/rvc_library_preferences.hpp"
#include "framework/rvc_resident_slot.hpp"
#include "framework/rt_wake.hpp"
#include "framework/worker_recovery.hpp"
#include "framework/gpu-init-admission.hpp"
#include "framework/audio-pressure.hpp"
#include "framework/dac44-hop-trace.hpp"
#include "framework/rvc_timing_trace.hpp"
#include "framework/worker_transport.hpp"
#include "interop/sound_signal_client.hpp"
#include "runtime/posix-child.hpp"
#include <new>
#include <string_view>

#include <thread>
#include <chrono>
#include <memory>
#include <mutex>
#include <cstdlib>
#include <cstring>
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
using namespace std::chrono_literals;

enum Status{Loading,Ready,Error,Idle,WaitingGpu};
using rvc_native::Fault;
struct Failure:std::runtime_error{
    Fault code;
    explicit Failure(Fault c):std::runtime_error(rvc_native::fault_code(c)),code(c){}
};
struct Config{
    std::string helper,model;
    bool retrieval_controls=false;
    bool operator==(const Config& o)const{return helper==o.helper&&model==o.model&&retrieval_controls==o.retrieval_controls;}
};
struct State{
    size_t rate;
    rvc_stream::Pipeline pipeline;
    stts::RtWake wake;
    std::atomic<bool> stop{false};
    std::atomic<int> status{Loading},pitch{0};
    std::atomic<int32_t> retrieval{rvc_stream::encode_controls({50,0})},applied_retrieval{-1};
    std::atomic<uint64_t> worker_generation{0};
    std::atomic<Fault> fault{Fault::none},last_pipeline_fault{Fault::none};
    std::atomic<uint64_t> timestamp_gaps{0};
    std::atomic<float> mix{1},ms{0};
    std::atomic<uint64_t> hops{0},retries{0},resident_resets{0},revision{0},activity{0};
    std::atomic<bool> idle_wait{false},pressure_published{false};
    std::atomic<uint64_t> pressure_events{0},pressure_releases{0};
    std::mutex config_mutex;
    Config config,last_ready_config;
    uint64_t last_ready_generation=0; // protected by config_mutex
    std::thread worker;
    obs_source_t* source=nullptr; // non-owning, valid for control callbacks
    rvc_stream::ImportJob import_job,package_check,setup_check,qualification;
    uint64_t package_check_revision=0;
    rvc_stream::LibraryScan library;
    std::string library_note;
    bool started=false;
    uint64_t expected=0;
    explicit State(size_t r):rate(r),pipeline(r){pipeline.fail();}
};
// Lives on the worker, never called from the audio callback. In-flight
// observations raise pressure before a slow socket response completes.
struct RvcPressure {
    State& s;
    const bool enabled;
    lll_gpu_init::AudioPressure pressure{100,75};
    bool raised=false;
    std::chrono::steady_clock::time_point start{},last{};
    explicit RvcPressure(State& state):s(state),enabled([]{
        return lll_gpu_init::adaptive_cadence_enabled(std::getenv("LLL_GPU_ADAPTIVE_CADENCE"));
    }()){}
    ~RvcPressure(){reset();}
    void publish(bool value){
        if(s.pressure_published.exchange(value)==value)return;
        if(value)++s.pressure_events;else ++s.pressure_releases;
        blog(LOG_INFO,"[Sound RVC Stream] Audio pressure %s",value?"published":"released");
    }
    void begin(std::chrono::steady_clock::time_point t){start=t;raised=false;}
    void poll(){
        if(enabled&&!raised&&start!=std::chrono::steady_clock::time_point{}&&
           std::chrono::steady_clock::now()-start>=100ms){
            raised=true;publish(pressure.observe(100));
        }
    }
    void complete(double ms){
        if(!enabled)return;
        last=std::chrono::steady_clock::now();start={};
        publish(pressure.observe(ms));
    }
    void idle(){
        if(enabled&&last!=std::chrono::steady_clock::time_point{}&&
           std::chrono::steady_clock::now()-last>1s)reset();
    }
    void reset(){if(enabled){pressure.reset();publish(false);}start={};last={};raised=false;}
};
struct Child{
    State& s;const Config& config;const uint64_t revision;
    int fd=-1;starter::runtime::PosixChild child_;uint32_t seq=0;
    uint64_t in_before=0,under_before=0,out_before=0,gaps_before=0;
    bool drain_late=false;
    std::unique_ptr<rvc_stream::TimingTrace> timing;
    volatile rvc_stream::TimingTrace::Row* last_conversion=nullptr;
    RvcPressure* pressure=nullptr;
    bool only_underrun()const{
        return s.pipeline.failed()&&s.pipeline.wet_underruns()>under_before&&
            s.pipeline.input_overflows()==in_before&&s.pipeline.wet_overflows()==out_before&&s.timestamp_gaps.load()==gaps_before;
    }
    explicit Child(State& state,const Config& c,uint64_t rev):s(state),config(c),revision(rev){}
    ~Child(){if(fd>=0)close(fd);child_.stop({});}
    void start(){
        int fds[2];if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,fds))throw std::runtime_error("RVC socketpair");
        fd=fds[0];int child=fds[1];
        struct Close{int f;~Close(){if(f>=0)close(f);}} guard{child};
        if(fd<3||child<3)throw std::runtime_error("RVC invalid inherited descriptor");
        posix_spawn_file_actions_t actions;
        if(posix_spawn_file_actions_init(&actions))throw std::runtime_error("RVC spawn init");
        struct Actions{posix_spawn_file_actions_t* a;~Actions(){posix_spawn_file_actions_destroy(a);}} cleanup{&actions};
        if(posix_spawn_file_actions_adddup2(&actions,child,0)||posix_spawn_file_actions_addopen(&actions,1,"/dev/null",O_WRONLY,0)||posix_spawn_file_actions_adddup2(&actions,1,2))throw std::runtime_error("RVC spawn setup");
        if(config.helper.empty()||config.model.empty()||config.helper.front()!='/'||config.model.front()!='/')throw Failure(Fault::configuration);
        std::array<std::string,2> args{config.helper,config.model};
        std::array<char*,3> argv{args[0].data(),args[1].data(),nullptr};
        std::vector<std::string> env;
        for(char**p=environ;*p;++p){std::string e=*p;if(e.rfind("LD_LIBRARY_PATH=",0)&&e.rfind("LD_PRELOAD=",0)&&e.rfind("LD_AUDIT=",0))env.push_back(std::move(e));}
        env.emplace_back("LD_LIBRARY_PATH=" SOUND_RVC_STREAMING_LIB_DIR);
        std::vector<char*> ep;for(auto& e:env)ep.push_back(e.data());ep.push_back(nullptr);
        pid_t pid=-1;
        if(posix_spawn(&pid,args[0].c_str(),&actions,nullptr,argv.data(),ep.data()))throw Failure(Fault::spawn_failed);
        child_.adopt(pid);
        if(auto* dir=std::getenv("SOUND_RVC_TIMING_TRACE_DIR"))
            timing.reset(new(std::nothrow) rvc_stream::TimingTrace(dir,rvc_stream::TimingTrace::Role::host,child_.pid()));
    }
    bool transfer(void* bytes,size_t size,bool write,std::chrono::steady_clock::time_point deadline,bool cold){
        auto cancel=[&]{
            if(s.stop.load()||s.revision.load()!=revision)return sound_transport::TransferCode::cancelled;
            if(!cold&&s.pipeline.failed()&&!(drain_late&&only_underrun()))return sound_transport::TransferCode::pipeline_failed;
            if(!cold&&pressure)pressure->poll();
            return sound_transport::TransferCode::ok;
        };
        return sound_transport::transfer_exact(fd,bytes,size,write,deadline,cancel).code==sound_transport::TransferCode::ok;
    }
    // Worker only. Never infer a GPU denial from EOF. Reap a naturally
    // exited child if its status is available; otherwise classify transport.
    Fault transfer_fault(std::chrono::steady_clock::time_point deadline,bool cold){
        if(!cold&&s.pipeline.failed())return Fault::pipeline_fault;
        if(std::chrono::steady_clock::now()>=deadline)return cold?Fault::startup_deadline:Fault::inference_deadline;
        const auto until=std::min(deadline,std::chrono::steady_clock::now()+50ms);
        while(child_.pid()>0){
            int status=0;
            const auto state=child_.poll(status);
            if(state==starter::runtime::ChildState::exited){if(WIFEXITED(status))return rvc_native::exit_fault(WEXITSTATUS(status));if(WIFSIGNALED(status))return Fault::worker_signal;break;}
            if(state!=starter::runtime::ChildState::running)break;
            if(s.stop.load()||s.revision.load()!=revision||std::chrono::steady_clock::now()>=until)break;
            std::this_thread::sleep_for(2ms);
        }
        return Fault::transport_failed;
    }
    uint32_t next_sequence(){if(seq==UINT32_MAX)throw Failure(Fault::transport_failed);return ++seq;}
    std::vector<float> exchange(rvc_stream::Request r,const std::vector<float>* pcm,bool cold){
        using namespace rvc_stream;
        Reply q{};
        auto end=std::chrono::steady_clock::now()+(cold?45s:300ms);
        auto* row=timing&&timing->enabled()&&pcm?timing->begin(r.sequence,TimingTrace::now()):nullptr;
        if(pcm)last_conversion=row;
        const auto cpu_start=row?TimingTrace::thread_cpu():0;
        auto mark=[&](unsigned stage){if(row)TimingTrace::mark(row,stage,TimingTrace::now());};
        if(!transfer(&r,sizeof r,true,end,cold)||(pcm&&!transfer(const_cast<float*>(pcm->data()),pcm_in*sizeof(float),true,end,cold)))throw Failure(transfer_fault(end,cold));
        mark(1);
        if(!transfer(&q,sizeof q,false,end,cold))throw Failure(transfer_fault(end,cold));
        mark(2);
        if(q.magic!=magic||q.sequence!=r.sequence||q.frames!=(pcm?pcm_out:0))throw Failure(Fault::invalid_reply);
        if(q.status)throw Failure(Fault::worker_rejected);
        std::vector<float> out(q.frames);
        if(q.frames&&!transfer(out.data(),out.size()*sizeof(float),false,end,cold))throw Failure(transfer_fault(end,cold));
        mark(3);
        if(!std::all_of(out.begin(),out.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1;}))throw Failure(Fault::invalid_reply);
        mark(4);
        if(row&&cpu_start){auto cpu_end=TimingTrace::thread_cpu();if(cpu_end>=cpu_start)TimingTrace::cpu(row,cpu_end-cpu_start);}
        return out;
    }
    std::vector<float> request(const std::vector<float>*pcm,int pitch,bool cold){
        using namespace rvc_stream;
        return exchange({magic,next_sequence(),uint32_t(pcm?Command::convert:Command::reset),uint32_t(pcm?pcm_in:0),pitch},pcm,cold);
    }
    int32_t applied=-1;
    void sync_controls(bool cold){
        if(!config.retrieval_controls)return;
        const auto desired=s.retrieval.load();
        if(desired==applied)return;
        exchange(rvc_stream::controls_request(next_sequence(),rvc_stream::decode_controls(desired)),nullptr,cold);
        applied=desired;
        std::lock_guard lock(s.config_mutex);
        if(s.revision.load()==revision)s.applied_retrieval=applied;
    }
};
// Qualification only, bounded worker-owned storage; no audio callback
// access or logging during processing. Overflow is explicit at retirement.
struct RvcHopTrace {
    std::unique_ptr<sound_dac44::HopTrace<1024>> trace;
    RvcHopTrace(){
        const char* flag=std::getenv("SOUND_RVC_STREAM_HOP_TRACE");
        if(flag&&std::string_view(flag)=="1")
            trace.reset(new(std::nothrow) sound_dac44::HopTrace<1024>());
    }
    ~RvcHopTrace(){
        if(!trace)return;
        for(size_t i=0;i<trace->size();++i){
            const auto& row=(*trace)[i];
            blog(LOG_INFO,"RVC_HOP_TRACE hop=%llu finished_ns=%llu ms=%.6f",
                 (unsigned long long)row.hop,(unsigned long long)row.finished_ns,row.ms);
        }
        blog(LOG_INFO,"RVC_HOP_TRACE_END count=%zu dropped=%zu",trace->size(),trace->dropped());
    }
};
void run(State* s){
    RvcHopTrace trace;
    stts::WorkerRecovery budget(200); // 30 seconds of actual 150 ms hops
    uint64_t attempt_revision=0;
    while(!s->stop.load()){
        Config config;uint64_t revision;
        {
            std::lock_guard<std::mutex> lock(s->config_mutex);
            config=s->config;revision=s->revision.load();
            s->applied_retrieval=-1;s->fault=Fault::none;s->status.store(Loading,std::memory_order_release);
        }
        if(attempt_revision!=revision){attempt_revision=revision;budget.reset();}
        bool initialized=false,idle=false;
        Fault failure=Fault::none;
        uint64_t idle_activity=0;
        auto in_before=s->pipeline.input_overflows(),under_before=s->pipeline.wet_underruns(),out_before=s->pipeline.wet_overflows(),gaps_before=s->timestamp_gaps.load();
        try{
            // Cold starts cooperate across Sight and Sound. Waiting is
            // cancellable and never spends the automatic fault budget.
            std::unique_lock<std::mutex> slot(rvc_native::resident_slot,std::defer_lock);
            auto cancelled=[&]{return s->stop.load()||s->revision.load()!=revision;};
            auto waiting=[&]{std::lock_guard lock(s->config_mutex);if(!cancelled())s->status=WaitingGpu;};
            while(!cancelled()&&!slot.try_lock()){waiting();std::this_thread::sleep_for(50ms);}
            if(cancelled())continue;
            lll_gpu_init::Lease admission;
            while(!cancelled()){
                auto result=admission.try_acquire();
                if(result==lll_gpu_init::Admission::acquired)break;
                if(result!=lll_gpu_init::Admission::busy)throw Failure(Fault::gpu_admission_unavailable);
                waiting();std::this_thread::sleep_for(50ms);
            }
            {std::lock_guard lock(s->config_mutex);if(cancelled())continue;s->status=Loading;}
            RvcPressure pressure(*s);
            Child worker(*s,config,revision);worker.start();
            std::vector<float> warm(rvc_stream::pcm_in);
            for(size_t i=0;i<warm.size();++i)warm[i]=.05f*std::sin(6.28318530718*220*i/16000.);
            worker.sync_controls(true);worker.request(&warm,0,true);worker.request(&warm,0,true);worker.request(nullptr,0,true);
            admission.release();
            rvc_stream::HostBridge bridge(s->rate);
            const auto n=bridge.frames();std::vector<float> l(n),r(n);
            {
                std::lock_guard<std::mutex> lock(s->config_mutex);
                if(s->stop.load())return;
                if(s->revision.load()!=revision)continue;
                if(s->pipeline.failed()&&!s->pipeline.restart())
                    throw std::runtime_error("RVC recovery epoch unavailable");
                initialized=true;
                s->last_ready_config=config;
                s->last_ready_generation=++s->worker_generation;
                s->status.store(Ready,std::memory_order_release);
            }
            worker.in_before=in_before;worker.under_before=under_before;worker.out_before=out_before;worker.gaps_before=gaps_before;
            worker.drain_late=true;worker.pressure=&pressure;
            for(;;){
                auto last=std::chrono::steady_clock::now();
                auto activity=s->activity.load();
                while(!s->stop.load()&&!s->pipeline.failed()&&s->revision.load()==revision){
                    pressure.idle();
                    const auto ticket=s->wake.sequence();
                    const auto current=s->activity.load();
                    if(current!=activity){activity=current;last=std::chrono::steady_clock::now();}
                    if(!s->pipeline.worker_prepare()||!s->pipeline.read(l.data(),r.data(),n)){
                        if(std::chrono::steady_clock::now()-last>30s){
                            idle=true;idle_activity=activity;
                            s->pipeline.fail();break;
                        }
                        if(!s->stop.load()&&!s->pipeline.failed())s->wake.wait(ticket,100);
                        continue;
                    }
                    auto t=std::chrono::steady_clock::now();pressure.begin(t);const auto& pcm=bridge.capture(l.data(),r.data());
                    worker.sync_controls(false);
                    if(s->pipeline.failed())break;
                    auto output=worker.request(&pcm,s->pitch.load(),false);
                    auto wet=bridge.render(output);
                    if(!s->pipeline.write_variable(wet.data(),wet.size()))break;
                    if(worker.last_conversion)rvc_stream::TimingTrace::mark(worker.last_conversion,5,rvc_stream::TimingTrace::now());
                    const auto finished=std::chrono::steady_clock::now();
                    const auto ms=std::chrono::duration<double,std::milli>(finished-t).count();
                    pressure.complete(ms);
                    s->ms=float(ms);
                    const auto hop=++s->hops;
                    if(trace.trace)trace.trace->record(hop,
                        std::chrono::duration_cast<std::chrono::nanoseconds>(finished.time_since_epoch()).count(),ms);
                    budget.on_success();
                }
                // An exchange that returned normally is fully framed. Only a
                // pure wet underrun may reuse this socket/model. Never publish
                // its late reply into a new epoch. Incomplete/invalid exchanges
                // throw above and take the existing process retirement path.
                if(idle||cancelled()||!worker.only_underrun()||!budget.can_retry(initialized))break;
                pressure.reset();
                budget.on_fault();
                {
                    std::lock_guard lock(s->config_mutex);
                    if(cancelled())break;
                    s->last_pipeline_fault=Fault::wet_underrun;s->ms=0;s->status=Loading;
                }
                const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(budget.delay_ms());
                while(!cancelled()&&worker.only_underrun()&&std::chrono::steady_clock::now()<until)
                    std::this_thread::sleep_for(10ms);
                if(cancelled()||!worker.only_underrun())break;
                budget.on_retry();++s->retries;
                worker.request(nullptr,0,false);
                bridge.reset();
                {
                    std::lock_guard lock(s->config_mutex);
                    if(cancelled())break;
                    if(!worker.only_underrun())break;
                    const auto recovered_under=s->pipeline.wet_underruns();
                    if(!s->pipeline.restart())throw Failure(Fault::pipeline_fault);
                    // Do not adopt other fault counters as a new baseline. A gap
                    // racing the restart must still take the cold recovery path.
                    if(s->pipeline.input_overflows()!=in_before||s->pipeline.wet_overflows()!=out_before||
                       s->timestamp_gaps.load()!=gaps_before){
                        s->pipeline.fail();throw Failure(Fault::pipeline_fault);
                    }
                    under_before=recovered_under;worker.under_before=recovered_under;
                    ++s->resident_resets;s->status=Ready;
                }
                blog(LOG_INFO,"[Sound RVC Stream] late wet reply discarded; resident model reset");
            }
        }catch(const Failure& e){
            failure=e.code;
            if(!s->stop.load()&&s->revision.load()==revision)blog(LOG_WARNING,"[Sound RVC Stream] %s",e.what());
        }catch(const std::exception& e){
            failure=Fault::unknown;
            if(!s->stop.load()&&s->revision.load()==revision)
                blog(LOG_WARNING,"[Sound RVC Stream] %s",e.what());
        }catch(...){
            failure=Fault::unknown;
            if(!s->stop.load()&&s->revision.load()==revision)
                blog(LOG_WARNING,"[Sound RVC Stream] Unknown worker failure");
        }
        // The previous child has been reaped and the GPU slot released.
        if(s->stop.load())return;
        bool retry=false;
        {
            std::lock_guard<std::mutex> lock(s->config_mutex);
            if(s->revision.load()!=revision)continue;
            s->pipeline.fail();s->ms=0;
            if(!idle&&(failure==Fault::none||failure==Fault::pipeline_fault)){
                const auto in=s->pipeline.input_overflows()-in_before,under=s->pipeline.wet_underruns()-under_before,out=s->pipeline.wet_overflows()-out_before,gaps=s->timestamp_gaps.load()-gaps_before;
                // If several observations coincide, preserve all counters and
                // do not invent a unique first cause.
                const unsigned kinds=(in!=0)+(under!=0)+(out!=0)+(gaps!=0);
                failure=kinds!=1?Fault::pipeline_fault:in?Fault::input_overflow:under?Fault::wet_underrun:out?Fault::wet_overflow:Fault::timestamp_gap;
                s->last_pipeline_fault=failure;
                blog(LOG_WARNING,"[Sound RVC Stream] transport fault %s input_overflow=%llu wet_underrun=%llu wet_overflow=%llu timestamp_gap=%llu",rvc_native::fault_code(failure),(unsigned long long)in,(unsigned long long)under,(unsigned long long)out,(unsigned long long)gaps);
            }
            s->fault=idle?Fault::none:failure;
            s->status.store(idle?Idle:Error,std::memory_order_release);
            budget.on_fault();
            retry=!idle&&budget.can_retry(initialized);
        }
        // Idle is not a fault and does not spend retries or hold CUDA.
        // Wait for actual source activity, a settings revision or shutdown.
        if(idle){
            s->idle_wait.store(true,std::memory_order_release);
            while(!s->stop.load()&&s->revision.load()==revision){
                const auto ticket=s->wake.sequence();
                if(s->activity.load()!=idle_activity)break;
                if(!s->stop.load())s->wake.wait(ticket,100);
            }
            s->idle_wait.store(false,std::memory_order_release);
            continue;
        }
        const auto until=std::chrono::steady_clock::now()+
            std::chrono::milliseconds(retry?budget.delay_ms():0);
        while(!s->stop.load()){
            const auto ticket=s->wake.sequence();
            {
                std::lock_guard<std::mutex> lock(s->config_mutex);
                if(s->revision.load()!=revision)break;
                if(retry&&std::chrono::steady_clock::now()>=until){
                    budget.on_retry();++s->retries;break;
                }
            }
            if(!s->stop.load())s->wake.wait(ticket,100);
        }
    }
}
const char* name(void*){return "lll.sound Voice Conversion (Streaming RVC CUDA, experimental)";}
void defaults(obs_data_t*d){
    obs_data_set_default_double(d,"mix",1);obs_data_set_default_int(d,"pitch",0);
    obs_data_set_default_bool(d,"retrieval_controls",false);obs_data_set_default_double(d,"retrieval_strength",.5);
    obs_data_set_default_double(d,"retrieval_protection",0);
    obs_data_set_default_string(d,"import_pitch","rmvpe");obs_data_set_default_string(d,"import_backend","torch");
    auto installed=[&](const char* asset,std::initializer_list<const char*> keys){
        char* path=obs_module_file(asset);
        std::error_code ec;
        if(path&&std::filesystem::is_regular_file(path,ec)&&access(path,X_OK)==0)
            for(const auto* key:keys)obs_data_set_default_string(d,key,path);
        bfree(path);
    };
    installed("rvc-streaming/sound-rvc-streaming-native",{"helper","library_rmvpe_worker","import_worker"});
    installed("rvc-streaming/rvc-fcpe-worker",{"library_fcpe_worker"});
    installed("rvc-streaming/rvc-retrieval-worker",{"import_retrieval_worker"});
    obs_data_set_default_string(d,"library_raw",sound_preferences::model_directory("rvc_voices","RVC-GGUF/voices").c_str());
    obs_data_set_default_string(d,"library_prepared",sound_preferences::model_directory("rvc_streaming","RVC-ONNX").c_str());
    // Explicit saved settings take precedence; never select a voice automatically.
    rvc_stream::shared_library_settings(d,false,true);
}
void update(void*ptr,obs_data_t*d){
    auto*s=static_cast<State*>(ptr);s->pitch=int(std::clamp<int64_t>(obs_data_get_int(d,"pitch"),-24,24));
    double mix=obs_data_get_double(d,"mix");s->mix=std::isfinite(mix)?std::clamp(float(mix),0.f,1.f):0;
    Config c{obs_data_get_string(d,"helper"),obs_data_get_string(d,"model"),obs_data_get_bool(d,"retrieval_controls")};
    const auto settings=rvc_stream::encode_controls({rvc_stream::quantize_control(obs_data_get_double(d,"retrieval_strength"),50),rvc_stream::quantize_control(obs_data_get_double(d,"retrieval_protection"),0)});
    std::lock_guard<std::mutex> lock(s->config_mutex);
    s->retrieval=settings;
    if(!(c==s->config)||!s->revision.load()){
        s->pipeline.fail();s->config=std::move(c);++s->revision;s->fault=Fault::none;
        s->status.store(Loading,std::memory_order_release);s->wake.notify();
    }
}
// config_mutex held. An activated config is not a guarantee of future
// CUDA capacity. Do not silently restore it or keep a second model resident.
bool restore_available(const State& s){
    const auto status=s.status.load();
    return !s.stop.load()&&s.last_ready_generation&&!(s.config==s.last_ready_config)&&
        (status==Error||status==Loading||status==WaitingGpu);
}
bool restore_voice(obs_properties_t*,obs_property_t*,void* data){
    auto*s=static_cast<State*>(data);if(!s||!s->source)return false;
    auto*d=obs_source_get_settings(s->source);if(!d)return false;
    struct Settings{obs_data_t*p;~Settings(){obs_data_release(p);}} settings{d};
    Config previous;
    {
        std::lock_guard lock(s->config_mutex);
        if(!restore_available(*s))return true;
        // Refuse if the settings being edited no longer describe the attempted
        // revision. Never revert an unrelated selection.
        Config selected{obs_data_get_string(d,"helper"),obs_data_get_string(d,"model"),obs_data_get_bool(d,"retrieval_controls")};
        if(!(selected==s->config))return true;
        previous=s->last_ready_config;
    }
    // Property/control thread; use the ordinary OBS settings update, not
    // a worker-side mutation of saved settings. Live pitch/mix stay intact.
    obs_data_set_string(d,"helper",previous.helper.c_str());
    obs_data_set_string(d,"model",previous.model.c_str());
    obs_data_set_bool(d,"retrieval_controls",previous.retrieval_controls);
    obs_source_update(s->source,d);
    return true;
}
bool retry_models(obs_properties_t*,obs_property_t*,void* data){
    auto* s=static_cast<State*>(data);if(!s)return false;
    std::lock_guard<std::mutex> lock(s->config_mutex);
    s->pipeline.fail();++s->revision;s->fault=Fault::none;s->status.store(Loading,std::memory_order_release);
    s->wake.notify();return true;
}
// Explicit backend choice, never silently fall back to Torch.
bool add_import_backend(obs_data_t*d,std::vector<std::string>&args){
    std::string_view backend=obs_data_get_string(d,"import_backend");
    if(backend=="torch")return true;
    if(backend!="native")return false;
    char* raw=obs_module_file("rvc-import/sound-rvc-native-checkpoint");
    std::string helper=raw?raw:"";bfree(raw);
    if(helper.empty()||helper.front()!='/')return false;
    args.emplace_back("--native-reader");args.push_back(std::move(helper));return true;
}
bool start_import(State* s){
    if(!s||s->stop.load()||!s->source)return false;
    auto* d=obs_source_get_settings(s->source);
    if(!d)return false;
    struct Settings{obs_data_t* p;~Settings(){obs_data_release(p);}} settings{d};
    const auto shared=rvc_stream::ManagedLibrarySetup::read();
    auto get=[&](const char* key){return shared.value(d,key);};
    auto python=get("import_python"),output=get("import_output"),helper=get("import_worker"),index=get("import_index"),retrieval_helper=get("import_retrieval_worker");
    const auto pitch=get("import_pitch");
    char* raw=obs_module_file("rvc-import/prepare-rvc-import.py");
    std::string script=raw?raw:"";bfree(raw);
    std::vector<std::string> args{python,script};
    auto add=[&](const char* flag,const std::string& v){args.emplace_back(flag);args.push_back(v);};
    add("--shared",get("import_shared"));add("--checkpoint",get("import_checkpoint"));add("--worker",helper);add("--output",output);
    for(const char* key:{"import_template_32","import_template_40","import_template_48"}){
        auto value=get(key);if(!value.empty())add("--template",value);
    }
    add("--pitch",pitch);
    const auto precision=get("import_precision_report");if(!precision.empty())add("--precision-report",precision);
    if(pitch=="fcpe")add("--fcpe-model",get("import_fcpe"));
    if(!index.empty()){add("--index",index);add("--retrieval-worker",retrieval_helper);}
    // All filesystem inputs are explicit absolute paths. No shell expansion.
    auto absolute=[](const std::string& p){return !p.empty()&&p.front()=='/';};
    bool valid=add_import_backend(d,args)&&absolute(python)&&absolute(script)&&(pitch=="rmvpe"||pitch=="fcpe");
    for(size_t i=2;i+1<args.size();i+=2)if(args[i]!="--pitch")valid&=absolute(args[i+1]);
    if(!valid){
        return s->import_job.reject("Choose a valid import backend and absolute paths for local preparation dependencies and output.");
    }
    return s->import_job.start(std::move(args),SOUND_RVC_STREAMING_LIB_DIR,output,index.empty()?helper:retrieval_helper,!index.empty());
}
bool cancel_import(State* s){
    if(!s||s->import_job.snapshot().status!="running")return false;
    s->import_job.cancel();return true;
}
bool use_import(State* s){
    if(!s||!s->source||s->stop.load())return false;
    auto r=s->import_job.snapshot();
    if(r.status!="ready")return false;
    auto*d=obs_source_get_settings(s->source);if(!d)return false;
    obs_data_set_string(d,"helper",r.helper.c_str());
    obs_data_set_string(d,"model",r.output.c_str());
    obs_data_set_bool(d,"retrieval_controls",r.retrieval);
    obs_source_update(s->source,d);obs_data_release(d);return true;
}
// Properties/control thread only. A scan is explicit and never starts inference.
bool library_action(State*s,const char* action){
    if(!s||!s->source||s->stop.load())return false;
    auto*d=obs_source_get_settings(s->source);if(!d)return false;
    struct Data{obs_data_t*p;~Data(){obs_data_release(p);}} guard{d};
    const auto shared=rvc_stream::ManagedLibrarySetup::read();
    auto get=[&](const char* key){return shared.value(d,key);};
    auto set=[&](const char* key,const std::string& value){obs_data_set_string(d,key,value.c_str());};
    auto tell=[&](const char* value){s->library_note=value;return true;};
    std::string_view op(action);
    if(op=="cancel_check"){s->package_check.cancel();s->setup_check.cancel();s->qualification.cancel();return tell("Cancellation requested.");}
    if(op=="setup"){
        auto python=get("import_python"),pitch=get("import_pitch");
        char* raw_script=obs_module_file("rvc-import/check-rvc-import-setup.py");
        std::string script=raw_script?raw_script:"";bfree(raw_script);
        std::vector<std::string> args{python,script};
        auto add=[&](const char*flag,const std::string&v){args.emplace_back(flag);args.push_back(v);};
        auto worker=get(pitch=="fcpe"?"library_fcpe_worker":"library_rmvpe_worker");
        if(worker.empty())worker=get("import_worker");
        add("--shared",get("import_shared"));add("--pitch",pitch);add("--worker",worker);
        for(auto key:{"import_template_32","import_template_40","import_template_48"}){
            auto v=get(key);if(!v.empty())add("--template",v);
        }
        if(pitch=="fcpe"){
            add("--fcpe-model",get("import_fcpe"));
            auto v=get("import_retrieval_worker");if(!v.empty())add("--retrieval-worker",v);
        }
        auto absolute=[](const std::string&v){return !v.empty()&&v.front()=='/';};
        bool valid=add_import_backend(d,args)&&absolute(python)&&absolute(script)&&(pitch=="rmvpe"||pitch=="fcpe");
        for(size_t i=2;i+1<args.size();i+=2)if(args[i]!="--pitch")valid&=absolute(args[i+1]);
        if(!valid){s->setup_check.reject("Set absolute paths to local preparation dependencies.");return tell("Setup incomplete.");}
        return tell(s->setup_check.start_check(std::move(args),SOUND_RVC_STREAMING_LIB_DIR,"","",false,"RVC_SETUP_CHECKED")?"Checking setup. Refresh status for results.":"Setup check already running.");
    }
    if(shared.enabled&&(op=="save"||op=="load"))return tell("Shared setup is managed in OBS Settings > Live Latent Lab > lll.sound.");
    if(op=="save")return tell(rvc_stream::shared_library_settings(d,true)?"Shared setup saved.":"Could not save shared setup (absolute paths required).");
    if(op=="load"){
        if(!rvc_stream::shared_library_settings(d,false))return tell("No saved setup available.");
        obs_source_update(s->source,d);return tell("Shared setup loaded. Scan the selected roots.");
    }
    const auto raw=get("library_raw"),prepared=get("library_prepared");
    if(op=="scan"){
        if((!raw.empty()&&raw.front()!='/')||(!prepared.empty()&&prepared.front()!='/')||(raw.empty()&&prepared.empty()))return tell("Choose at least one absolute library directory.");
        auto qual=get("library_qualification_root");
        if(!qual.empty()&&qual.front()!='/')return tell("Choose an absolute qualification directory.");
        return tell(s->library.start(raw,prepared,qual)?"Scanning local metadata. Refresh status to view results.":"A scan is already running.");
    }
    const auto catalog=s->library.snapshot();
    if(catalog.status!="ready"||catalog.raw!=raw||catalog.prepared!=prepared)return tell("Scan the current library roots first.");
    if(op=="checkpoint"){
        auto chosen=get("library_checkpoint");
        auto it=std::find_if(catalog.entries.checkpoints.begin(),catalog.entries.checkpoints.end(),[&](const auto&v){return v.path==chosen;});
        if(it==catalog.entries.checkpoints.end()||!rvc_stream::library_file(it->path))return tell("Select an available checkpoint candidate.");
        set("import_checkpoint",it->path);
        const bool fcpe=get("import_pitch")=="fcpe";
        set("import_index",fcpe&&rvc_stream::library_index(it->index)?it->index:"");
        const auto worker=get(fcpe?"library_fcpe_worker":"library_rmvpe_worker");
        if(!shared.enabled&&!worker.empty())set("import_worker",worker);
        if(!prepared.empty()){
            namespace fs=std::filesystem;
            auto path=fs::path(it->path);
            auto name=path.stem()=="model"?path.parent_path().filename().string():path.stem().string();
            // Keep the path under the explicitly selected root; never overwrite.
            set("import_output",(fs::path(prepared)/(name+(fcpe?"-fcpe":"-rmvpe")+(!get("import_index").empty()?"-indexed":""))).string());
        }
        obs_source_update(s->source,d);return tell("Checkpoint form filled. Review index and output, then Prepare voice package.");
    }
    if(op=="package"||op=="verify"||op=="precision"||op=="qualify"||op=="variant"){
        auto chosen=get("library_package");
        auto it=std::find_if(catalog.entries.packages.begin(),catalog.entries.packages.end(),[&](const auto&v){return v.path==chosen;});
        if(it==catalog.entries.packages.end())return tell("Select a prepared package candidate.");
        if(op=="variant"){
            if(catalog.entries.truncated)return tell("Scan a narrower package library before selecting a related variant.");
            const rvc_stream::PackageCandidate* related=nullptr;
            for(const auto& v:catalog.entries.packages)if(rvc_stream::related_variant(*it,v)){
                if(related)return tell("Multiple related variants. Choose one explicitly from the package list.");
                related=&v;
            }
            if(!related)return tell("No related variant in the current scan.");
            set("library_package",related->path);obs_source_update(s->source,d);
            return tell("Related variant selected for review. Verify before Use; active voice unchanged.");
        }
        if((op=="qualify"||op=="precision")&&it->precision!="no precision report")
            return tell("Select an original package without precision metadata for qualification or copying.");
        auto helper=get(it->retrieval?"import_retrieval_worker":it->pitch=="fcpe"?"library_fcpe_worker":"library_rmvpe_worker");
        if(helper.empty()||helper.front()!='/'||!rvc_stream::library_file(helper)||access(helper.c_str(),X_OK))return tell("Configure the matching executable helper before activation.");
        if(!rvc_stream::library_file(std::filesystem::path(it->path)/"voice.enc.onnx")||!rvc_stream::library_file(std::filesystem::path(it->path)/"voice.dec.onnx"))return tell("Package no longer available. Refresh the scan.");
        if(op=="qualify"){
            auto python=get("import_python"),root=get("library_qualification_root"),modules=get("library_qualification_modules");
            char* raw_script=obs_module_file("rvc-import/qualify-rvc-decoder.py");
            std::string script=raw_script?raw_script:"";bfree(raw_script);
            auto absolute=[](const std::string&v){return !v.empty()&&v.front()=='/';};
            if(!absolute(python)||!absolute(root)||!absolute(script)||(!modules.empty()&&!absolute(modules)))
                return tell("Configure local Python, existing qualification directory and optional local GPU Python modules.");
            std::vector<std::string> args{python,script,"--source",it->path,"--worker",helper,"--root",root};
            if(!modules.empty()){args.emplace_back("--modules");args.push_back(modules);}
            return tell(s->qualification.start_cuda_check(std::move(args),SOUND_RVC_STREAMING_LIB_DIR,root,"RVC_DECODER_QUALIFIED")
                ?"CUDA qualification started. May compete with live inference; refresh status or cancel checks.":"Qualification already running.");
        }
        if(op=="precision"){
            auto python=get("import_python"),root=get("library_qualification_root"),report=get("library_precision_report"),output=get("library_precision_output");
            if(output.empty())output=it->path+"-mixed";
            char* raw_script=obs_module_file("rvc-import/prepare-rvc-precision-package.py");
            std::string script=raw_script?raw_script:"";bfree(raw_script);
            auto absolute=[](const std::string&v){return !v.empty()&&v.front()=='/';};
            if(!absolute(python)||!absolute(script)||!absolute(output)||!absolute(report.empty()?root:report))
                return tell("Set local Python, a new absolute output directory and qualification root or explicit report.");
            std::vector<std::string> args{python,script,"--source",it->path,"--worker",helper,"--output",output,
                report.empty()?"--qualification-root":"--report",report.empty()?root:report};
            return tell(s->import_job.start(std::move(args),SOUND_RVC_STREAMING_LIB_DIR,output,helper,it->retrieval)
                ?"Preparing optimized copy. Refresh import status; Use prepared voice only when ready.":"Preparation already running.");
        }
        if(op=="verify"){
            auto rev=s->revision.load();
            if(s->package_check.start_check({helper,it->retrieval?"--verify-retrieval-package":"--verify-package",it->path},SOUND_RVC_STREAMING_LIB_DIR,it->path,helper,it->retrieval,"RVC_PACKAGE_VERIFIED")){
                s->package_check_revision=rev;
                return tell("Verifying selected package without loading CUDA. Refresh status, then Use.");
            }
            return tell("Package check already running.");
        }
        const auto checked=s->package_check.snapshot();
        if(checked.status!="ready"||checked.output!=it->path||checked.helper!=helper||
           checked.retrieval!=it->retrieval||s->package_check_revision!=s->revision.load())
            return tell("Verify the current package and helper before Use.");
        // Consume the result once. Native inference re-verifies on activation.
        s->package_check.reject("Verification consumed; verify again for another selection.");
        set("helper",helper);set("model",it->path);obs_data_set_bool(d,"retrieval_controls",it->retrieval);
        obs_source_update(s->source,d);return tell("Verified package selected. Native worker rechecks hashes and loads on CUDA.");
    }
    return false;
}
// Selection summary uses the cached scan, not filesystem operations.
bool library_selection(void*ptr,obs_properties_t*g,obs_property_t*,obs_data_t*d){
    auto*s=static_cast<State*>(ptr);
    if(!s||!d)return false;
    const auto c=s->library.snapshot();
    const auto shared=rvc_stream::ManagedLibrarySetup::read();
    auto get=[&](const char*k){return shared.value(d,k);};
    std::string info="Scan your libraries and select a prepared voice.";
    bool variant=false;
    const auto chosen=get("library_package");
    if(c.status=="ready"&&c.raw==get("library_raw")&&c.prepared==get("library_prepared")){
        auto it=std::find_if(c.entries.packages.begin(),c.entries.packages.end(),[&](const auto&v){return v.path==chosen;});
        if(it!=c.entries.packages.end()){
            info=it->label+" — "+std::to_string(it->rate/1000)+" kHz, "+it->pitch+(it->retrieval?" + index":"")+"; "+it->precision;
            if(chosen==get("model"))info+=" (currently selected model)";
            size_t count=0;
            for(const auto&v:c.entries.packages)if(rvc_stream::related_variant(*it,v)){
                if(++count<=4)info+="\nRelated: "+v.label+" ("+v.precision+")";
            }
            variant=count==1&&!c.entries.truncated;
            if(count>4)info+="\nAdditional variants in package list.";
            if(it->precision=="no precision report"){
                if(c.qualification!=get("library_qualification_root")||c.entries.qualification_limited||c.entries.qualification_unavailable)
                    info+="\nQualification scan unavailable, limited or stale. Scan again.";
                else if(c.qualification.empty())info+="\nChoose a qualification directory to discover reports.";
                else{
                    auto n=rvc_stream::qualification_matches(c.entries,*it);
                    info+="\nMatching report metadata: "+std::to_string(n);
                    if(!n)info+=". Qualify on CUDA or select an explicit report.";
                    else if(n==1)info+=". Prepare optimized copy.";
                    else info+=". Choose an explicit report.";
                }
            }
            info+="\nMetadata only; verify the selected package before Use.";
        }
    }
    for(auto&ch:info)if(ch=='<'||ch=='>'||ch=='&'||(static_cast<unsigned char>(ch)<32&&ch!='\n'))ch=' ';
    if(auto*p=obs_properties_get(g,"library_selection_info"))obs_property_set_description(p,info.c_str());
    if(auto*p=obs_properties_get(g,"library_variant"))obs_property_set_enabled(p,variant);
    return true;
}
void library_properties(obs_properties_t*p,State*s){
    auto*g=obs_properties_create();
    const auto model=sound_preferences::model_directory("rvc_streaming","RVC-ONNX"),runtime=sound_preferences::directory(true);
    obs_properties_add_path(g,"library_raw","Checkpoint library",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("rvc_voices","RVC-GGUF/voices").c_str());
    obs_properties_add_path(g,"library_prepared","Prepared package library",OBS_PATH_DIRECTORY,nullptr,model.c_str());
    obs_properties_add_path(g,"library_qualification_root","Decoder qualification library",OBS_PATH_DIRECTORY,nullptr,model.c_str());
    obs_properties_add_path(g,"library_qualification_modules","Optional local CUDA Python modules",OBS_PATH_DIRECTORY,nullptr,runtime.c_str());
    obs_properties_add_path(g,"library_rmvpe_worker","RMVPE helper",OBS_PATH_FILE,"All files (*.*)",runtime.c_str());
    obs_properties_add_path(g,"library_fcpe_worker","FCPE helper",OBS_PATH_FILE,"All files (*.*)",runtime.c_str());
    auto c=s?s->library.snapshot():rvc_stream::CatalogSnapshot{};
    auto* raw=obs_properties_add_list(g,"library_checkpoint","Checkpoint candidate",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(raw,"Select a checkpoint","");
    for(auto&v:c.entries.checkpoints){auto label=v.label+(v.index.empty()?"":" [matching index candidate]");obs_property_list_add_string(raw,label.c_str(),v.path.c_str());}
    obs_properties_add_path(g,"library_precision_report","Explicit decoder report (optional override) ",OBS_PATH_FILE,"JSON report (*.json)",model.c_str());
    obs_properties_add_text(g,"library_precision_output","Optimized copy path (empty: selected package + -mixed)",OBS_TEXT_DEFAULT);
    auto* packs=obs_properties_add_list(g,"library_package","Prepared package candidate",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(packs,"Select a package","");
    for(auto&v:c.entries.packages){auto label=v.label+" · "+std::to_string(v.rate/1000)+" kHz · "+v.pitch+(v.retrieval?" + index":"")+" · "+v.precision;obs_property_list_add_string(packs,label.c_str(),v.path.c_str());}
    obs_properties_add_text(g,"library_selection_info","Scan and select a prepared voice.",OBS_TEXT_INFO);
    obs_properties_add_button2(g,"library_variant","Select matching variant for review",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"variant");},s);
    std::string status="Library: "+c.status+" — "+std::to_string(c.entries.checkpoints.size())+" checkpoints, "+std::to_string(c.entries.packages.size())+" packages"+(c.entries.truncated?" (scan limited)":"");
    if(c.entries.raw_unavailable)status+="; checkpoint root unavailable";
    if(c.entries.prepared_unavailable)status+="; package root unavailable";
    if(c.entries.qualification_unavailable||c.entries.qualification_limited)status+="; qualification scan unavailable/limited";
    if(s&&!s->library_note.empty())status+="\n"+s->library_note;
    if(s){
        auto append=[&](const char* name,const rvc_stream::ImportResult&r){
            status+="\n";status+=name;status+=": "+r.status;
            if(!r.output.empty())status+=" — "+r.output;
            if(!r.detail.empty())status+="\n"+r.detail.substr(r.detail.size()>1200?r.detail.size()-1200:0);
        };
        append("Last setup check",s->setup_check.snapshot());append("Package check",s->package_check.snapshot());append("Decoder qualification",s->qualification.snapshot());
    }
    for(auto&ch:status)if(ch=='<'||ch=='>'||ch=='&'||(static_cast<unsigned char>(ch)<32&&ch!='\n'&&ch!='\t'))ch=' ';
    obs_properties_add_text(g,"library_status",status.c_str(),OBS_TEXT_INFO);
    obs_properties_add_text(g,"library_note","Scan is metadata-only. Verify selected package before Use. Checkpoint architecture is verified during preparation; CUDA readiness is checked on activation. Choose FCPE in the import form to include a same-name index candidate. CUDA qualification is explicit, requires at least 5000 MiB free, and may compete with live workloads. For an optimized copy, select an original package, choose a qualification root or explicit report. The copy defaults to the selected package path with -mixed appended; use a new absolute path to override. Library and preparation setup can be managed in OBS Settings.",OBS_TEXT_INFO);
    auto*scan=obs_properties_add_button2(g,"library_scan","Scan local libraries",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"scan");},s);
    obs_property_set_enabled(scan,s&&c.status!="scanning");
    obs_properties_add_button2(g,"library_refresh","Refresh library status",[](obs_properties_t*,obs_property_t*,void*){return true;},s);
    obs_properties_add_button2(g,"library_fill","Fill preparation form",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"checkpoint");},s);
    auto*qualify=obs_properties_add_button2(g,"library_qualify","Qualify selected FP32 decoder on CUDA",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"qualify");},s);
    obs_property_set_enabled(qualify,s&&s->qualification.snapshot().status!="running");
    obs_properties_add_button2(g,"library_precision","Prepare optimized copy of selected package",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"precision");},s);
    auto*use_copy=obs_properties_add_button2(g,"library_use_copy","Use last prepared voice",[](obs_properties_t*,obs_property_t*,void*v){use_import(static_cast<State*>(v));return true;},s);
    obs_property_set_enabled(use_copy,s&&s->import_job.snapshot().status=="ready");
    obs_properties_add_button2(g,"library_verify","Verify selected package",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"verify");},s);
    obs_properties_add_button2(g,"library_setup_check","Check import setup",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"setup");},s);
    obs_properties_add_button2(g,"library_cancel_check","Cancel checks",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"cancel_check");},s);
    obs_properties_add_button2(g,"library_use","Use verified package",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"package");},s);
    obs_properties_add_button2(g,"library_save","Save shared setup",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"save");},s);
    obs_properties_add_button2(g,"library_load","Load shared setup",[](obs_properties_t*,obs_property_t*,void*v){return library_action(static_cast<State*>(v),"load");},s);
    for(auto key:{"library_package","library_raw","library_prepared","library_qualification_root"})
        if(auto*prop=obs_properties_get(g,key))obs_property_set_modified_callback2(prop,library_selection,s);
    if(s){auto*d=obs_source_get_settings(s->source);library_selection(s,g,nullptr,d);obs_data_release(d);}
    if(rvc_stream::ManagedLibrarySetup::read().enabled){
        for(auto key:{"library_raw","library_prepared","library_qualification_root","library_qualification_modules",
                      "library_rmvpe_worker","library_fcpe_worker","library_save","library_load"})
            if(auto* field=obs_properties_get(g,key))obs_property_set_visible(field,false);
        obs_properties_add_text(g,"shared_setup_note","Library and preparation paths: OBS Settings > Live Latent Lab > lll.sound.",OBS_TEXT_INFO);
    }
    obs_properties_add_group(p,"voice_library","Local voice library",OBS_GROUP_NORMAL,g);
}
void import_properties(obs_properties_t* p,State* s){
    auto* g=obs_properties_create();
    const auto model_dir=sound_preferences::model_directory("rvc_streaming","RVC-ONNX");
    const auto runtime_dir=sound_preferences::directory(true);
    auto file=[&](const char* key,const char* title,const char* pattern,const std::string& dir){obs_properties_add_path(g,key,title,OBS_PATH_FILE,pattern,dir.c_str());};
    auto dir=[&](const char* key,const char* title){obs_properties_add_path(g,key,title,OBS_PATH_DIRECTORY,nullptr,model_dir.c_str());};
    const auto voices=sound_preferences::model_directory("rvc_voices","RVC-GGUF/voices");
    file("import_checkpoint","Trusted RVC checkpoint","RVC checkpoint (*.pth)",voices);
    file("import_index","Optional matching voice index","FAISS index (*.index)",voices);
    file("import_precision_report","Optional qualified mixed-precision decoder report","JSON report (*.json)",model_dir);
    obs_properties_add_text(g,"import_output","New package directory (absolute path)",OBS_TEXT_DEFAULT);
    auto* pitch=obs_properties_add_list(g,"import_pitch","Pitch model",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(pitch,"RMVPE","rmvpe");obs_property_list_add_string(pitch,"FCPE","fcpe");
    auto* backend=obs_properties_add_list(g,"import_backend","Checkpoint preparation backend",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(backend,"PyTorch weights-only (default)","torch");
    obs_property_list_add_string(backend,"Native C++ + NumPy (experimental)","native");
    file("import_python","Local preparation Python","All files (*.*)",runtime_dir);
    dir("import_shared","Qualified common ONNX models");
    dir("import_template_32","Pinned 32 kHz template (optional)");
    dir("import_template_40","Pinned 40 kHz template (optional)");
    dir("import_template_48","Pinned 48 kHz template (optional)");
    file("import_fcpe","Pinned FCPE model (FCPE only)","ONNX model (*.onnx)",model_dir);
    file("import_worker","Matching RMVPE / FCPE helper","All files (*.*)",runtime_dir);
    file("import_retrieval_worker","Retrieval helper (index only)","All files (*.*)",runtime_dir);
    obs_properties_add_text(g,"import_note","Offline CPU preparation, explicit trusted local assets only. Requires local NumPy/ONNX/ORT and a pinned template. Native backend does not require PyTorch; its decoder digest differs and needs fresh precision qualification. Index requires FCPE and the retrieval helper. Leave the decoder report empty for FP32; an explicit passing CUDA report must match the imported decoder and its candidate bytes. Existing output is never replaced. Import does not switch the active voice; select Use prepared voice after success.",OBS_TEXT_INFO);
    const auto r=s?s->import_job.snapshot():rvc_stream::ImportResult{};
    std::string status="Import status: "+r.status;
    if(!r.output.empty())status+=" — "+r.output;
    if(!r.detail.empty())status+="\n"+r.detail.substr(r.detail.size()>1000?r.detail.size()-1000:0);
    // OBS info labels may use rich text; never inject arbitrary process output as markup.
    for(auto& c:status)if(c=='<'||c=='>'||c=='&'||(static_cast<unsigned char>(c)<32&&c!='\n'&&c!='\t'))c=' ';
    obs_properties_add_text(g,"import_status",status.c_str(),OBS_TEXT_INFO);
    auto* start=obs_properties_add_button2(g,"import_start","Prepare voice package",[](obs_properties_t*,obs_property_t*,void* v){start_import(static_cast<State*>(v));return true;},s);
    auto* cancel=obs_properties_add_button2(g,"import_cancel","Cancel preparation",[](obs_properties_t*,obs_property_t*,void* v){cancel_import(static_cast<State*>(v));return true;},s);
    auto* use=obs_properties_add_button2(g,"import_use","Use prepared voice",[](obs_properties_t*,obs_property_t*,void* v){use_import(static_cast<State*>(v));return true;},s);
    obs_properties_add_button2(g,"import_refresh","Refresh import status",[](obs_properties_t*,obs_property_t*,void*){return true;},s);
    obs_property_set_enabled(start,s&&r.status!="running");
    obs_property_set_enabled(cancel,s&&r.status=="running");
    obs_property_set_enabled(use,s&&r.status=="ready");
    if(rvc_stream::ManagedLibrarySetup::read().enabled)
        for(auto key:{"import_python","import_shared","import_template_32","import_template_40","import_template_48",
                      "import_fcpe","import_worker","import_retrieval_worker"})
            if(auto* field=obs_properties_get(g,key))obs_property_set_visible(field,false);
    obs_properties_add_group(p,"voice_import","Prepare a local voice",OBS_GROUP_NORMAL,g);
}
obs_properties_t* properties(void* ptr){
    auto* p=obs_properties_create();
    obs_properties_add_path(p,"helper","Native worker",OBS_PATH_FILE,"All files (*.*)",sound_preferences::directory(true).c_str());
    sound_model_links::responsibility(p);
    sound_model_links::add(p,"download_models","Get upstream RVC model assets",
        "https://huggingface.co/lj1995/VoiceConversionWebUI/tree/main");
    sound_model_links::add(p,"model_setup","Prepare compatible streaming voice",
        "https://github.com/myrqyry/live-latent-lab.sound/blob/main/docs/rvc-streaming-import-obs.md");
    obs_properties_add_text(p,"model_download_note","Raw RVC assets are not a ready-to-load split ONNX package. Do not download whole runtime archives for this filter. Use only trusted compatible checkpoint files and the local preparation workflow below.",OBS_TEXT_INFO);
    obs_properties_add_path(p,"model","Qualified split ONNX model directory",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("rvc_streaming","RVC-ONNX").c_str());
    obs_properties_add_text(p,"note","Experimental 32/40/48 kHz v2 F0 voice packages, speaker 0. Native CUDA only. 450 ms fixed audio delay once ready; 150 ms processing blocks. Use trusted local exports with a voice.manifest, or the original qualified model. Additional voices need CUDA qualification. Live retrieval controls require the matching retrieval helper and package. Only use voices you are entitled to use.",OBS_TEXT_INFO);
    obs_properties_add_button2(p,"retry_models","Retry models",retry_models,ptr);
    auto* restore=obs_properties_add_button2(p,"restore_voice","Restore last activated voice",restore_voice,ptr);
    bool can_restore=false;
    if(auto*s=static_cast<State*>(ptr)){
        std::lock_guard lock(s->config_mutex);
        can_restore=restore_available(*s);
        if(can_restore){
            std::string note="Previous voice: "+s->last_ready_config.model+" — restore cancels the pending or failed selection and attempts normal CUDA activation. GPU capacity is not reserved.";
            for(auto& c:note)if(c=='<'||c=='>'||c=='&'||static_cast<unsigned char>(c)<32)c=' ';
            obs_properties_add_text(p,"restore_note",note.c_str(),OBS_TEXT_INFO);
        }
    }
    obs_property_set_enabled(restore,can_restore);
    obs_properties_add_button2(p,"refresh_voice_status","Refresh voice status",[](obs_properties_t*,obs_property_t*,void*){return true;},ptr);

    if(auto* s=static_cast<State*>(ptr)){
        auto status=s->status.load();
        obs_properties_add_text(p,"status",status==Loading?"Loading: dry audio":status==WaitingGpu?"Waiting for GPU admission: dry audio":status==Idle?"Idle: resumes on input":status==Ready&&!s->pipeline.failed()?"Ready: native CUDA":"Error: dry audio (retry models)",OBS_TEXT_INFO);
        if(status==Error){
            const auto fault=s->fault.load();
            std::string detail=std::string("Activation / worker fault: ")+rvc_native::fault_code(fault);
            if(fault==Fault::gpu_headroom)detail+=". Free GPU memory may have changed since package verification. Retry or restore the previous voice when memory is available.";
            obs_properties_add_text(p,"voice_fault",detail.c_str(),OBS_TEXT_INFO);
        }

    }
    obs_properties_add_int_slider(p,"pitch","Pitch shift (semitones)",-24,24,1);
    obs_properties_add_float_slider(p,"mix","Wet / dry",0,1,.01);
    obs_properties_add_bool(p,"retrieval_controls","Enable live retrieval controls (requires compatible helper)");
    obs_properties_add_float_slider(p,"retrieval_strength","Retrieval strength",0,1,.01);
    obs_properties_add_float_slider(p,"retrieval_protection","Unvoiced feature protection",0,1,.01);
    obs_properties_add_text(p,"retrieval_note","Enable only with the updated retrieval helper and matching index package. Changing strength or protection takes effect on the next processed block. Protection preserves original features for frames classified as unvoiced; it is not a consonant detector.",OBS_TEXT_INFO);
    library_properties(p,static_cast<State*>(ptr));
    import_properties(p,static_cast<State*>(ptr));
    return p;
}
void snapshot(void* ptr,calldata_t* d){
    auto* s=static_cast<State*>(ptr);auto status=s->status.load();
    calldata_set_string(d,"status",status==Idle?"idle":status==WaitingGpu?"waiting_gpu":status==Loading?"loading":status==Error||s->pipeline.failed()?"error":"ready");
    calldata_set_int(d,"hops",s->hops.load());calldata_set_float(d,"processing_ms",s->ms.load());calldata_set_int(d,"delay_ms",rvc_stream::delay_ms);
}
void recovery_snapshot(void* ptr,calldata_t* d){
    auto* s=static_cast<State*>(ptr);
    calldata_set_int(d,"automatic_retries",s->retries.load());
}
void* create(obs_data_t* d,obs_source_t* source){
    auto* audio=obs_get_audio();if(!audio)return nullptr;auto rate=audio_output_get_sample_rate(audio);auto ch=audio_output_get_channels(audio);
    if((rate!=44100&&rate!=48000)||(ch!=1&&ch!=2))return nullptr;
    try{
        auto s=std::make_unique<State>(rate);s->source=source;update(s.get(),d);
        s->worker=std::thread(run,s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void mqr_inference_recovery_v1(in bool execute, in int revision, in bool confirm, out bool available, out bool clear_required, out int current_revision, out bool accepted)",[](void*data,calldata_t*c){
            auto*s=static_cast<State*>(data);std::lock_guard lock(s->config_mutex);
            const auto rev=s->revision.load();
            const bool available=!s->stop.load()&&s->status.load()==Error;
            const bool accepted=available&&calldata_bool(c,"execute")&&calldata_int(c,"revision")==static_cast<long long>(rev);
            calldata_set_bool(c,"available",available);calldata_set_bool(c,"clear_required",false);calldata_set_int(c,"current_revision",rev);calldata_set_bool(c,"accepted",accepted);
            if(accepted){s->pipeline.fail();++s->revision;s->fault=Fault::none;s->status=Loading;s->wake.notify();}
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_v1(out string status, out int hops, out float processing_ms, out int delay_ms)",snapshot,s.get());
        sound_signals::register_filter_telemetry(source,[](void*ptr,calldata_t*c){
            auto*s=static_cast<State*>(ptr);auto status=s->status.load();
            const char* label=status==Idle?"idle":status==WaitingGpu?"waiting_gpu":status==Loading?"loading":status==Error||s->pipeline.failed()?"error":"ready";
            sound_signals::write_filter_telemetry(c,{label,static_cast<int64_t>(s->hops.load()),s->ms.load(),rvc_stream::delay_ms,
                static_cast<int64_t>(s->pipeline.input_overflows()),static_cast<int64_t>(s->pipeline.wet_underruns()),
                static_cast<int64_t>(s->pipeline.wet_overflows()),static_cast<int64_t>(s->timestamp_gaps.load())});
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_fault_v1(out string code)",[](void*ptr,calldata_t*d){
            auto*s=static_cast<State*>(ptr);std::lock_guard lock(s->config_mutex);
            calldata_set_string(d,"code",rvc_native::fault_code(s->status.load()==Error?s->fault.load():Fault::none));
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_pipeline_faults_v1(out int input_overflows, out int wet_underruns, out int wet_overflows, out int timestamp_gaps, out string last_fault)",[](void*ptr,calldata_t*c){
            auto*s=static_cast<State*>(ptr);
            calldata_set_int(c,"input_overflows",s->pipeline.input_overflows());calldata_set_int(c,"wet_underruns",s->pipeline.wet_underruns());calldata_set_int(c,"wet_overflows",s->pipeline.wet_overflows());calldata_set_int(c,"timestamp_gaps",s->timestamp_gaps.load());calldata_set_string(c,"last_fault",rvc_native::fault_code(s->last_pipeline_fault.load()));
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_retrieval_v1(out bool enabled, out int desired, out int applied, out int worker_generation)",[](void*ptr,calldata_t*c){
            auto*s=static_cast<State*>(ptr);std::lock_guard lock(s->config_mutex);
            const bool ready=s->status.load()==Ready&&!s->pipeline.failed();
            calldata_set_bool(c,"enabled",s->config.retrieval_controls);
            calldata_set_int(c,"desired",s->retrieval.load());
            calldata_set_int(c,"applied",ready&&s->config.retrieval_controls?s->applied_retrieval.load():-1);
            calldata_set_int(c,"worker_generation",s->worker_generation.load());
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_restore_v1(out bool available, out string model, out string helper, out bool retrieval, out int generation, out int revision)",[](void*ptr,calldata_t*c){
            auto*s=static_cast<State*>(ptr);std::lock_guard lock(s->config_mutex);
            calldata_set_bool(c,"available",restore_available(*s));
            calldata_set_string(c,"model",s->last_ready_config.model.c_str());
            calldata_set_string(c,"helper",s->last_ready_config.helper.c_str());
            calldata_set_bool(c,"retrieval",s->last_ready_config.retrieval_controls);
            calldata_set_int(c,"generation",s->last_ready_generation);
            calldata_set_int(c,"revision",s->revision.load());
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_library_checks_v1(out string setup, out string package, out string detail, out string output)",[](void* ptr,calldata_t*c){
            auto*s=static_cast<State*>(ptr);auto setup=s->setup_check.snapshot(),package=s->package_check.snapshot();
            calldata_set_string(c,"setup",setup.status.c_str());calldata_set_string(c,"package",package.status.c_str());
            calldata_set_string(c,"detail",package.detail.c_str());calldata_set_string(c,"output",package.output.c_str());
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_qualification_v1(out string status, out string detail, out string output)",[](void* ptr,calldata_t*c){
            auto r=static_cast<State*>(ptr)->qualification.snapshot();
            calldata_set_string(c,"status",r.status.c_str());calldata_set_string(c,"detail",r.detail.c_str());calldata_set_string(c,"output",r.output.c_str());
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_import_v1(out string status, out string detail, out string output, out string helper, out bool retrieval)",[](void* ptr,calldata_t* c){
            auto r=static_cast<State*>(ptr)->import_job.snapshot();
            calldata_set_string(c,"status",r.status.c_str());calldata_set_string(c,"detail",r.detail.c_str());
            calldata_set_string(c,"output",r.output.c_str());calldata_set_string(c,"helper",r.helper.c_str());calldata_set_bool(c,"retrieval",r.retrieval);
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_pressure_v1(out bool published, out int events, out int releases)",[](void*ptr,calldata_t*c){
            auto*s=static_cast<State*>(ptr);
            calldata_set_bool(c,"published",s->pressure_published.load());
            calldata_set_int(c,"events",s->pressure_events.load());
            calldata_set_int(c,"releases",s->pressure_releases.load());
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_resident_recovery_v1(out int resident_resets)",[](void*ptr,calldata_t*c){
            calldata_set_int(c,"resident_resets",static_cast<State*>(ptr)->resident_resets.load());
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_streaming_recovery_v1(out int automatic_retries)",recovery_snapshot,s.get());
        return s.release();
    }catch(...){return nullptr;}
}
void destroy(void* ptr){auto* s=static_cast<State*>(ptr);s->stop=true;s->import_job.cancel();s->package_check.cancel();s->setup_check.cancel();s->qualification.cancel();s->wake.notify();if(s->worker.joinable())s->worker.join();delete s;}
obs_audio_data* audio(void* ptr,obs_audio_data* a){
    auto* s=static_cast<State*>(ptr);if(!a||!a->data[0]||!a->frames)return a;
    ++s->activity;
    if(s->idle_wait.load(std::memory_order_acquire))s->wake.notify();
    if(!s->started){if(s->status.load(std::memory_order_acquire)!=Ready)return a;s->started=true;}
    const bool was_failed=s->pipeline.failed();
    if(s->expected&&(a->timestamp>s->expected?a->timestamp-s->expected:s->expected-a->timestamp)>80000000){
        s->timestamp_gaps.fetch_add(1,std::memory_order_relaxed);
        s->pipeline.fail();s->pipeline.clear_dry_history();
    }
    s->expected=a->timestamp+uint64_t(a->frames)*1000000000/s->rate;
    s->pipeline.process(reinterpret_cast<float*>(a->data[0]),reinterpret_cast<float*>(a->data[1]),a->frames,s->mix.load());
    if((!was_failed&&s->pipeline.failed())||s->pipeline.input_ready())s->wake.notify();
    return a;
}
}
void register_sound_rvc_streaming(){
    obs_source_info info{};info.id="lll.sound.stts_rvc_streaming_filter";info.type=OBS_SOURCE_TYPE_FILTER;info.output_flags=OBS_SOURCE_AUDIO;
    info.get_name=name;info.create=create;info.destroy=destroy;info.get_defaults=defaults;info.get_properties=properties;info.update=update;info.filter_audio=audio;obs_register_source(&info);
}
