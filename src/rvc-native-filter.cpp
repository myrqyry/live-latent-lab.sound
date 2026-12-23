#include "framework/preferences.hpp"
// Opt-in native RVC. The GPU runtime lives in a private child process.
#include <obs-module.h>
#include "framework/model_links.hpp"
#include "framework/model_install_obs.hpp"
#include <media-io/audio-io.h>
#include "framework/rvc_native_protocol.hpp"
#include "framework/rvc_window.hpp"
#include "framework/rvc_resident_slot.hpp"
#include "framework/rt_wake.hpp"
#include "framework/worker_recovery.hpp"
#include "framework/gpu-init-admission.hpp"
#include "framework/sola_stitcher.hpp"
#include "runtime/posix-child.hpp"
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
    std::string helper,library,model,voice,index,packaged,speaker;
    bool legacy=false;
    bool operator==(const Config& o)const{
        return helper==o.helper&&library==o.library&&model==o.model&&voice==o.voice&&
            index==o.index&&packaged==o.packaged&&speaker==o.speaker&&legacy==o.legacy;
    }
};
struct State{
    size_t rate;
    rvc_native::Pipeline pipeline;
    stts::RtWake wake;
    std::atomic<bool> stop{false};
    std::atomic<int> status{Loading},pitch{0};
    std::atomic<Fault> fault{Fault::none},last_pipeline_fault{Fault::none};
    std::atomic<uint64_t> timestamp_gaps{0};
    std::atomic<bool> pitch_median{true};
    std::atomic<float> mix{1},ms{0},retrieval{0},rms_mix{.25f},protection{.33f};
    std::atomic<uint64_t> hops{0},retries{0},revision{0},activity{0};
    std::atomic<bool> idle_wait{false};
    std::mutex config_mutex;
    Config config;
    std::thread worker;
    sound_model_install::Controls install{sound_model_install::rvc,"rvc","RVC-GGUF"};
    bool started=false;
    uint64_t expected=0;
    explicit State(size_t r):rate(r),pipeline(r){}
};
struct Child{
    State& s;const Config& config;const uint64_t revision;
    int fd=-1;starter::runtime::PosixChild child_;uint32_t seq=0;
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
        std::array<std::string,8> args{config.helper,config.library,config.model,"cuda",config.voice,config.index,config.packaged,config.speaker};
        std::array<char*,9> argv{};for(size_t i=0;i<args.size();++i)argv[i]=args[i].data();
        pid_t pid=-1;
        if(posix_spawn(&pid,args[0].c_str(),&actions,nullptr,argv.data(),environ))throw Failure(Fault::spawn_failed);
        child_.adopt(pid);
    }
    bool transfer(void* bytes,size_t size,bool write,std::chrono::steady_clock::time_point deadline,bool cold){
        auto* p=static_cast<char*>(bytes);
        while(size&&!s.stop.load()&&s.revision.load()==revision&&(cold||!s.pipeline.failed())&&std::chrono::steady_clock::now()<deadline){
            pollfd e{fd,short(write?POLLOUT:POLLIN),0};int n=poll(&e,1,20);
            if(n<0&&errno==EINTR)continue;if(n<0)return false;if(!n)continue;
            if(!(e.revents&(write?POLLOUT:POLLIN)))return false;
            auto m=write?send(fd,p,size,MSG_NOSIGNAL|MSG_DONTWAIT):recv(fd,p,size,MSG_DONTWAIT);
            if(m<0&&(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK))continue;
            if(m<=0)return false;p+=m;size-=size_t(m);
        }
        return size==0;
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
    void convert(std::array<float,16000>& pcm,int pitch,bool cold,float blend,std::vector<float>& out){
        using namespace rvc_native;
        Request r{magic,++seq,uint32_t(pcm.size()),uint32_t(s.rate),pitch,blend,s.rms_mix.load(),s.protection.load(),s.pitch_median.load()?1u:0u};Reply q{};
        auto end=std::chrono::steady_clock::now()+(cold?45s:1500ms);
        if(!transfer(&r,sizeof r,true,end,cold)||!transfer(pcm.data(),sizeof(pcm),true,end,cold)||!transfer(&q,sizeof q,false,end,cold))throw Failure(transfer_fault(end,cold));
        if(q.magic!=magic||q.sequence!=r.sequence)throw Failure(Fault::invalid_reply);
        if(q.status)throw Failure(Fault::worker_rejected);
        if(q.frames<s.rate*88/100||q.frames>s.rate)throw Failure(Fault::invalid_reply);
        out.resize(q.frames);
        if(!transfer(out.data(),out.size()*sizeof(float),false,end,cold))throw Failure(transfer_fault(end,cold));
        if(!std::all_of(out.begin(),out.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1;}))throw Failure(Fault::invalid_reply);
    }
};
void run(State* s){
    stts::WorkerRecovery budget(60); // 30 seconds of actual 500 ms hops
    uint64_t attempt_revision=0;
    while(!s->stop.load()){
        Config config;uint64_t revision;
        {
            std::lock_guard<std::mutex> lock(s->config_mutex);
            config=s->config;revision=s->revision.load();
            s->fault=Fault::none;s->status.store(Loading,std::memory_order_release);
        }
        if(attempt_revision!=revision){attempt_revision=revision;budget.reset();}
        bool initialized=false,idle=false;
        Fault failure=Fault::none;
        uint64_t idle_activity=0;
        const auto in_before=s->pipeline.input_overflows(),under_before=s->pipeline.wet_underruns(),out_before=s->pipeline.wet_overflows(),gaps_before=s->timestamp_gaps.load();
        try{
            if(config.legacy)throw Failure(Fault::configuration);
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
            Child worker(*s,config,revision);worker.start();
            std::array<float,16000> warm{};
            for(size_t i=0;i<warm.size();++i)warm[i]=.05f*std::sin(6.28318530718*220*i/16000.);
            std::vector<float> output;output.reserve(s->rate);
            const auto blend=[&]{return config.index.empty()&&!config.voice.empty()?0.f:s->retrieval.load();};
            worker.convert(warm,0,true,config.index.empty()?blend():0.5f,output);
            admission.release();
            rvc_native::Window window(s->rate);
            std::vector<float> l(s->rate),r(s->rate);
            stts::SolaStitcher stitch({s->rate/2,s->rate/25,s->rate/50});
            std::vector<float> hop(s->rate/2);
            {
                std::lock_guard<std::mutex> lock(s->config_mutex);
                if(s->stop.load())return;
                if(s->revision.load()!=revision)continue;
                if(s->pipeline.failed()&&!s->pipeline.restart())
                    throw std::runtime_error("RVC recovery epoch unavailable");
                initialized=true;
                s->status.store(Ready,std::memory_order_release);
            }
            auto last=std::chrono::steady_clock::now();
            auto activity=s->activity.load();
            while(!s->stop.load()&&!s->pipeline.failed()&&s->revision.load()==revision){
                const auto ticket=s->wake.sequence();
                const auto current=s->activity.load();
                if(current!=activity){activity=current;last=std::chrono::steady_clock::now();}
                auto n=window.needed();
                if(!s->pipeline.worker_prepare()||!s->pipeline.read(l.data(),r.data(),n)){
                    if(std::chrono::steady_clock::now()-last>30s){
                        idle=true;idle_activity=activity;
                        s->pipeline.fail();break;
                    }
                    if(!s->stop.load()&&!s->pipeline.failed())s->wake.wait(ticket,100);
                    continue;
                }
                auto t=std::chrono::steady_clock::now();auto pcm=window.push(l.data(),r.data(),n);
                worker.convert(pcm,s->pitch.load(),false,blend(),output);
                auto offset=s->rate*24/100;
                stitch.push_into(output.data()+offset,output.size()-offset,hop.data(),hop.size());
                if(!s->pipeline.write(hop.data()))break;
                s->ms=float(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());
                ++s->hops;budget.on_success();
            }
        }catch(const Failure& e){
            failure=e.code;
            if(!s->stop.load()&&s->revision.load()==revision)blog(LOG_WARNING,"[Sound RVC] %s",e.what());
        }catch(const std::exception& e){
            failure=Fault::unknown;
            if(!s->stop.load()&&s->revision.load()==revision)
                blog(LOG_WARNING,"[Sound RVC] %s",e.what());
        }catch(...){
            failure=Fault::unknown;
            if(!s->stop.load()&&s->revision.load()==revision)
                blog(LOG_WARNING,"[Sound RVC] Unknown worker failure");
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
                blog(LOG_WARNING,"[Sound RVC] transport fault %s input_overflow=%llu wet_underrun=%llu wet_overflow=%llu timestamp_gap=%llu",rvc_native::fault_code(failure),(unsigned long long)in,(unsigned long long)under,(unsigned long long)out,(unsigned long long)gaps);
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
const char* name(void*){return "lll.sound Voice Conversion (RVC CUDA)";}
void defaults(obs_data_t* d){
    obs_data_set_default_double(d,"mix",1);obs_data_set_default_int(d,"pitch",0);obs_data_set_default_double(d,"retrieval",0);
    obs_data_set_default_string(d,"packaged_voice","default");obs_data_set_default_int(d,"speaker_id",0);
    obs_data_set_default_double(d,"rms_mix",.25);obs_data_set_default_double(d,"unvoiced_protection",.33);obs_data_set_default_bool(d,"pitch_median",true);
    if(const char* home=std::getenv("HOME")){
        std::string base=std::string(home)+"/.local/share/live-latent-lab-sound/rvc";
        obs_data_set_default_string(d,"helper",(base+"/rvc-native-worker-v3").c_str());
        obs_data_set_default_string(d,"library",(base+"/libaudiocpp.so.0.1.0").c_str());
        std::error_code ec;
        if(std::filesystem::is_regular_file(std::filesystem::u8path(base+"/rvc-f16.gguf"),ec))
            obs_data_set_default_string(d,"model",(base+"/rvc-f16.gguf").c_str());
    }
}
void update(void* ptr,obs_data_t* d){
    auto* s=static_cast<State*>(ptr);s->pitch=int(std::clamp<int64_t>(obs_data_get_int(d,"pitch"),-24,24));
    double retrieval=obs_data_get_double(d,"retrieval");s->retrieval=std::isfinite(retrieval)?std::clamp(float(retrieval),0.f,1.f):0.f;
    auto unit=[&](const char* k,float fallback){double v=obs_data_get_double(d,k);return std::isfinite(v)?std::clamp(float(v),0.f,1.f):fallback;};
    s->rms_mix=unit("rms_mix",.25f);s->protection=unit("unvoiced_protection",.33f);s->pitch_median=obs_data_get_bool(d,"pitch_median");
    double mix=obs_data_get_double(d,"mix");s->mix=std::isfinite(mix)?std::clamp(float(mix),0.f,1.f):0;
    Config c{sound_preferences::runtime_value(d,"rvc_helper","helper"),sound_preferences::runtime_value(d,"rvc_library","library"),
        obs_data_get_string(d,"model"),obs_data_get_string(d,"voice_checkpoint"),
        obs_data_get_string(d,"retrieval_index"),obs_data_get_string(d,"packaged_voice"),
        std::to_string(std::clamp<int64_t>(obs_data_get_int(d,"speaker_id"),0,65535))};
    c.legacy=obs_data_has_user_value(d,"voice_path")&&*obs_data_get_string(d,"voice_path")&&
        !obs_data_has_user_value(d,"model")&&c.voice.empty();
    std::lock_guard<std::mutex> lock(s->config_mutex);
    if(!(c==s->config)||!s->revision.load()){
        if(s->revision.load())s->pipeline.fail();
        s->config=std::move(c);++s->revision;s->fault=Fault::none;
        s->status.store(Loading,std::memory_order_release);s->wake.notify();
    }
}
bool retry_models(obs_properties_t*,obs_property_t*,void* data){
    auto* s=static_cast<State*>(data);if(!s)return false;
    std::lock_guard<std::mutex> lock(s->config_mutex);
    s->pipeline.fail();++s->revision;s->fault=Fault::none;s->status.store(Loading,std::memory_order_release);
    s->wake.notify();return true;
}
obs_properties_t* properties(void* ptr){
    auto* p=obs_properties_create();
    obs_properties_add_path(p,"helper","Native worker",OBS_PATH_FILE,"All files (*.*)",sound_preferences::directory(true).c_str());
    sound_preferences::hide_managed_runtime(p,"rvc_helper","helper");
    obs_properties_add_path(p,"library","CUDA runtime",OBS_PATH_FILE,"Shared library (*.so*)",sound_preferences::directory(true).c_str());
    sound_preferences::hide_managed_runtime(p,"rvc_library","library");
    sound_model_links::responsibility(p);
    sound_model_links::add(p,"download_model","Download qualified RVC GGUF (1.26 GB)",
        "https://huggingface.co/audio-cpp/audio.cpp-gguf/resolve/46877f63ff8a2e4704b4925176a40e9b3e9d456e/RVC-GGUF/rvc-f16.gguf");
    obs_properties_add_text(p,"model_download_note","Select rvc-f16.gguf below. Verify that you have rights to use the embedded voices; individual voice rights are not verified. The CUDA worker and runtime are also required.",OBS_TEXT_INFO);
    sound_model_links::add(p,"model_setup","RVC runtime and model setup",
        "https://github.com/myrqyry/live-latent-lab.sound/blob/main/docs/native-rvc.md");
    sound_model_install::Controls::properties(p,ptr?&static_cast<State*>(ptr)->install:nullptr);
    obs_properties_add_path(p,"model","RVC GGUF package",OBS_PATH_FILE,"GGUF (*.gguf)",sound_preferences::model_directory("rvc","RVC-GGUF").c_str());
    auto root=sound_preferences::model_directory("rvc_voices","RVC-GGUF/voices");
    if(root.empty())if(const char* home=std::getenv("HOME"))root=std::string(home)+"/.local/share/live-latent-lab-sound/rvc/voice-library";
    auto* voices=obs_properties_add_list(p,"packaged_voice","Packaged voice (if no checkpoint)",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    for(auto id:{"default","manthos","chocola","fraise"})obs_property_list_add_string(voices,id,id);
    obs_properties_add_int(p,"speaker_id","Speaker ID (checkpoint dependent)",0,65535,1);
    obs_properties_add_path(p,"voice_checkpoint","Voice checkpoint (optional)",OBS_PATH_FILE,"RVC checkpoints (*.pth *.pt)",root.c_str());
    obs_properties_add_path(p,"retrieval_index","Retrieval index (optional)",OBS_PATH_FILE,"FAISS index (*.index)",root.c_str());
    obs_properties_add_float_slider(p,"retrieval","Retrieval blend",0,1,.01);
    obs_properties_add_float_slider(p,"rms_mix","RMS envelope mix (0=input, 1=converted)",0,1,.01);
    obs_properties_add_float_slider(p,"unvoiced_protection","Unvoiced protection (lower=stronger; ≥0.5 off)",0,1,.01);
    obs_properties_add_bool(p,"pitch_median","RMVPE median filtering");
    obs_properties_add_text(p,"note","Monophonic CUDA conversion. Empty checkpoint uses the selected packaged voice and its embedded index. Custom voices need a matching index for retrieval. Voice, speaker ID, index and runtime paths reload live. RMVPE is the only pitch extractor. 1.5 s fixed delay after loading. Faults retain aligned delayed dry and retry up to three times. Idle worker releases CUDA and resumes on input. Retry models to reload explicitly. Only use voices you are entitled to use.",OBS_TEXT_INFO);
    obs_properties_add_button2(p,"retry_models","Retry models",retry_models,ptr);
    if(auto* s=static_cast<State*>(ptr)){
        auto status=s->status.load();
        obs_properties_add_text(p,"status",status==Loading?"Loading: dry audio":status==WaitingGpu?"Waiting for GPU admission: dry audio":status==Idle?"Idle: resumes on input":status==Ready&&!s->pipeline.failed()?"Ready: native CUDA":"Error: dry audio (retry models)",OBS_TEXT_INFO);
    }
    obs_properties_add_int_slider(p,"pitch","Pitch shift (semitones)",-24,24,1);
    obs_properties_add_float_slider(p,"mix","Wet / dry",0,1,.01);return p;
}
void snapshot(void* ptr,calldata_t* d){
    auto* s=static_cast<State*>(ptr);auto status=s->status.load();
    calldata_set_string(d,"status",status==Idle?"idle":status==WaitingGpu?"waiting_gpu":status==Loading?"loading":status==Error||s->pipeline.failed()?"error":"ready");
    calldata_set_int(d,"hops",s->hops.load());calldata_set_float(d,"processing_ms",s->ms.load());calldata_set_int(d,"delay_ms",1500);
}
void recovery_snapshot(void* ptr,calldata_t* d){
    auto* s=static_cast<State*>(ptr);
    calldata_set_int(d,"automatic_retries",s->retries.load());
}
void* create(obs_data_t* d,obs_source_t* source){
    auto* audio=obs_get_audio();if(!audio)return nullptr;auto rate=audio_output_get_sample_rate(audio);auto ch=audio_output_get_channels(audio);
    if((rate!=44100&&rate!=48000)||(ch!=1&&ch!=2))return nullptr;
    try{
        auto s=std::make_unique<State>(rate);s->install.source=source;update(s.get(),d);
        s->worker=std::thread(run,s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void mqr_inference_recovery_v1(in bool execute, in int revision, in bool confirm, out bool available, out bool clear_required, out int current_revision, out bool accepted)",[](void*data,calldata_t*c){
            auto*s=static_cast<State*>(data);std::lock_guard lock(s->config_mutex);
            const auto rev=s->revision.load();
            const bool available=!s->stop.load()&&s->status.load()==Error;
            const bool accepted=available&&calldata_bool(c,"execute")&&calldata_int(c,"revision")==static_cast<long long>(rev);
            calldata_set_bool(c,"available",available);calldata_set_bool(c,"clear_required",false);calldata_set_int(c,"current_revision",rev);calldata_set_bool(c,"accepted",accepted);
            if(accepted){s->pipeline.fail();++s->revision;s->fault=Fault::none;s->status=Loading;s->wake.notify();}
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_native_v1(out string status, out int hops, out float processing_ms, out int delay_ms)",snapshot,s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_fault_v1(out string code)",[](void*ptr,calldata_t*d){
            auto*s=static_cast<State*>(ptr);std::lock_guard lock(s->config_mutex);
            calldata_set_string(d,"code",rvc_native::fault_code(s->status.load()==Error?s->fault.load():Fault::none));
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_pipeline_faults_v1(out int input_overflows, out int wet_underruns, out int wet_overflows, out int timestamp_gaps, out string last_fault)",[](void*ptr,calldata_t*c){
            auto*s=static_cast<State*>(ptr);
            calldata_set_int(c,"input_overflows",s->pipeline.input_overflows());calldata_set_int(c,"wet_underruns",s->pipeline.wet_underruns());calldata_set_int(c,"wet_overflows",s->pipeline.wet_overflows());calldata_set_int(c,"timestamp_gaps",s->timestamp_gaps.load());calldata_set_string(c,"last_fault",rvc_native::fault_code(s->last_pipeline_fault.load()));
        },s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_rvc_recovery_v1(out int automatic_retries)",recovery_snapshot,s.get());
        return s.release();
    }catch(...){return nullptr;}
}
void destroy(void* ptr){auto* s=static_cast<State*>(ptr);s->stop=true;s->wake.notify();if(s->worker.joinable())s->worker.join();delete s;}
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
void register_sound_rvc(){
    sound_model_install::initialize();
    obs_source_info info{};info.id="lll.sound.stts_rvc_filter";info.type=OBS_SOURCE_TYPE_FILTER;info.output_flags=OBS_SOURCE_AUDIO;
    info.get_name=name;info.create=create;info.destroy=destroy;info.get_defaults=defaults;info.get_properties=properties;info.update=update;info.filter_audio=audio;obs_register_source(&info);
}
