#include "framework/preferences.hpp"
// LocalVocal-inspired local captions, with Sound's bounded audio-tap design.
// No upstream code copied. Audio is always returned unchanged.
#include <obs-module.h>
#include <media-io/audio-resampler.h>
#include <media-io/audio-io.h>
#include <callback/proc.h>
#include <util/platform.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "engines/stt_backend.hpp"
#include "framework/stt_capture.hpp"
#include "framework/stt_preroll.hpp"
#include "framework/stt_config.hpp"
#include "framework/stt_caption_history.hpp"
#include "framework/stt_wake.hpp"
#include "interop/sound_signal_client.hpp"
#ifdef SOUND_WITH_ZIPFORMER
#include "framework/model_install_obs.hpp"
#endif
#ifdef SOUND_WITH_TRANSLATION
#include "engines/translation_native.hpp"
#include "framework/translation_worker.hpp"
#ifdef SOUND_WITH_HYMT
#include "engines/translation_hymt_bridge.hpp"
#endif
#endif
namespace {
using namespace std::chrono_literals;
using Config = stts::SttConfig;
constexpr int hz=16000,frame_size=320;
struct CaptionBridge {
    std::mutex mutex;
    std::string desired_target,desired_text,owned_target,owned_text;
    bool queued=false,closed=false;
};
struct State {
    obs_source_t* context;
    const unsigned rate,channels;
    stts::SttCapture capture;
    stts::SttWake wake;
    std::atomic<bool> stopping{false},accept{false},gap{false},while_muted{false},enabled{false},attached{false};
    std::atomic<uint64_t> epoch{1},revision{1},hot_revision{1},dropped{0};
    std::mutex control;
    Config cfg;
    std::mutex result;
    std::string status="loading",text,partial_text;
    // Worker-owned load outcome, exposed under the existing result mutex.
    uint64_t load_revision=0;
    std::string load_reason,load_device;
    uint64_t partial_epoch=0,partial_ms=0,result_revision=0;
    uint64_t sequence=0,inference_ms=0,publication_epoch=0;
    std::chrono::steady_clock::time_point observed{},partial_observed{};
    std::shared_ptr<CaptionBridge> captions=std::make_shared<CaptionBridge>();
#ifdef SOUND_WITH_ZIPFORMER
    sound_model_install::Controls zipformer_install{
        sound_model_install::zipformer_set.data(),
        sound_model_install::zipformer_set.size(),
        "zipformer","STT/Zipformer","zipformer_model_dir"};
#endif
#ifdef SOUND_WITH_TRANSLATION
    std::shared_ptr<CaptionBridge> translated_captions=std::make_shared<CaptionBridge>();
    std::atomic<uint64_t> translation_revision{1};
    std::mutex translated_result;
    std::string translated_status="off",translated_text,translated_error;
    uint64_t translated_epoch=0,translated_rev=0,translated_sequence=0,translation_dropped=0;
    std::chrono::steady_clock::time_point translated_at{};
#endif
    std::thread worker;
    State(obs_source_t* c,unsigned r,unsigned n):context(c),rate(r),channels(n){}
};
bool is_text(obs_source_t* source){
    const char* raw=source?obs_source_get_unversioned_id(source):nullptr;
    return raw&&(std::string(raw)=="text_ft2_source"||std::string(raw)=="text_gdiplus");
}
Config config(obs_data_t* d){
    Config c;
    const auto runtime=sound_preferences::RuntimeOverrides::read();
    c.backend=obs_data_get_string(d,"backend");
    c.moshi_model_root=obs_data_get_string(d,"moshi_model_root");
    c.vibeasr_model_root=obs_data_get_string(d,"vibeasr_model_root");
    c.vibeasr_worker=runtime.value(d,"vibeasr_worker","vibeasr_worker");
    c.vibeasr_threads=int(std::clamp<int64_t>(obs_data_get_int(d,"vibeasr_threads"),1,8));
    c.moshi_worker=runtime.value(d,"moshi_worker","moshi_worker");
    c.moshi_q4_model=obs_data_get_string(d,"moshi_q4_model");
    c.moshi_runtime=runtime.value(d,"moshi_runtime","moshi_runtime");
    c.zipformer_model=obs_data_get_string(d,"zipformer_model_dir");
    c.zipformer_threads=int(std::clamp<int64_t>(obs_data_get_int(d,"zipformer_threads"),1,8));
    c.nemotron_model=obs_data_get_string(d,"nemotron_model_path");
    c.nemotron_library=runtime.value(d,"nemotron_library","nemotron_library");
    c.nemotron_language=obs_data_get_string(d,"nemotron_language");
    c.nemotron_device=obs_data_get_string(d,"nemotron_device");
    if(c.nemotron_device!="cpu"&&c.nemotron_device!="cuda")c.nemotron_device="auto";
    c.parakeet_model=obs_data_get_string(d,"parakeet_model_path");
    c.parakeet_library=runtime.value(d,"mediapipe","parakeet_library");
    c.parakeet_device=obs_data_get_string(d,"parakeet_device");
    if(c.parakeet_device!="cpu"&&c.parakeet_device!="gpu")c.parakeet_device="auto";
    c.model=obs_data_get_string(d,"model_path");c.target=obs_data_get_string(d,"caption_target");
    c.whisper_device=obs_data_get_string(d,"whisper_device");
    if(c.whisper_device!="cpu"&&c.whisper_device!="cuda")c.whisper_device="auto";
    c.language=obs_data_get_string(d,"language");c.prompt=obs_data_get_string(d,"initial_prompt");
    if(c.prompt.size()>1024)c.prompt.clear();
    auto get=[&](const char* k,int a,int b){return int(std::clamp<int64_t>(obs_data_get_int(d,k),a,b));};
    auto bounded=[&](const char* k,double a,double b,float fallback){double v=obs_data_get_double(d,k);return std::isfinite(v)?float(std::clamp(v,a,b)):fallback;};
    auto& w=c.whisper_decode;
    w.beam=obs_data_get_bool(d,"whisper_beam");w.best_of=get("whisper_best_of",1,8);w.beam_size=get("whisper_beam_size",1,8);
    w.temperature=bounded("whisper_temperature",0,1,0);w.temperature_increment=bounded("whisper_temperature_inc",0,1,.2f);
    w.entropy=bounded("whisper_entropy",0,5,2.4f);w.logprob=bounded("whisper_logprob",-5,0,-1);
    w.no_speech=bounded("whisper_no_speech",0,1,.6f);
    w.suppress_blank=obs_data_get_bool(d,"whisper_suppress_blank");w.suppress_nst=obs_data_get_bool(d,"whisper_suppress_nst");
    c.zipformer_decode.beam=obs_data_get_bool(d,"zipformer_beam");c.zipformer_decode.paths=get("zipformer_paths",1,8);
    c.zipformer_decode.blank_penalty=bounded("zipformer_blank_penalty",0,3,0);
    c.nemotron_threads=get("nemotron_threads",1,std::max(1u,std::thread::hardware_concurrency()));
    c.nemotron_right=int(obs_data_get_int(d,"nemotron_right_context"));
    c.threads=get("threads",1,16);c.threshold=get("voice_threshold_db",-65,-20);
    c.silence=get("silence_ms",200,2000);c.max_phrase=get("max_phrase_ms",1500,15000);
    c.hold=get("caption_hold_ms",1000,30000);c.caption_lines=get("caption_lines",1,8);
    c.translate=obs_data_get_bool(d,"translate");c.while_muted=obs_data_get_bool(d,"process_muted");
#ifdef SOUND_WITH_TRANSLATION
    auto& tr=c.translation;
    tr.enabled=obs_data_get_bool(d,"translation_enabled");
    tr.backend=obs_data_get_string(d,"translation_backend");
    tr.model=obs_data_get_string(d,tr.backend=="hymt"?"translation_hymt_model":"translation_model");
    tr.device=obs_data_get_string(d,"translation_device");
    tr.source=obs_data_get_string(d,"translation_source_lang");
    tr.target=obs_data_get_string(d,"translation_target_lang");
    tr.caption_target=obs_data_get_string(d,"translated_caption_target");
#endif
    return c;
}
void caption(State&,const std::string&,const std::string&,uint64_t,bool);
#ifdef SOUND_WITH_TRANSLATION
void clear_translation(State&,const char*,bool close=false);
#endif
void update(void* ptr,obs_data_t* d){
    auto* s=static_cast<State*>(ptr);
    auto c=config(d);
    bool reload=false,target_changed=false;
#ifdef SOUND_WITH_TRANSLATION
    bool translation_changed=false;
#endif
    {
        std::lock_guard lock(s->control);
        reload=stts::requires_model_reload(s->cfg,c);
        target_changed=s->cfg.target!=c.target;
#ifdef SOUND_WITH_TRANSLATION
        translation_changed=s->cfg.translation!=c.translation||target_changed||reload;
        if(translation_changed)++s->translation_revision;
#endif
        s->cfg=std::move(c);
        s->while_muted=s->cfg.while_muted;
        if(reload){
            s->accept=false;
            ++s->epoch;++s->revision;
        }else{
            ++s->hot_revision;
        }
    }
    if(reload||target_changed)caption(*s,"","",0,false);
#ifdef SOUND_WITH_TRANSLATION
    if(translation_changed)clear_translation(*s,"off");
#endif
    s->wake.notify();
}
void set_status(State& s,const char* status){
    std::lock_guard lock(s.result);
    s.status=status;s.text.clear();s.publication_epoch=0;s.partial_text.clear();s.partial_epoch=0;
}
// Target is explicitly user-selected, stable by UUID, with a type and
// ownership check when clearing. No UI/property refresh from audio thread.
bool write_caption(const std::string& target,const std::string& text,const std::string* expected=nullptr){
    if(target.empty())return false;
    auto* source=obs_get_source_by_uuid(target.c_str());
    if(!source)return false;
    bool ok=false;
    if(is_text(source)){
        auto* settings=obs_source_get_settings(source);
        if(!obs_data_get_bool(settings,"from_file")&&
           (!expected||*expected==obs_data_get_string(settings,"text"))){
            auto* change=obs_data_create();obs_data_set_string(change,"text",text.c_str());
            obs_source_update(source,change);obs_data_release(change);ok=true;
        }
        obs_data_release(settings);
    }
    obs_source_release(source);return ok;
}
// This task changes text settings only. It never rebuilds properties,
// drives a property callback, or retains a raw filter pointer.
void caption_task(void* ptr){
    std::unique_ptr<std::shared_ptr<CaptionBridge>> task(static_cast<std::shared_ptr<CaptionBridge>*>(ptr));
    auto& b=**task;
    std::string target,text,old_target,old_text;
    {
        std::lock_guard lock(b.mutex);
        target=b.closed?"":b.desired_target;
        text=b.closed?"":b.desired_text;
        old_target=b.owned_target;old_text=b.owned_text;
        b.queued=false;
    }
    if(!old_text.empty()&&(target!=old_target||text.empty()))
        write_caption(old_target,"",&old_text);
    bool sent=!target.empty()&&!text.empty()&&write_caption(target,text);
    {
        std::lock_guard lock(b.mutex);
        b.owned_target=sent?target:"";b.owned_text=sent?text:"";
    }
}
void caption_to(State& s,std::shared_ptr<CaptionBridge> b,const std::string& target,const std::string& text,uint64_t epoch,bool close,uint64_t translation_rev=0){
    bool enqueue=false;
    {
        std::lock_guard lock(b->mutex);
        if(epoch&&s.epoch!=epoch)return;
#ifdef SOUND_WITH_TRANSLATION
        if(translation_rev&&s.translation_revision!=translation_rev)return;
#else
        (void)translation_rev;
#endif
        if(b->closed)return;
        b->closed=close;
        b->desired_target=target;b->desired_text=text;
        if(!b->queued){b->queued=true;enqueue=true;}
    }
    if(enqueue)obs_queue_task(OBS_TASK_UI,caption_task,new std::shared_ptr<CaptionBridge>(std::move(b)),false);
}
void caption(State& s,const std::string& target,const std::string& text,uint64_t epoch=0,bool close=false){
    caption_to(s,s.captions,target,text,epoch,close);
}
#ifdef SOUND_WITH_TRANSLATION
// One shared worker owns exactly one resident session across backends.
class TranslationEngine {
    sound_translation::Engine m2m_;
#ifdef SOUND_WITH_HYMT
    std::unique_ptr<sound_translation::HyMtBridge> hymt_;
#endif
    bool use_hymt_=false;
public:
    bool open(const std::string& model,const std::string& device,const std::string& backend,std::string& error){
        close();
        if(backend=="m2m100")return m2m_.open(model,device,error);
#ifdef SOUND_WITH_HYMT
        if(backend=="hymt"){
            if(!hymt_){
                char* path=obs_module_file("translation-hymt/liblll-hymt-llama.so.0");
                if(!path){error="Missing native Hy-MT3 runtime";return false;}
                std::string library(path);bfree(path);
                hymt_=std::make_unique<sound_translation::HyMtBridge>(std::move(library));
            }
            use_hymt_=hymt_->open(model,device,error);
            return use_hymt_;
        }
#endif
        error="Selected translation backend unavailable";return false;
    }
    bool translate(const std::string& text,const std::string& from,const std::string& to,std::string& out,std::string& error){
#ifdef SOUND_WITH_HYMT
        if(use_hymt_)return hymt_->translate(text,from,to,out,error);
#endif
        return m2m_.translate(text,from,to,out,error);
    }
    void close(){
        m2m_.close();
#ifdef SOUND_WITH_HYMT
        if(hymt_)hymt_->close();
#endif
        use_hymt_=false;
    }
};
using TranslationWorker=sound_translation::Worker<TranslationEngine>;
std::mutex translation_worker_mutex;
std::unique_ptr<TranslationWorker> translation_worker;
std::optional<sound_translation::Ticket> submit_translation(sound_translation::Request request){
    std::lock_guard lock(translation_worker_mutex);
    if(!translation_worker)translation_worker=std::make_unique<TranslationWorker>();
    return translation_worker->submit(std::move(request));
}
void clear_translation(State& s,const char* status,bool close){
    {
        std::lock_guard lock(s.translated_result);
        s.translated_status=status;s.translated_text.clear();s.translated_error.clear();
        s.translated_epoch=0;s.translated_rev=0;s.translated_sequence=0;
    }
    caption_to(s,s.translated_captions,"","",0,close);
}
void translation_snapshot(void* ptr,calldata_t* d){
    auto& s=*static_cast<State*>(ptr);
    int hold;{std::lock_guard lock(s.control);hold=s.cfg.hold;}
    std::lock_guard lock(s.translated_result);
    const bool fresh=s.enabled&&s.attached&&s.translated_epoch==s.epoch&&
        s.translated_rev==s.translation_revision&&s.translated_status=="ready"&&
        !s.translated_text.empty()&&std::chrono::steady_clock::now()-s.translated_at<=std::chrono::milliseconds(hold);
    calldata_set_bool(d,"available",fresh);
    calldata_set_string(d,"status",s.translated_status.c_str());
    calldata_set_string(d,"text",fresh?s.translated_text.c_str():"");
    calldata_set_string(d,"error",s.translated_error.c_str());
    calldata_set_int(d,"sequence",fresh?s.translated_sequence:0);
    calldata_set_int(d,"dropped",s.translation_dropped);
}
#endif
void attached(void* ptr,obs_source_t*){
    auto& s=*static_cast<State*>(ptr);
    s.accept=false;s.enabled=obs_source_enabled(s.context);s.attached=true;++s.epoch;
    s.wake.notify();
}
void detached(void* ptr,obs_source_t*){
    auto& s=*static_cast<State*>(ptr);
    s.accept=false;s.attached=false;++s.epoch;caption(s,"","");
#ifdef SOUND_WITH_TRANSLATION
    clear_translation(s,"off");
#endif
    s.wake.notify();
}
void enabled_changed(void* ptr,calldata_t* d){
    auto& s=*static_cast<State*>(ptr);
    s.accept=false;s.enabled=calldata_bool(d,"enabled");++s.epoch;
    if(!s.enabled)caption(s,"","");
#ifdef SOUND_WITH_TRANSLATION
    if(!s.enabled)clear_translation(s,"off");
#endif
    s.wake.notify();
}
struct Abort {State* s;uint64_t epoch;};
bool aborted(void* p){
    auto& a=*static_cast<Abort*>(p);
    return a.s->stopping.load()||a.s->epoch.load()!=a.epoch;
}
// Diagnose an unsuccessful native open on the worker. Do not use a file
// probe as a substitute for the backend's actual model/runtime validation.
const char* load_failure(const Config& c,const std::filesystem::path& runtime){
    namespace fs=std::filesystem;
    fs::path model,library;
    bool directory=false;
    if(c.backend=="moshi_native"){
        std::error_code ec;
        if(c.moshi_model_root.empty())return "model_unset";
        for(auto file:{"Codes4Fun/stt-1b-en_fr-GGUF/config.json","Codes4Fun/stt-1b-en_fr-GGUF/model.gguf","Codes4Fun/moshi-common/mimi-e351c8d8-125.gguf","Codes4Fun/moshi-common/tokenizer_spm_8k_en_fr.model"})
            if(!fs::is_regular_file(fs::path(c.moshi_model_root)/file,ec))return "model_missing";
        if(!c.moshi_q4_model.empty()&&!fs::is_regular_file(c.moshi_q4_model,ec))return "model_missing";
        if(c.moshi_worker.empty()||c.moshi_runtime.empty())return "runtime_unset";
        if(!fs::is_regular_file(c.moshi_worker,ec)||!fs::is_directory(c.moshi_runtime,ec))return "runtime_missing";
        return "model_error";
    }
    if(c.backend=="vibeasr"){
        std::error_code ec;
        if(c.vibeasr_model_root.empty())return "model_unset";
        for(auto file:{stts::SttVibeAsr::vae_file,stts::SttVibeAsr::lm_file})
            if(!fs::is_regular_file(fs::path(c.vibeasr_model_root)/file,ec))return "model_missing";
        const auto worker=c.vibeasr_worker.empty()?runtime/"sound-vibeasr-worker":fs::path(c.vibeasr_worker);
        if(!fs::is_regular_file(worker,ec))return "runtime_missing";
        return "model_error";
    }
    if(c.backend=="whisper"){model=c.model;library=runtime/"libwhisper.so.1";}
    else if(c.backend=="parakeet"){model=c.parakeet_model;library=c.parakeet_library;}
    else if(c.backend=="nemotron"){model=c.nemotron_model;library=c.nemotron_library.empty()?runtime/"libsound-nemotron-runtime.so":fs::path(c.nemotron_library);}
#ifdef SOUND_WITH_ZIPFORMER
    else if(c.backend=="zipformer"){model=c.zipformer_model;library=runtime/"zipformer/libsound-zipformer-sherpa.so";directory=true;}
#endif
    else return "backend_unavailable";
    if(model.empty())return "model_unset";
    std::error_code ec;
    if(directory?!fs::is_directory(model,ec):!fs::is_regular_file(model,ec))return "model_missing";
    if(directory){
        for(auto file:{"encoder-epoch-99-avg-1.int8.onnx","decoder-epoch-99-avg-1.int8.onnx","joiner-epoch-99-avg-1.int8.onnx","tokens.txt"})
            if(!fs::is_regular_file(model/file,ec))return "model_missing";
    }
    // A bare library name can be resolved by dlopen's search path.
    if(library.empty())return "runtime_unset";
    if(library.has_parent_path()&&!fs::is_regular_file(library,ec))return "runtime_missing";
    return "model_error";
}
void run(State& s){
    const auto runtime=std::filesystem::path(obs_get_module_binary_path(obs_current_module())).parent_path()/"stt-runtime";
    stts::SttBackend engine;
    std::unique_ptr<audio_resampler_t,decltype(&audio_resampler_destroy)> resampler(nullptr,audio_resampler_destroy);
    Config c;
    uint64_t rev=0,hot_rev=0,stream_epoch=0,expected_ts=0;
    bool ready=false,enabled=false;
    bool written=false;
    stts::CaptionHistory history;
    std::vector<float> phrase;
    std::array<float,frame_size> frame{};
    size_t used=0;
    stts::SttPreroll<hz/5> preroll;
    int speech_frames=0,quiet_frames=0;
    auto last_packet=std::chrono::steady_clock::now();
#ifdef SOUND_WITH_TRANSLATION
    struct Pending {sound_translation::Ticket ticket;uint64_t epoch,rev,seq;};
    std::deque<Pending> pending;
    uint64_t tr_rev=0;
    bool translated_written=false;
    auto cancel_translation=[&]{
        for(auto& job:pending)job.ticket.cancel();
        pending.clear();translated_written=false;clear_translation(s,"off");
    };
    auto queue_translation=[&](const std::string& text,uint64_t e,uint64_t seq){
        const auto& tr=c.translation;
        if(!tr.enabled||s.epoch!=e||s.translation_revision!=tr_rev)return;
        if(!tr.caption_target.empty()&&tr.caption_target==c.target){
            clear_translation(s,"target_conflict");return;
        }
        if(tr.model.empty()){
            clear_translation(s,"model_error");return;
        }
        // Do not delay recognition waiting for the translation model.
        auto ticket=pending.size()<4?submit_translation({tr.model,tr.device,tr.source,tr.target,text,tr.backend}):std::nullopt;
        if(ticket){
            pending.push_back({std::move(*ticket),e,tr_rev,seq});
            std::lock_guard lock(s.translated_result);
            if(s.translated_status!="ready")s.translated_status="pending";
        }
        else{
            std::lock_guard lock(s.translated_result);
            ++s.translation_dropped;
            if(s.translated_status!="ready")s.translated_status="queue_full";
        }
    };
    auto poll_translation=[&]{
        while(!pending.empty()&&pending.front().ticket.result.wait_for(0ms)==std::future_status::ready){
            auto job=std::move(pending.front());pending.pop_front();
            auto result=job.ticket.result.get();
            if(s.epoch!=job.epoch||s.translation_revision!=job.rev||s.stopping||!s.enabled||!s.attached)continue;
            {
                std::lock_guard lock(s.translated_result);
                if(s.epoch!=job.epoch||s.translation_revision!=job.rev)continue;
                s.translated_status=result.status;s.translated_text=result.text;s.translated_error=result.error;
                s.translated_epoch=job.epoch;s.translated_rev=job.rev;s.translated_sequence=job.seq;
                s.translated_at=std::chrono::steady_clock::now();
            }
            caption_to(s,s.translated_captions,c.translation.caption_target,result.text,job.epoch,false,job.rev);
            translated_written=!result.text.empty();
        }
        if(translated_written){
            bool expired;{std::lock_guard lock(s.translated_result);expired=std::chrono::steady_clock::now()-s.translated_at>std::chrono::milliseconds(c.hold);}
            if(expired){translated_written=false;clear_translation(s,"idle");}
        }
    };
#endif

    auto clear_caption=[&]{
        if(written)caption(s,"","");
        written=false;history.clear();
    };
    auto reset_stream=[&]{
        engine.reset();
        std::lock_guard lock(s.result);s.partial_text.clear();s.partial_epoch=0;
    };
    auto reset=[&]{
        reset_stream();
        phrase.clear();preroll.clear();used=0;speech_frames=quiet_frames=0;expected_ts=0;
        const resample_info input={s.rate,AUDIO_FORMAT_FLOAT_PLANAR,SPEAKERS_MONO},
            output={hz,AUDIO_FORMAT_FLOAT_PLANAR,SPEAKERS_MONO};
        resampler.reset(audio_resampler_create(&output,&input));
    };
    auto publish_partial=[&](uint64_t e){
        if(!engine.partial_ready(phrase.size())||speech_frames<10)return;
        const auto begin=std::chrono::steady_clock::now();
        std::string t;
        Abort a{&s,e};
        if(!engine.advance(phrase,false,aborted,&a,t)){
            if(s.epoch==e&&!s.stopping){clear_caption();reset_stream();set_status(s,"inference_error");ready=false;s.accept=false;}
            return;
        }
        if(t.empty()||s.epoch!=e||s.stopping)return;
        bool changed=false;
        {
            std::lock_guard lock(s.result);
            if(s.epoch!=e)return;
            changed=s.partial_epoch!=e||s.partial_text!=t;
            if(changed){
                s.partial_text=t;s.partial_epoch=e;++s.result_revision;
            }
            s.partial_observed=std::chrono::steady_clock::now();
            s.partial_ms=std::chrono::duration_cast<std::chrono::milliseconds>(s.partial_observed-begin).count();
        }
        if(changed&&!c.target.empty()){caption(s,c.target,history.partial(t,c.caption_lines),e);written=true;}
    };
    auto publish=[&](uint64_t e){
        if(speech_frames<10||phrase.empty()||s.epoch!=e){phrase.clear();speech_frames=quiet_frames=0;reset_stream();return;}
        Abort a{&s,e};
        const auto begin=std::chrono::steady_clock::now();
        std::string t;
        const bool ok=engine.finalize(phrase,c,aborted,&a,t);
        phrase.clear();speech_frames=quiet_frames=0;
        bool had_partial=false;
        {std::lock_guard lock(s.result);had_partial=!s.partial_text.empty();}
        engine.reset();
        if(aborted(&a))return;
        if(!ok){clear_caption();set_status(s,"inference_error");return;}
        if(t.empty()){if(had_partial)clear_caption();reset_stream();return;}
        if(!c.target.empty()){caption(s,c.target,history.final(t,c.caption_lines),e);written=true;}
        uint64_t sequence;
        {
            std::lock_guard lock(s.result);
            if(s.epoch!=e)return;
            s.partial_text.clear();s.partial_epoch=0;
            s.status="ready";s.text=t;sequence=++s.sequence;++s.result_revision;
            s.publication_epoch=e;s.observed=std::chrono::steady_clock::now();
            s.inference_ms=std::chrono::duration_cast<std::chrono::milliseconds>(s.observed-begin).count();
        }
#ifdef SOUND_WITH_TRANSLATION
        queue_translation(t,e,sequence);
#else
        (void)sequence;
#endif
    };
    stts::SttBlock b;
    while(!s.stopping){
        // Snapshot before checking state/queue, so a producer notification
        // between either check and parking cannot be missed.
        const auto wake_token=s.wake.sequence();
        bool on=s.enabled.load()&&s.attached.load();
        auto requested=s.revision.load();
        if(requested!=rev||on!=enabled){
            s.accept=false;clear_caption();engine.close();ready=false;reset();
#ifdef SOUND_WITH_TRANSLATION
            cancel_translation();
#endif
            {
                std::lock_guard lock(s.control);
                c=s.cfg;rev=s.revision.load();hot_rev=s.hot_revision.load();
#ifdef SOUND_WITH_TRANSLATION
                tr_rev=s.translation_revision.load();
#endif
            }
            enabled=on;++s.epoch;stream_epoch=s.epoch.load();
            set_status(s,on?"loading":"off");
            if(on){
                const auto load_start=std::chrono::steady_clock::now();
                Abort loading{&s,stream_epoch};
                ready=resampler&&engine.open(c,runtime,aborted,&loading);
                // A coalesced disable/enable can cancel a cold child load.
                // Re-enter the normal configuration path for the new epoch.
                if((c.backend=="moshi_native"||c.backend=="vibeasr")&&aborted(&loading)&&!s.stopping&&s.enabled&&s.attached&&s.revision==rev){
                    enabled=false;continue;
                }
                const auto load_ms=std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now()-load_start).count();
                blog(LOG_INFO,"[Sound/STT] SOUND_STT_MODEL_LOAD backend=%s elapsed_ms=%lld ready=%d",
                    c.backend.c_str(),static_cast<long long>(load_ms),ready);
                const auto reason=ready?"ready":!resampler?"resampler_error":load_failure(c,runtime);
                {
                    std::lock_guard lock(s.result);
                    s.load_revision=rev;s.load_reason=reason;s.load_device=ready?engine.device():"";
                    s.status=ready?"ready":"model_error";s.text.clear();s.publication_epoch=0;
                    s.partial_text.clear();s.partial_epoch=0;
                }
                if(ready)blog(LOG_INFO,"[Sound/STT] SOUND_STT_NATIVE_20261118_S813 %s model ready at %u Hz (device=%s)",c.backend.c_str(),s.rate,engine.device().c_str());
                else blog(LOG_WARNING,"[Sound/STT] Could not load local model/runtime or language unsupported");
            }
            s.accept=ready&&!s.stopping&&s.revision==rev&&s.enabled&&s.attached;
        }
        // Apply capture/caption/utterance tuning without closing the model,
        // resetting the resampler, or invalidating in-flight audio blocks.
        if(s.hot_revision.load()!=hot_rev&&s.revision.load()==rev){
            bool target_changed=false;
#ifdef SOUND_WITH_TRANSLATION
            bool tr_changed=false;
#endif
            {
                std::lock_guard lock(s.control);
                if(s.revision.load()==rev){
                    target_changed=c.target!=s.cfg.target;
#ifdef SOUND_WITH_TRANSLATION
                    tr_changed=tr_rev!=s.translation_revision.load();tr_rev=s.translation_revision.load();
#endif
                    c=s.cfg;
                    hot_rev=s.hot_revision.load();
                }
            }
            if(target_changed)clear_caption();
#ifdef SOUND_WITH_TRANSLATION
            if(tr_changed)cancel_translation();
#endif
        }
        auto e=s.epoch.load();
        if(stream_epoch!=e){
            stream_epoch=e;clear_caption();reset();set_status(s,ready?"ready":enabled?"model_error":"off");
            // A disable/enable or detach/attach pair can coalesce before
            // the worker sees the intermediate off state. Its epoch still
            // changes and closes admission; reopen only for the current
            // ready model after the existing discontinuity reset.
            if(ready&&resampler&&!s.stopping&&s.revision==rev&&s.epoch==e&&s.enabled&&s.attached)
                s.accept=true;
#ifdef SOUND_WITH_TRANSLATION
            cancel_translation();
#endif
        }
#ifdef SOUND_WITH_TRANSLATION
        poll_translation();
#endif
        if(written){
            bool expired;
            {std::lock_guard lock(s.result);expired=std::chrono::steady_clock::now()-(s.partial_text.empty()?s.observed:s.partial_observed)>std::chrono::milliseconds(c.hold);}
            if(expired)clear_caption();
        }
        if(!s.capture.pop(b)){
            // The producer and control handlers wake this worker on change.
            // Timed waits are only needed to flush a stopped source or
            // expire a caption; no periodic polling while completely idle.
            int timeout_ms=-1;
            auto schedule=[&](std::chrono::steady_clock::time_point deadline){
                const auto remaining=deadline-std::chrono::steady_clock::now();
                const int delay=remaining<=std::chrono::steady_clock::duration::zero()?0:
                    int(std::chrono::ceil<std::chrono::milliseconds>(remaining).count());
                if(timeout_ms<0||delay<timeout_ms)timeout_ms=delay;
            };
            if(ready&&!phrase.empty()){
                const auto end=last_packet+std::chrono::milliseconds(c.silence);
                if(std::chrono::steady_clock::now()>=end){
                    publish(stream_epoch);
                    continue;
                }
                schedule(end);
            }
            if(written){
                std::chrono::steady_clock::time_point seen;
                {std::lock_guard lock(s.result);
                    seen=s.partial_text.empty()?s.observed:s.partial_observed;}
                schedule(seen+std::chrono::milliseconds(c.hold));
            }
#ifdef SOUND_WITH_TRANSLATION
            if(!pending.empty())timeout_ms=timeout_ms<0?20:std::min(timeout_ms,20);
            if(translated_written){
                std::lock_guard lock(s.translated_result);
                schedule(s.translated_at+std::chrono::milliseconds(c.hold));
            }
#endif
            s.wake.wait(wake_token,timeout_ms);
            continue;
        }
        if(!ready||b.epoch!=stream_epoch||s.epoch!=stream_epoch||s.revision!=rev)continue;
        if(expected_ts&&(b.timestamp>expected_ts+100000000ULL||b.timestamp+100000000ULL<expected_ts)){
            clear_caption();reset();set_status(s,"ready");
#ifdef SOUND_WITH_TRANSLATION
            cancel_translation();
#endif
        }
        expected_ts=b.timestamp+uint64_t(b.count)*1000000000ULL/s.rate;
        last_packet=std::chrono::steady_clock::now();
        if(!resampler){s.accept=false;ready=false;set_status(s,"resampler_error");continue;}
        const uint8_t* input[MAX_AUDIO_CHANNELS]{};uint8_t* output[MAX_AUDIO_CHANNELS]{};
        input[0]=reinterpret_cast<const uint8_t*>(b.samples.data());
        uint32_t count=0;uint64_t offset=0;
        if(!audio_resampler_resample(resampler.get(),output,&count,&offset,input,b.count)||(!output[0]&&count)){
            s.accept=false;ready=false;set_status(s,"resampler_error");continue;
        }
        const auto* pcm=reinterpret_cast<const float*>(output[0]);
        const float limit=std::pow(10.f,c.threshold/20.f);
        for(uint32_t i=0;i<count&&ready&&s.epoch==stream_epoch&&!s.stopping;++i){
            frame[used++]=pcm[i];if(used!=frame.size())continue;used=0;
            double power=0;for(auto sample:frame)power+=sample*sample;
            const bool voice=power/frame.size()>=limit*limit;
            if(phrase.empty()&&!voice){
                preroll.push(frame.data(),frame.size());
                continue;
            }
            if(phrase.empty()){
                preroll.copy_to(phrase);preroll.clear();
            }
            phrase.insert(phrase.end(),frame.begin(),frame.end());
            if(voice){++speech_frames;quiet_frames=0;}else ++quiet_frames;
            if(quiet_frames*20>=c.silence||phrase.size()>=size_t(c.max_phrase)*hz/1000)
                publish(stream_epoch);
            else if(engine.streaming())publish_partial(stream_epoch);
        }
    }
#ifdef SOUND_WITH_TRANSLATION
    for(auto& job:pending)job.ticket.cancel();
    clear_translation(s,"off",true);
#endif
    s.accept=false;caption(s,"","",0,true);
}
void entry(State* s){try{run(*s);}catch(...){s->accept=false;set_status(*s,"worker_error");caption(*s,"","",0,true);
#ifdef SOUND_WITH_TRANSLATION
clear_translation(*s,"worker_error",true);
#endif
}}
struct RuntimeStatus {std::string reason,message,device;};
RuntimeStatus runtime_status(State& s){
    std::lock_guard lock(s.result);
    RuntimeStatus r;
    if(!s.attached)r.reason="detached";
    else if(!s.enabled)r.reason="disabled";
    else if(s.status=="worker_error")r.reason="worker_error";
    else if(s.load_revision!=s.revision||s.status=="loading"||s.status=="off")r.reason="loading";
    else if(s.status=="model_error")r.reason=s.load_reason.empty()||s.load_reason=="ready"?"model_error":s.load_reason;
    else if(s.status=="resampler_error"||s.status=="inference_error")r.reason=s.status;
    else if(!s.accept)r.reason="loading";
    else{r.reason=s.gap?"muted":"ready";r.device=s.load_device;}
    if(r.reason=="detached")r.message="Attach this filter to an audio source.";
    else if(r.reason=="disabled")r.message="Disabled — recognition is off.";
    else if(r.reason=="loading")r.message="Loading or reconfiguring local recognition.";
    else if(r.reason=="model_unset")r.message="Choose a local model for the selected speech recognition engine.";
    else if(r.reason=="model_missing")r.message="Selected model or required model files are not available. Check the local model path.";
    else if(r.reason=="runtime_unset")r.message="Choose the local runtime library for the selected engine.";
    else if(r.reason=="runtime_missing")r.message="Required local runtime library is not available. Check the runtime installation or path.";
    else if(r.reason=="backend_unavailable")r.message="Selected recognition backend is not available in this build.";
    else if(r.reason=="resampler_error")r.message="Audio resampler failed. Check OBS audio format and reopen the filter.";
    else if(r.reason=="inference_error")r.message="Recognition failed on an audio phrase. Check the OBS log.";
    else if(r.reason=="worker_error")r.message="Recognition worker stopped after an error. Check the OBS log and recreate the filter.";
    else if(r.reason=="model_error")r.message="Local recognizer failed to load. Check model compatibility, runtime dependencies, language and compute device.";
    else if(r.reason=="muted")r.message="Ready, but muted input is excluded from recognition.";
    else r.message="Ready to recognize input — "+r.device+". This does not confirm speech or a fresh transcript.";
    r.message+=" Audio passes through unchanged. Snapshot on open or refresh.";
    return r;
}
void runtime_snapshot(void* ptr,calldata_t* d){
    auto r=runtime_status(*static_cast<State*>(ptr));
    calldata_set_string(d,"reason",r.reason.c_str());calldata_set_string(d,"status",r.message.c_str());calldata_set_string(d,"device",r.device.c_str());
}
bool refresh_runtime_status(obs_properties_t* p,obs_property_t*,void* ptr){
    auto* label=obs_properties_get(p,"runtime_status");
    if(!label||!ptr)return false;
    obs_property_set_description(label,runtime_status(*static_cast<State*>(ptr)).message.c_str());return true;
}
void snapshot(void* ptr,calldata_t* d){
    auto* s=static_cast<State*>(ptr);std::lock_guard lock(s->result);
    int hold;
    {std::lock_guard cfg_lock(s->control);hold=s->cfg.hold;}
    const bool fresh=s->publication_epoch==s->epoch&&s->sequence&&s->status=="ready"&&s->enabled&&s->attached&&
         std::chrono::steady_clock::now()-s->observed<=std::chrono::milliseconds(hold);
    calldata_set_string(d,"status",s->status.c_str());calldata_set_string(d,"text",fresh?s->text.c_str():"");
    calldata_set_bool(d,"available",fresh&&!s->text.empty());
    calldata_set_int(d,"sequence",s->sequence);calldata_set_int(d,"inference_ms",s->inference_ms);
    calldata_set_int(d,"dropped_samples",s->dropped.load());
}
void snapshot_v2(void* ptr,calldata_t* d){
    auto* s=static_cast<State*>(ptr);std::lock_guard lock(s->result);
    int hold;
    {std::lock_guard cfg_lock(s->control);hold=s->cfg.hold;}
    const bool current=s->status=="ready"&&s->enabled&&s->attached;
    const auto now=std::chrono::steady_clock::now();
    const bool partial=current&&s->partial_epoch==s->epoch&&!s->partial_text.empty()&&
        now-s->partial_observed<=std::chrono::milliseconds(hold);
    const bool final=current&&s->publication_epoch==s->epoch&&s->sequence&&!s->text.empty()&&
        now-s->observed<=std::chrono::milliseconds(hold);
    calldata_set_string(d,"status",s->status.c_str());
    calldata_set_string(d,"text",partial?s->partial_text.c_str():final?s->text.c_str():"");
    calldata_set_bool(d,"available",partial||final);calldata_set_bool(d,"final",!partial&&final);
    calldata_set_int(d,"sequence",s->sequence);calldata_set_int(d,"revision",s->result_revision);
    calldata_set_int(d,"inference_ms",partial?s->partial_ms:s->inference_ms);
    calldata_set_int(d,"dropped_samples",s->dropped.load());
}
obs_audio_data* audio(void* ptr,obs_audio_data* packet){
    auto* s=static_cast<State*>(ptr);
    if(!packet||!packet->frames||!s->accept)return packet;
    auto* parent=obs_filter_get_parent(s->context);
    if(!s->while_muted&&parent&&obs_source_muted(parent)){
        if(!s->gap.exchange(true)){++s->epoch;s->wake.notify();}
        return packet;
    }
    s->gap=false;
    auto e=s->epoch.load();
    std::array<const float*,MAX_AUDIO_CHANNELS> planes{};
    for(size_t ch=0;ch<s->channels;++ch){
        if(!packet->data[ch]){++s->epoch;s->wake.notify();return packet;}
        planes[ch]=reinterpret_cast<float*>(packet->data[ch]);
    }
    bool notify=false;
    for(uint32_t offset=0;offset<packet->frames;){
        if(!s->accept||s->epoch!=e)break;
        const uint32_t count=std::min<uint32_t>(stts::SttBlock::capacity,packet->frames-offset);
        const auto timestamp=packet->timestamp+uint64_t(offset)*1000000000ULL/s->rate;
        if(!s->capture.emplace(e,timestamp,count,[&](float* dst){
            for(uint32_t i=0;i<count;++i){
                float sum=0;for(size_t ch=0;ch<s->channels;++ch)sum+=planes[ch][offset+i];
                dst[i]=std::isfinite(sum)?std::clamp(sum/float(s->channels),-1.f,1.f):0.f;
            }
        })){
            s->dropped+=packet->frames-offset;++s->epoch;notify=true;break;
        }
        notify=true;
        offset+=count;
    }
    // One notification for the entire OBS packet, including discontinuities.
    // The worker's sequence check still closes the check/park race.
    if(notify)s->wake.notify();
    return packet;
}
void defaults(obs_data_t* d){
    obs_data_set_default_string(d,"backend","whisper");
#ifdef SOUND_WITH_TRANSLATION
    obs_data_set_default_bool(d,"translation_enabled",false);
    obs_data_set_default_string(d,"translation_backend","m2m100");
    obs_data_set_default_string(d,"translation_model","");
    obs_data_set_default_string(d,"translation_hymt_model","");
    obs_data_set_default_string(d,"translation_device","cuda");
    obs_data_set_default_string(d,"translation_source_lang","en");
    obs_data_set_default_string(d,"translation_target_lang","es");
    obs_data_set_default_string(d,"translated_caption_target","");
#endif
    obs_data_set_default_bool(d,"whisper_beam",false);obs_data_set_default_int(d,"whisper_best_of",5);obs_data_set_default_int(d,"whisper_beam_size",5);
    obs_data_set_default_double(d,"whisper_temperature",0);obs_data_set_default_double(d,"whisper_temperature_inc",.2);
    obs_data_set_default_double(d,"whisper_entropy",2.4);obs_data_set_default_double(d,"whisper_logprob",-1);obs_data_set_default_double(d,"whisper_no_speech",.6);
    obs_data_set_default_bool(d,"whisper_suppress_blank",true);obs_data_set_default_bool(d,"whisper_suppress_nst",false);
    obs_data_set_default_bool(d,"zipformer_beam",false);obs_data_set_default_int(d,"zipformer_paths",4);obs_data_set_default_double(d,"zipformer_blank_penalty",0);
    obs_data_set_default_string(d,"parakeet_model_path","");
    obs_data_set_default_int(d,"vibeasr_threads",3);
    obs_data_set_default_string(d,"vibeasr_device","cpu");
    obs_data_set_default_string(d,"vibeasr_model_root","");
    obs_data_set_default_string(d,"vibeasr_worker","");
    obs_data_set_default_string(d,"zipformer_model_dir","");
    obs_data_set_default_int(d,"zipformer_threads",2);
    obs_data_set_default_string(d,"zipformer_device","cpu");
    obs_data_set_default_string(d,"parakeet_device","auto");
    obs_data_set_default_string(d,"nemotron_model_path","");
    obs_data_set_default_string(d,"nemotron_library","");
    obs_data_set_default_string(d,"nemotron_language","en-US");
    obs_data_set_default_string(d,"nemotron_device","auto");
    obs_data_set_default_int(d,"nemotron_threads",4);
    obs_data_set_default_int(d,"nemotron_right_context",3);
    obs_data_set_default_string(d,"parakeet_library",sound_preferences::native_mediapipe().c_str());

    obs_data_set_default_string(d,"model_path","");
#ifdef SOUND_WITH_MANAGED_READER
    obs_data_set_default_string(d,"whisper_device","cpu");
#else
    obs_data_set_default_string(d,"whisper_device","auto");
#endif
    obs_data_set_default_string(d,"caption_target","");
    obs_data_set_default_string(d,"language","en");
    obs_data_set_default_string(d,"initial_prompt","");
    obs_data_set_default_int(d,"threads",4);
    obs_data_set_default_int(d,"voice_threshold_db",-45);
    obs_data_set_default_int(d,"silence_ms",600);
    obs_data_set_default_int(d,"max_phrase_ms",8000);
    obs_data_set_default_int(d,"caption_hold_ms",5000);
    obs_data_set_default_int(d,"caption_lines",1);
    obs_data_set_default_bool(d,"translate",false);obs_data_set_default_bool(d,"process_muted",false);
}
bool add_target(void* p,obs_source_t* source){
    if(is_text(source))obs_property_list_add_string(static_cast<obs_property_t*>(p),obs_source_get_name(source),obs_source_get_uuid(source));
    return true;
}
void backend_visibility(obs_properties_t* p,const std::string& backend){
    for(auto key:{"vibeasr_model_root","vibeasr_device","vibeasr_worker","vibeasr_threads","vibeasr_note"})
        obs_property_set_visible(obs_properties_get(p,key),backend=="vibeasr");
    for(auto key:{"moshi_model_root","moshi_worker","moshi_runtime","moshi_q4_model","moshi_note"})
        obs_property_set_visible(obs_properties_get(p,key),backend=="moshi_native");
#ifdef SOUND_WITH_ZIPFORMER
    for(auto key:{"zipformer_model_dir","zipformer_device","zipformer_threads","zipformer_note","zipformer_decode",
                  "zipformer_model_install_status","zipformer_install_model","zipformer_cancel_model_install",
                  "zipformer_use_installed_model","zipformer_refresh_model_install"})
        obs_property_set_visible(obs_properties_get(p,key),backend=="zipformer");
#endif
    for(auto key:{"nemotron_model_path","nemotron_library","nemotron_language","nemotron_device","nemotron_threads","nemotron_right_context","nemotron_note"})
        obs_property_set_visible(obs_properties_get(p,key),backend=="nemotron");
    for(auto key:{"model_path","whisper_device","language","translate","threads","initial_prompt","whisper_decode"})
        obs_property_set_visible(obs_properties_get(p,key),backend=="whisper");
    for(auto key:{"parakeet_model_path","parakeet_library","parakeet_device","parakeet_note"})
        obs_property_set_visible(obs_properties_get(p,key),backend=="parakeet");
    const auto runtime=sound_preferences::RuntimeOverrides::read();
    runtime.hide(p,"vibeasr_worker","vibeasr_worker");
    runtime.hide(p,"moshi_worker","moshi_worker");runtime.hide(p,"moshi_runtime","moshi_runtime");
    runtime.hide(p,"nemotron_library","nemotron_library");runtime.hide(p,"mediapipe","parakeet_library");
}
bool backend_changed(obs_properties_t* p,obs_property_t*,obs_data_t* d){
    backend_visibility(p,obs_data_get_string(d,"backend"));return true;
}
#ifdef SOUND_WITH_HYMT
bool translation_backend_changed(obs_properties_t* p,obs_property_t*,obs_data_t* d){
    // libobs passes the containing group or root, depending on caller.
    auto* group=obs_properties_get(p,"translation_enabled");
    if(group)p=obs_property_group_content(group);
    auto* file=obs_properties_get(p,"translation_hymt_model");
    auto* dir=obs_properties_get(p,"translation_model");
    const bool hymt=std::string(obs_data_get_string(d,"translation_backend"))=="hymt";
    if(file)obs_property_set_visible(file,hymt);
    if(dir)obs_property_set_visible(dir,!hymt);
    return true;
}
#endif
obs_properties_t* properties(void* ptr){
    auto* p=obs_properties_create();
    auto* backend=obs_properties_add_list(p,"backend","Speech recognition engine",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(backend,"Whisper (GPU / CPU)","whisper");
    obs_property_list_add_string(backend,"Parakeet TDT (MediaPipe GPU / CPU)","parakeet");
    obs_property_list_add_string(backend,"Moshi / Kyutai (native CUDA, experimental)","moshi_native");
    obs_property_list_add_string(backend,"Nemotron 3.5 ASR (streaming GPU / CPU)","nemotron");
    obs_property_list_add_string(backend,"VibeASR / BitNet (CPU)","vibeasr");
    obs_properties_add_path(p,"vibeasr_model_root","Model",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("vibeasr","STT/VibeASR").c_str());
    auto* vibe_device=obs_properties_add_list(p,"vibeasr_device","Compute device",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(vibe_device,"CPU only","cpu");
#ifdef SOUND_WITH_ZIPFORMER
    obs_property_list_add_string(backend,"Zipformer (lightweight streaming CPU)","zipformer");
    obs_properties_add_path(p,"zipformer_model_dir","Model",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("zipformer","STT/Zipformer").c_str());
    auto* zip_device=obs_properties_add_list(p,"zipformer_device","Compute device",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(zip_device,"CPU only","cpu");
#endif
    obs_property_set_modified_callback(backend,backend_changed);
    obs_properties_add_path(p,"moshi_model_root","Moshi model root",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("moshi","STT/Moshi").c_str());
    obs_properties_add_path(p,"moshi_worker","Native STT executable",OBS_PATH_FILE,nullptr,sound_preferences::directory(true).c_str());
    obs_properties_add_path(p,"moshi_runtime","Moshi release libraries",OBS_PATH_DIRECTORY,nullptr,sound_preferences::directory(true).c_str());
    obs_properties_add_path(p,"moshi_q4_model","Paired Q4 STT weights (optional, experimental)",OBS_PATH_FILE,"GGUF (*.gguf)",sound_preferences::model_directory("moshi","STT/Moshi").c_str());
    obs_properties_add_text(p,"moshi_note","Experimental local CUDA0 recognizer. Requires explicitly provisioned pinned STT 1B runtime and model tree. Partial captions; no CPU/cloud fallback. Optional exact qualified Q4 file enables paired admission with an explicitly paired managed TTS reader. Blank retains exclusive original model.",OBS_TEXT_INFO);
    obs_properties_add_path(p,"nemotron_model_path","Model",OBS_PATH_FILE,"GGUF models (*.gguf)",sound_preferences::model_directory("nemotron","STT/Nemotron").c_str());
    auto* device=obs_properties_add_list(p,"nemotron_device","Compute device",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(device,"Auto (GPU when available, CPU fallback)","auto");
    obs_property_list_add_string(device,"CUDA (require NVIDIA GPU)","cuda");
    obs_property_list_add_string(device,"CPU only","cpu");
    obs_properties_add_path(p,"parakeet_model_path","Model",OBS_PATH_FILE,"LiteRT-LM model (*.litertlm)",sound_preferences::model_directory("parakeet","STT/Parakeet").c_str());
    auto* para_device=obs_properties_add_list(p,"parakeet_device","Compute device",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(para_device,"Auto (GPU where supported, CPU fallback)","auto");
    obs_property_list_add_string(para_device,"GPU (require MediaPipe GPU delegate)","gpu");
    obs_property_list_add_string(para_device,"CPU only","cpu");
    obs_properties_add_path(p,"model_path","Model",OBS_PATH_FILE,"Whisper models (*.bin)",sound_preferences::model_directory("whisper","STT/Whisper").c_str());
    auto* whisper_device=obs_properties_add_list(p,"whisper_device","Compute device",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(whisper_device,"Auto (GPU when available, CPU fallback)","auto");
    obs_property_list_add_string(whisper_device,"CUDA (require NVIDIA GPU)","cuda");
    obs_property_list_add_string(whisper_device,"CPU only","cpu");
    auto* target=obs_properties_add_list(p,"caption_target","Caption text source",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(target,"None (read-only transcript signal)","");obs_enum_sources(add_target,target);
    std::string selected="whisper";
    if(ptr){
        auto* d=obs_source_get_settings(static_cast<State*>(ptr)->context);
        selected=obs_data_get_string(d,"backend");
        std::string saved=obs_data_get_string(d,"caption_target");obs_data_release(d);
        bool found=false;for(size_t i=0;i<obs_property_list_item_count(target);++i)found|=saved==obs_property_list_item_string(target,i);
        if(!saved.empty()&&!found){auto n=obs_property_list_add_string(target,"Saved target (unavailable)",saved.c_str());obs_property_list_item_disable(target,n,true);}
    }
#ifdef SOUND_WITH_ZIPFORMER
    sound_model_install::Controls::properties(p,ptr?&static_cast<State*>(ptr)->zipformer_install:nullptr,"zipformer_");
#endif
    if(ptr){
        auto* label=obs_properties_add_text(p,"runtime_status",runtime_status(*static_cast<State*>(ptr)).message.c_str(),OBS_TEXT_INFO);
        obs_property_text_set_info_word_wrap(label,true);
        obs_properties_add_button2(p,"refresh_runtime_status","Refresh recognition status",refresh_runtime_status,ptr);
    }
#ifdef SOUND_WITH_TRANSLATION
    auto* tr=obs_properties_create();
#ifdef SOUND_WITH_HYMT
    auto* tr_backend=obs_properties_add_list(tr,"translation_backend","Translation engine",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(tr_backend,"M2M-100 (fast, INT8)","m2m100");
    obs_property_list_add_string(tr_backend,"Hy-MT3 (GGUF)","hymt");
    obs_property_set_modified_callback(tr_backend,translation_backend_changed);
    obs_properties_add_path(tr,"translation_hymt_model","Local Hy-MT3 GGUF",OBS_PATH_FILE,"GGUF models (*.gguf)",sound_preferences::model_directory("translation","Translation").c_str());
#endif
    obs_properties_add_path(tr,"translation_model","Local M2M-100 model directory",OBS_PATH_DIRECTORY,nullptr,
        sound_preferences::model_directory("translation","Translation").c_str());
    auto* tr_device=obs_properties_add_list(tr,"translation_device","Compute device",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(tr_device,"CUDA (required GPU)","cuda");
    obs_property_list_add_string(tr_device,"CPU only","cpu");
    obs_properties_add_text(tr,"translation_source_lang","Source language code",OBS_TEXT_DEFAULT);
    obs_properties_add_text(tr,"translation_target_lang","Target language code",OBS_TEXT_DEFAULT);
    auto* tr_target=obs_properties_add_list(tr,"translated_caption_target","Translated caption destination",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(tr_target,"None (native translated signal only)","");obs_enum_sources(add_target,tr_target);
    if(ptr){
        auto* d=obs_source_get_settings(static_cast<State*>(ptr)->context);
        std::string saved=obs_data_get_string(d,"translated_caption_target");obs_data_release(d);
        bool found=false;for(size_t i=0;i<obs_property_list_item_count(tr_target);++i)found|=saved==obs_property_list_item_string(tr_target,i);
        if(!saved.empty()&&!found){auto n=obs_property_list_add_string(tr_target,"Saved target (unavailable)",saved.c_str());obs_property_list_item_disable(tr_target,n,true);}
    }
    obs_properties_add_text(tr,"translation_note","Translates completed phrases in one shared native local worker. Choose the language of the transcript, not necessarily the spoken language. Use a different text source for translated captions.",OBS_TEXT_INFO);
    obs_properties_add_group(p,"translation_enabled","Local translation",OBS_GROUP_CHECKABLE,tr);
#ifdef SOUND_WITH_HYMT
    auto* tr_settings=ptr?obs_source_get_settings(static_cast<State*>(ptr)->context):obs_data_create();
    translation_backend_changed(tr,nullptr,tr_settings);
    obs_data_release(tr_settings);
#endif
#endif
    obs_properties_add_int_slider(p,"voice_threshold_db","Energy gate (dBFS)",-65,-20,1);
    obs_properties_add_int(p,"silence_ms","End-of-phrase silence (ms)",200,2000,20);
    obs_properties_add_int(p,"max_phrase_ms","Maximum phrase (ms)",1500,15000,100);
    obs_properties_add_int(p,"caption_hold_ms","Caption hold (ms)",1000,30000,100);
    obs_properties_add_int(p,"caption_lines","Caption history (lines)",1,8,1);
    obs_properties_add_bool(p,"process_muted","Transcribe muted audio");
    obs_properties_add_path(p,"vibeasr_worker","VibeASR native worker (runtime override)",OBS_PATH_FILE,nullptr,sound_preferences::directory(true).c_str());
    obs_properties_add_int(p,"vibeasr_threads","VibeASR CPU threads",1,8,1);
    obs_properties_add_text(p,"vibeasr_note","Local BitNet recognition of completed phrases. Select the directory containing both VAE and LM GGUF weights; Sound starts and owns the worker. No native interim captions, diarization, or cloud fallback.",OBS_TEXT_INFO);
    obs_properties_add_path(p,"nemotron_library","Native Nemotron runtime (optional override)",OBS_PATH_FILE,"Shared libraries (*.so)",sound_preferences::directory(true).c_str());
    obs_properties_add_text(p,"nemotron_language","Language locale (en-US, es-ES, auto, ...)",OBS_TEXT_DEFAULT);
    obs_properties_add_int(p,"nemotron_threads","Nemotron CPU threads",1,std::max(1u,std::thread::hardware_concurrency()),1);
    auto* context=obs_properties_add_list(p,"nemotron_right_context","Encoder right context",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(context,"0 frames (lowest lookahead)",0);
    obs_property_list_add_int(context,"3 frames (240 ms)",3);
    obs_property_list_add_int(context,"6 frames (480 ms)",6);
    obs_property_list_add_int(context,"13 frames (1040 ms)",13);
    obs_properties_add_text(p,"nemotron_note","Native streaming with automatic GPU selection when compiled. The OBS log records the actual device; CPU fallback remains available. Finalize on silence or maximum phrase.",OBS_TEXT_INFO);
    obs_properties_add_path(p,"parakeet_library","MediaPipe runtime override (development)",OBS_PATH_FILE,"Shared library (*.so)",sound_preferences::directory(true).c_str());
    obs_properties_add_text(p,"parakeet_note","Automatic language detection. MediaPipe attempts GPU where available; CPU remains the fallback. Completed phrases only; no language override, translation or vocabulary prompt.",OBS_TEXT_INFO);
    obs_properties_add_text(p,"language","Language code (en, auto, es, ...)",OBS_TEXT_DEFAULT);
    obs_properties_add_bool(p,"translate","Translate to English (multilingual model)");
    obs_properties_add_int(p,"threads","CPU threads",1,16,1);
    obs_properties_add_text(p,"initial_prompt","Vocabulary prompt (optional)",OBS_TEXT_DEFAULT);
    auto* wd=obs_properties_create();
    obs_properties_add_bool(wd,"whisper_beam","Beam search (instead of greedy)");
    obs_properties_add_int(wd,"whisper_best_of","Greedy candidates (sampling)",1,8,1);
    obs_properties_add_int(wd,"whisper_beam_size","Beam size",1,8,1);
    obs_properties_add_float_slider(wd,"whisper_temperature","Initial temperature",0,1,.05);
    obs_properties_add_float_slider(wd,"whisper_temperature_inc","Temperature fallback increment (0 = disabled)",0,1,.05);
    obs_properties_add_float_slider(wd,"whisper_entropy","Entropy threshold",0,5,.1);
    obs_properties_add_float_slider(wd,"whisper_logprob","Log probability threshold",-5,0,.1);
    obs_properties_add_float_slider(wd,"whisper_no_speech","No-speech threshold",0,1,.05);
    obs_properties_add_bool(wd,"whisper_suppress_blank","Suppress blank tokens");
    obs_properties_add_bool(wd,"whisper_suppress_nst","Suppress non-speech tokens");
    obs_properties_add_group(p,"whisper_decode","Advanced Whisper decoding (next phrase)",OBS_GROUP_NORMAL,wd);
#ifdef SOUND_WITH_ZIPFORMER
    obs_properties_add_int(p,"zipformer_threads","Zipformer CPU threads",1,8,1);
    auto* zd=obs_properties_create();
    obs_properties_add_bool(zd,"zipformer_beam","Modified beam search");
    obs_properties_add_int(zd,"zipformer_paths","Active beam paths",1,8,1);
    obs_properties_add_float_slider(zd,"zipformer_blank_penalty","Blank penalty",0,3,.1);
    obs_properties_add_text(zd,"zipformer_decode_note","Beam paths apply only in beam mode. Changes reload the recognizer.",OBS_TEXT_INFO);
    obs_properties_add_group(p,"zipformer_decode","Advanced Zipformer decoding",OBS_GROUP_NORMAL,zd);
    obs_properties_add_text(p,"zipformer_note","Verified English 20M int8 model only. Native streaming CPU recognition; shared phrase segmentation.",OBS_TEXT_INFO);
#endif
    obs_properties_add_text(p,"note","Local inference. Auto selects GPU when the selected runtime supports it; explicit GPU never requests CPU fallback. Moshi, Nemotron and optional Zipformer support partial captions; Whisper and Parakeet publish completed phrases. Audio is unchanged. Choose a dedicated OBS text source (not file-backed). Gate, timing, prompt and caption target update live; model/runtime settings reload; disable filter to unload.",OBS_TEXT_INFO);
    backend_visibility(p,selected);
    return p;
}
const char* name(void*){return "lll.sound STT";}
void* create(obs_data_t* d,obs_source_t* source){
    auto* a=obs_get_audio();if(!a)return nullptr;
    auto rate=audio_output_get_sample_rate(a);auto channels=audio_output_get_channels(a);
    if((rate!=48000&&rate!=44100)||!channels||channels>MAX_AUDIO_CHANNELS)return nullptr;
    try{
        auto s=std::make_unique<State>(source,rate,channels);s->cfg=config(d);s->while_muted=s->cfg.while_muted;s->enabled=obs_source_enabled(source);
#ifdef SOUND_WITH_ZIPFORMER
        s->zipformer_install.source=source;
#endif
        signal_handler_connect(obs_source_get_signal_handler(source),"enable",enabled_changed,s.get());
        try{s->worker=std::thread(entry,s.get());}
        catch(...){signal_handler_disconnect(obs_source_get_signal_handler(source),"enable",enabled_changed,s.get());throw;}
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_stt_read_v1(out string text, out string status, out bool available, out int sequence, out int inference_ms, out int dropped_samples)",snapshot,s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_stt_read_v2(out string text, out string status, out bool available, out bool final, out int sequence, out int revision, out int inference_ms, out int dropped_samples)",snapshot_v2,s.get());
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_stt_runtime_v1(out string reason, out string status, out string device)",runtime_snapshot,s.get());
        sound_signals::register_broker(source);
#ifdef SOUND_WITH_TRANSLATION
        proc_handler_add(obs_source_get_proc_handler(source),"void sound_translation_read_v1(out string status, out string text, out string error, out bool available, out int sequence, out int dropped)",translation_snapshot,s.get());
#endif
        return s.release();
    }catch(...){return nullptr;}
}
void destroy(void* ptr){auto* s=static_cast<State*>(ptr);signal_handler_disconnect(obs_source_get_signal_handler(s->context),"enable",enabled_changed,s);s->stopping=true;s->accept=false;++s->epoch;s->wake.notify();if(s->worker.joinable())s->worker.join();delete s;}
}
#ifdef SOUND_WITH_TRANSLATION
void shutdown_sound_translation(){
    std::unique_ptr<TranslationWorker> worker;
    {std::lock_guard lock(translation_worker_mutex);worker=std::move(translation_worker);}
}
#endif
extern "C" {
struct obs_source_info sound_stt_filter={
    .id="lll.sound.stt_filter",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_AUDIO,
    .get_name=name,.create=create,.destroy=destroy,.get_defaults=defaults,.get_properties=properties,.update=update,.filter_audio=audio,.filter_remove=detached,.filter_add=attached,
};
}
