#include "framework/preferences.hpp"
#include <obs-module.h>
#include <util/platform.h>
#include <util/bmem.h>
#include <curl/curl.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <cmath>
#include <mutex>
#include <memory>
#include <map>
#include "framework/stem-managed-worker.hpp"
#include "framework/moshi-pair-session.hpp"
#include "framework/moshi-prebuffer.hpp"
#include "framework/tts-barge-in.hpp"
#include <string>
#include <thread>
#include <future>
#include <vector>
#include <deque>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "framework/tts_wav.hpp"
#include "framework/tiktok_native.hpp"
#include "framework/tts_voice_catalog.hpp"
#include "framework/tts_text.hpp"
#include "framework/creative-receipts.hpp"
#include "interop/sound_signal_client.hpp"

namespace {
using namespace std::chrono_literals;
enum class Engine { Kokoro, KokoroNative, MoshiNative, SanoTTS, Kitten2, Moss, Piper, Chatterbox, ChatterboxNative, CodecCpp, Zonos3, Scylla, Spectral, SpectralVocal, TikTok, Edge, Bark, Invalid };
#ifdef SOUND_WITH_MANAGED_READER
constexpr bool has_packaged_reader=true;
#else
constexpr bool has_packaged_reader=false;
#endif
#ifdef SOUND_WITH_EXTRA_TTS
constexpr bool has_extra_tts=true;
#else
constexpr bool has_extra_tts=false;
#endif
bool extra_engine(Engine e){return e==Engine::Kitten2||e==Engine::Moss;}
bool packaged_required(Engine e){return e==Engine::SanoTTS||extra_engine(e);}
bool engine_unavailable(Engine e){return (e==Engine::SanoTTS&&!has_packaged_reader)||(extra_engine(e)&&!has_extra_tts);}
constexpr auto default_engine=has_packaged_reader?Engine::Piper:Engine::Kokoro;
constexpr Engine backends[]={Engine::Kokoro,Engine::KokoroNative,Engine::MoshiNative,Engine::SanoTTS,Engine::Kitten2,Engine::Moss,Engine::Piper,Engine::Chatterbox,Engine::ChatterboxNative,Engine::CodecCpp,Engine::Zonos3,Engine::Scylla,Engine::Spectral,Engine::Bark,Engine::TikTok,Engine::Edge};
const char* model(Engine e){
    switch(e){case Engine::Kokoro:return "kokoro";case Engine::KokoroNative:return "kokoro_native";case Engine::MoshiNative:return "moshi_native";case Engine::Kitten2:return "kitten2";case Engine::Moss:return "moss";case Engine::SanoTTS:return "sanotts";case Engine::Piper:return "piper";
        case Engine::Chatterbox:return "chatterbox";case Engine::ChatterboxNative:return "chatterbox_native";case Engine::CodecCpp:return "codec_cpp";case Engine::Zonos3:return "zonos3";case Engine::Bark:return "bark";case Engine::Scylla:return "scylla";case Engine::Spectral:return "spectral";case Engine::SpectralVocal:return "spectral_vocal";case Engine::TikTok:return "tiktok";case Engine::Edge:return "edge";default:return "invalid";}
}
const char* default_voice(Engine e){
    switch(e){case Engine::Kokoro:case Engine::KokoroNative:return "af_heart";case Engine::Kitten2:return "Luna";case Engine::Moss:return "Ava";case Engine::SanoTTS:return "en-hfc-26k";case Engine::Piper:return "en_US-amy-low";
        case Engine::MoshiNative:case Engine::Chatterbox:case Engine::ChatterboxNative:return "default";case Engine::Scylla:return "scylla";case Engine::Zonos3:return "Savannah_en-American_F_1";case Engine::Bark:case Engine::CodecCpp:case Engine::Spectral:case Engine::SpectralVocal:return "default";case Engine::TikTok:return "en_us_001";case Engine::Edge:return "en-US-AriaNeural";default:return "";}
}
Engine parse_engine(const char* id){
    for(auto e:backends)if(!strcmp(id,model(e)))return e;
    return Engine::Invalid;
}
const char* voice_key(Engine e){
    switch(e){case Engine::Kokoro:return "voice_kokoro";case Engine::KokoroNative:return "voice_kokoro_native";case Engine::MoshiNative:return "voice_moshi_native";case Engine::Kitten2:return "voice_kitten2";case Engine::Moss:return "voice_moss";case Engine::SanoTTS:return "voice_sanotts";case Engine::Piper:return "voice_piper";
        case Engine::Chatterbox:return "voice_chatterbox";case Engine::ChatterboxNative:return "voice_chatterbox_native";case Engine::CodecCpp:return "voice_codec_cpp";case Engine::Zonos3:return "voice_zonos3";case Engine::Bark:return "voice_bark";case Engine::Scylla:return "voice_scylla";case Engine::Spectral:return "voice_spectral";case Engine::TikTok:return "voice_tiktok";case Engine::Edge:return "voice_edge";default:return "voice_invalid";}
}
const char* engine_label(Engine e){
    switch(e){case Engine::Kokoro:return "Kokoro (local ONNX)";case Engine::KokoroNative:return "Kokoro (native GGUF CUDA)";case Engine::MoshiNative:return "Moshi / Kyutai (native CUDA, experimental)";case Engine::Kitten2:return "Kitten TTS 2 (local CPU, experimental)";case Engine::Moss:return "MOSS TTS Nano (local ONNX CPU, experimental)";case Engine::SanoTTS:return "sanoTTS (local CPU)";case Engine::Piper:return "Piper (local ONNX)";
        case Engine::Chatterbox:return "Chatterbox Nano (local CUDA)";case Engine::ChatterboxNative:return "Chatterbox Turbo (native GGUF CPU)";case Engine::CodecCpp:return "Soprano (native GGUF / codec.cpp)";case Engine::Zonos3:return "Zonos3 Mini (local GGUF / CUDA)";case Engine::Bark:return "Bark Small (local native)";case Engine::Scylla:return "Scylla’s Band (local LiteRT CPU)";case Engine::Spectral:return "Vintage spectral voice (local, experimental)";case Engine::TikTok:return "TikTok (cloud)";case Engine::Edge:return "Edge TTS (cloud)";default:return "Unavailable";}
}
bool local_model(Engine e){return e==Engine::Kokoro||e==Engine::KokoroNative||e==Engine::MoshiNative||e==Engine::SanoTTS||extra_engine(e)||e==Engine::Piper||e==Engine::Chatterbox||e==Engine::ChatterboxNative||e==Engine::CodecCpp||e==Engine::Zonos3||e==Engine::Scylla||e==Engine::Spectral||e==Engine::Bark;}
std::string local_socket(Engine e){
    if(packaged_required(e)||(has_packaged_reader&&local_model(e)))return {}; // Packaged local engines never use a user-started service.
    const auto* dir=std::getenv("XDG_RUNTIME_DIR");
    if(!dir||!*dir)return {};
    return std::string(dir)+(e==Engine::Chatterbox?"/lll-sound-chatterbox/speech.sock":
        e==Engine::Bark?"/lll-sound-bark/speech.sock":e==Engine::Scylla?"/lll-sound-scylla/speech.sock":(e==Engine::Spectral||e==Engine::SpectralVocal)?"/lll-sound-spectral/speech.sock":e==Engine::Edge?"/lll-sound-edge/speech.sock":"/lll-sound-tts/speech.sock");
}
bool spectral_engine(Engine e){return e==Engine::Spectral||e==Engine::SpectralVocal;}
bool managed_reader_engine(Engine e){return packaged_required(e)||e==Engine::Kokoro||e==Engine::Piper||e==Engine::CodecCpp||e==Engine::KokoroNative||e==Engine::MoshiNative||e==Engine::ChatterboxNative||e==Engine::Zonos3||e==Engine::Bark||e==Engine::Scylla||e==Engine::Chatterbox||spectral_engine(e);}
struct ReaderSession{
    std::shared_ptr<stts::MoshiPairSlot> pair;
    stts::StemManagedWorker child;
    // The pool, lease worker and synthesis workers may share a session.
    // Serialize waitpid and PID snapshots; the endpoint stays immutable
    // until the last shared reference is released.
    std::mutex child_mutex;
    bool alive(){std::lock_guard lock(child_mutex);return child.alive();}
    pid_t pid(){std::lock_guard lock(child_mutex);return child.pid();}
};
// Only synthesis and lease workers enter this pool; OBS callbacks never
// wait on startup or the process reaper. One child per canonical model root
// and service family (the shared reader or the dedicated Bark service).
std::mutex reader_pool_mutex;
std::map<std::string,std::weak_ptr<ReaderSession>> reader_pool;
std::shared_ptr<ReaderSession> acquire_reader(const std::string& assets,Engine engine,bool paired=false){
    namespace fs=std::filesystem;
    std::error_code ec;
    if(!fs::path(assets).is_absolute())return {};
    const auto canonical=fs::canonical(assets,ec);
    if(ec||!fs::is_directory(canonical,ec))return {};
    const bool bark=engine==Engine::Bark,spectral=spectral_engine(engine),nano=engine==Engine::Chatterbox;
    const auto key=(paired?std::string("moshi-pair:"):bark?std::string("bark:"):spectral?std::string("spectral:"):nano?std::string("nano:"):std::string("reader:"))+canonical.string();
    std::lock_guard lock(reader_pool_mutex);
    for(auto it=reader_pool.begin();it!=reader_pool.end();){
        if(it->second.expired())it=reader_pool.erase(it);else ++it;
    }
    if(auto it=reader_pool.find(key);it!=reader_pool.end())
        if(auto existing=it->second.lock();existing&&existing->alive())return existing;
    char* file=obs_module_file(bark?"reader-runtime/run-bark":spectral?"reader-runtime/run-spectral":nano?"nano-runtime/run-nano":"reader-runtime/run-reader");
    std::string helper=file?file:"";bfree(file);
    auto session=std::make_shared<ReaderSession>();
    if(paired){
        if(engine!=Engine::MoshiNative||!fs::is_regular_file(canonical/"moshi/tts-q4-transformer.gguf",ec))return {};
        session->pair=stts::acquire_moshi_pair(stts::MoshiPairRole::Speaker);
        if(!session->pair)return {};
    }
    if(!session->child.start_reader(helper,canonical.string(),session->pair?session->pair->fd():-1)||!session->child.wait_ready([]{return true;},5s)){
        blog(LOG_WARNING,"[Sound/TTS] Managed reader unavailable: %s",session->child.error().c_str());
        return {};
    }
    reader_pool[key]=session;
    blog(LOG_INFO,"[Sound/TTS] SOUND_MANAGED_READER_READY pid=%ld",(long)session->pid());
    return session;
}
struct ScyllaRoute {
    std::string assets,generation,designs,preview;
    bool operator==(const ScyllaRoute& o)const{
        return assets==o.assets&&generation==o.generation&&designs==o.designs&&preview==o.preview;
    }
    bool operator!=(const ScyllaRoute& o)const{return !(*this==o);}
};
std::shared_ptr<ReaderSession> acquire_scylla(const ScyllaRoute& route){
    namespace fs=std::filesystem;
    std::error_code ec;
    if(!fs::path(route.assets).is_absolute()||(route.generation!="v2"&&route.generation!="v4"))return {};
    const auto bundle=fs::canonical(fs::path(route.assets)/"scylla"/route.generation,ec);
    if(ec||!fs::is_regular_file(bundle/"manifest.json",ec))return {};
    fs::path designs=route.designs;
    if(designs.empty()){
        char* path=obs_module_config_path("scylla-designs");
        if(path){designs=path;bfree(path);}
        if(designs.empty())return {};
        fs::create_directories(designs,ec);
        if(ec)return {};
    }
    if(!designs.is_absolute())return {};
    designs=fs::canonical(designs,ec);
    if(ec||!fs::is_directory(designs,ec))return {};
    fs::path preview=route.preview;
    if(!preview.empty()){
        if(!preview.is_absolute())return {};
        preview=fs::canonical(preview,ec);
        if(ec||!fs::is_directory(preview,ec))return {};
    }
    // NUL separators avoid ambiguous keys for legitimate filesystem paths.
    const auto key=std::string("scylla:")+route.generation+'\0'+bundle.string()+'\0'+designs.string()+'\0'+preview.string();
    std::lock_guard lock(reader_pool_mutex);
    for(auto it=reader_pool.begin();it!=reader_pool.end();)
        if(it->second.expired())it=reader_pool.erase(it);else ++it;
    if(auto it=reader_pool.find(key);it!=reader_pool.end())
        if(auto existing=it->second.lock();existing&&existing->alive())return existing;
    char* file=obs_module_file("reader-runtime/run-scylla");
    std::string helper=file?file:"";bfree(file);
    auto session=std::make_shared<ReaderSession>();
    if(!session->child.start_scylla(helper,route.generation,bundle.string(),designs.string(),preview.string())||
       !session->child.wait_ready([]{return true;},5s)){
        blog(LOG_WARNING,"[Sound/Scylla] Managed worker unavailable: %s",session->child.error().c_str());
        return {};
    }
    reader_pool[key]=session;
    blog(LOG_INFO,"[Sound/TTS] SOUND_MANAGED_READER_READY pid=%ld",(long)session->pid());
    return session;
}
int retention_ttl(obs_data_t* settings){
    const auto mode=obs_data_get_int(settings,"retention_mode");
    return mode==2?-1:mode==1?int(std::clamp<int64_t>(obs_data_get_int(settings,"retention_ttl"),1,3600)):0;
}
enum class OptionKind { Float, Int, Bool, Language, ZonosLanguage, ZonosPhraseStyle, Reference, Note, ScyllaGeneration, ScyllaMode, ScyllaVoice, ScyllaLocale, ScyllaStyle, ScyllaDesign, JsonFile, Text, KittenPreset };
struct Option {
    Engine engine;
    const char* key;
    const char* param;
    const char* label;
    OptionKind kind;
    double initial=0,low=0,high=0,step=0;
    const char* detail=nullptr;
};
constexpr Option options[]={
    {Engine::Scylla,"scylla_generation","generation","Model generation",OptionKind::ScyllaGeneration},
    {Engine::Scylla,"scylla_mode","mode","Voice design",OptionKind::ScyllaMode},
    {Engine::Scylla,"scylla_parent_b","parent_b","Parent B",OptionKind::ScyllaVoice},
    {Engine::Scylla,"scylla_parent_c","parent_c","Parent C",OptionKind::ScyllaVoice},
    {Engine::Scylla,"scylla_parent_d","parent_d","Parent D",OptionKind::ScyllaVoice},
    {Engine::Scylla,"scylla_blend","blend","B share of A/B",OptionKind::Float,.5,0,1,.01},
    {Engine::Scylla,"scylla_blend_c","blend_c","Linked / C share",OptionKind::Float,.5,0,1,.01,"Share of this parent in the mix; earlier contributions shrink proportionally."},
    {Engine::Scylla,"scylla_blend_d","blend_d","Linked / D share",OptionKind::Float,.5,0,1,.01,"Share of this parent in the mix; earlier contributions shrink proportionally."},
    {Engine::Scylla,"scylla_independent","independent","Independent conditioning",OptionKind::Bool,0},
    {Engine::Scylla,"scylla_identity","identity","Identity / B",OptionKind::Float,.5,0,1,.01},
    {Engine::Scylla,"scylla_identity_c","identity_c","Identity / C share",OptionKind::Float,.5,0,1,.01,"Share of this parent in the mix; earlier contributions shrink proportionally."},
    {Engine::Scylla,"scylla_identity_d","identity_d","Identity / D share",OptionKind::Float,.5,0,1,.01,"Share of this parent in the mix; earlier contributions shrink proportionally."},
    {Engine::Scylla,"scylla_prosody","prosody","Prosody / B",OptionKind::Float,.5,0,1,.01},
    {Engine::Scylla,"scylla_prosody_c","prosody_c","Prosody / C share",OptionKind::Float,.5,0,1,.01,"Share of this parent in the mix; earlier contributions shrink proportionally."},
    {Engine::Scylla,"scylla_prosody_d","prosody_d","Prosody / D share",OptionKind::Float,.5,0,1,.01,"Share of this parent in the mix; earlier contributions shrink proportionally."},
    {Engine::Scylla,"scylla_vocoder","vocoder","Vocoder / B",OptionKind::Float,.5,0,1,.01},
    {Engine::Scylla,"scylla_vocoder_c","vocoder_c","Vocoder / C share",OptionKind::Float,.5,0,1,.01,"Share of this parent in the mix; earlier contributions shrink proportionally."},
    {Engine::Scylla,"scylla_vocoder_d","vocoder_d","Vocoder / D share",OptionKind::Float,.5,0,1,.01,"Share of this parent in the mix; earlier contributions shrink proportionally."},
    {Engine::Scylla,"scylla_recipe","recipe","Studio recipe file",OptionKind::JsonFile},
    {Engine::Scylla,"scylla_design","design","Design in recipe",OptionKind::ScyllaDesign,0,0,0,0,"Choose from the selected absolute JSON file, or type a design ID. The worker validates recipes at synthesis."},
    {Engine::Scylla,"scylla_language","language","Shared language",OptionKind::ScyllaLocale},
    {Engine::Scylla,"scylla_speed","speed","Speaking speed",OptionKind::Float,1,.5,2,.05},
    {Engine::Scylla,"scylla_seed","seed","Generation seed",OptionKind::Int,5,0,2147483647,1},
    {Engine::Scylla,"scylla_steps","steps","Heun steps",OptionKind::Int,4,1,16,1},
    {Engine::Scylla,"scylla_punctuation_pause_ms","punctuation_pause_ms","Minimum punctuation pause (ms)",OptionKind::Float,0,0,500,10,"0 preserves learned timing; longer model pauses are unchanged."},
    {Engine::Scylla,"scylla_style","style","Expression",OptionKind::ScyllaStyle},
    {Engine::Scylla,"scylla_style_file","style_file","Studio style file",OptionKind::JsonFile},
    {Engine::Scylla,"scylla_energy","energy","Energy (model)",OptionKind::Float,2,1.4,2.3,.01},
    {Engine::Scylla,"scylla_tension","tension","Tension (model)",OptionKind::Float,2,1,2.4,.01},
    {Engine::Scylla,"scylla_valence","valence","Valence (model)",OptionKind::Float,2,1.4,2.2,.01},
    {Engine::Scylla,"scylla_assertiveness","assertiveness","Assertiveness (model)",OptionKind::Float,2,1.8,2.4,.01},
    {Engine::Scylla,"scylla_pitch","pitch","Pitch shift (semitones)",OptionKind::Float,0,-4,4,.1},
    {Engine::Scylla,"scylla_auto_intensity","auto_intensity","Automatic intensity",OptionKind::Bool,1},
    {Engine::Scylla,"scylla_intensity","intensity","Intensity",OptionKind::Float,0,-2,2,.05},
    {Engine::Scylla,"scylla_auto_pace","auto_pace","Automatic pace",OptionKind::Bool,1},
    {Engine::Scylla,"scylla_pace","pace","Model pace",OptionKind::Float,0,-2,2,.05},
    {Engine::Scylla,"scylla_auto_pitch","auto_pitch","Automatic pitch",OptionKind::Bool,1},
    {Engine::Scylla,"scylla_model_pitch","model_pitch","Model pitch (semitones)",OptionKind::Float,0,-2,2,.05},
    {Engine::Scylla,"scylla_weight","weight","Weight EQ (dB)",OptionKind::Float,0,-6,6,.1},
    {Engine::Scylla,"scylla_resonance","resonance","Resonance EQ (dB)",OptionKind::Float,0,-6,6,.1},
    {Engine::Scylla,"scylla_air","air","Air EQ (dB)",OptionKind::Float,0,-6,6,.1},
    {Engine::Scylla,"scylla_note",nullptr,"Choose the matching local worker generation. V4 uses measured expression controls and a prepared blend; V2 uses dynamic conditioning. Use generation-compatible style files. No cloud fallback.",OptionKind::Note},

    {Engine::Spectral,"spectral_pitch_ratio","pitch_ratio","Pitch ratio",OptionKind::Float,1,.5,2,.05},
    {Engine::Spectral,"spectral_speed","speed","Speaking speed",OptionKind::Float,1,.5,2,.05},
    {Engine::Spectral,"spectral_approximate_schwa","approximate_schwa","Approximate missing schwa",OptionKind::Bool,0},
    {Engine::Spectral,"spectral_note",nullptr,"Requires a separately configured private local spectral worker and compatible voice bank. Experimental reconstruction; unknown pronunciations fail, no automatic backend fallback.",OptionKind::Note},

    {Engine::Zonos3,"zonos3_reference_path","reference_path","Reference voice (optional)",OptionKind::Reference,0,0,0,0,"Local PCM16 WAV, 1–60 seconds. Use recordings you have permission to use. Blank uses the selected voice."},
    {Engine::Zonos3,"zonos3_language","language","Language",OptionKind::ZonosLanguage},
    {Engine::Zonos3,"zonos3_speed","speed","Speaking speed",OptionKind::Float,1,.5,2,.05},
    {Engine::Zonos3,"zonos3_valence","valence","Mood (negative / positive)",OptionKind::Float,0,-4,4,.1,"Neural emotional valence. Zero is neutral."},
    {Engine::Zonos3,"zonos3_arousal","arousal","Energy (calm / energized)",OptionKind::Float,0,-4,4,.1},
    {Engine::Zonos3,"zonos3_phrase_style","phrase_style","Phrase delivery",OptionKind::ZonosPhraseStyle,0,0,0,0,"Apply an expression to a particular phrase rather than the entire message."},
    {Engine::Zonos3,"zonos3_phrase","phrase","Phrase to affect",OptionKind::Text,0,0,0,0,"Type the exact words as they appear in the speech text. Every exact, case-sensitive occurrence is affected; unmatched text is unchanged."},
    {Engine::Zonos3,"zonos3_projection","projection","Projection (whisper / loud)",OptionKind::Float,0,-1.5,2,.1},
    {Engine::Zonos3,"zonos3_liveliness","liveliness","Liveliness",OptionKind::Float,0,-4,4,.1},
    {Engine::Zonos3,"zonos3_pitch","pitch","Voice pitch (lower / higher)",OptionKind::Float,0,-2,2,.1},
    {Engine::Zonos3,"zonos3_intonation","intonation","Intonation (flat / varied)",OptionKind::Float,0,-2,2,.1},
    {Engine::Zonos3,"zonos3_softness","softness","Voice softness",OptionKind::Float,0,0,4,.1},
    {Engine::Zonos3,"zonos3_loudness","loudness","Target loudness (LUFS; 0 = default)",OptionKind::Float,0,-40,0,1},
    {Engine::Zonos3,"zonos3_temperature","temperature","Variation (temperature)",OptionKind::Float,.75,.1,1.5,.05},
    {Engine::Zonos3,"zonos3_seed","seed","Generation seed (-1 = random)",OptionKind::Int,42,-1,2147483647,1},
    {Engine::Zonos3,"zonos3_note",nullptr,"Pitch, intonation and softness use speaker embeddings and may change voice identity. Native neural steering; no cloud fallback.",OptionKind::Note},
    {Engine::Bark,"bark_seed","seed","Generation seed",OptionKind::Int,42,0,2147483647,1},
    {Engine::Bark,"bark_temperature","temperature","Expression variation",OptionKind::Float,.7,.1,1,.05},
    {Engine::Bark,"bark_fine_temperature","fine_temperature","Acoustic variation",OptionKind::Float,.5,.1,1,.05},
    {Engine::Bark,"bark_note",nullptr,"Experimental Bark Small Q4. English text and common smart punctuation; expressive cues e.g. [laughter]. Optional history presets require the configured local worker; whole utterance generation, no fallback.",OptionKind::Note},
    {Engine::CodecCpp,"codec_cpp_seed","seed","Generation seed",OptionKind::Int,42,0,2147483647,1},
    {Engine::CodecCpp,"codec_cpp_temperature","temperature","Temperature",OptionKind::Float,.8,.1,1.5,.05},
    {Engine::CodecCpp,"codec_cpp_top_p","top_p","Top-P",OptionKind::Float,.95,.05,1,.01},
    {Engine::CodecCpp,"codec_cpp_note",nullptr,"Local Soprano GGUF model pair; CPU or Vulkan selected by the reader configuration. Built-in voice; no cloud fallback.",OptionKind::Note},
    {Engine::ChatterboxNative,"chatterbox_native_temperature","temperature","Temperature",OptionKind::Float,.8,.1,1.5,.05},
    {Engine::ChatterboxNative,"chatterbox_native_top_k","top_k","Top-K (0 = disabled)",OptionKind::Int,1000,0,6563,1},
    {Engine::ChatterboxNative,"chatterbox_native_top_p","top_p","Top-P",OptionKind::Float,.95,.05,1,.01},
    {Engine::ChatterboxNative,"chatterbox_native_repetition_penalty","repetition_penalty","Repetition penalty",OptionKind::Float,1.2,.5,2,.05},
    {Engine::ChatterboxNative,"chatterbox_native_seed","seed","Generation seed",OptionKind::Int,0,0,2147483647,1},
    {Engine::ChatterboxNative,"chatterbox_native_max_tokens","max_tokens","Maximum speech tokens",OptionKind::Int,1000,1,1000,1},
    {Engine::ChatterboxNative,"chatterbox_native_chunk","text_chunk_size","Model text chunk (characters)",OptionKind::Int,128,16,128,1},
    {Engine::ChatterboxNative,"chatterbox_native_note",nullptr,"CPU-only native reader; slower than real time on the qualified machine. Built-in voice only. Use Nano for reference cloning. Supports [laugh] and [sigh].",OptionKind::Note},
    {Engine::MoshiNative,"moshi_paired",nullptr,"Paired Q4 CUDA recognition and speech (experimental)",OptionKind::Bool,0,0,0,0,"Requires managed reader assets with the qualified moshi/tts-q4-transformer.gguf file. One shared reader and one paired STT filter. Reserves GPU admission while active, even when the model is idle. No fallback."},
    {Engine::MoshiNative,"moshi_streaming",nullptr,"Stream speech as it generates (experimental)",OptionKind::Bool,0,0,0,0,"Starts after a bounded prebuffer. Slower inference may underrun; disable for whole-utterance playback."},
    {Engine::MoshiNative,"moshi_native_note",nullptr,"Experimental local Kyutai TTS. Requires explicitly provisioned native reader and model files. Fixed qualified voice and settings, printable ASCII; optional incremental playback. Four requests or 20 seconds idle per worker. No fallback.",OptionKind::Note},
    {Engine::KokoroNative,"kokoro_native_speed","speed","Speed",OptionKind::Float,1,.5,2,.05},
    {Engine::KokoroNative,"kokoro_native_seed","seed","Generation seed (-1 = random)",OptionKind::Int,-1,-1,2147483647,1},
    {Engine::KokoroNative,"kokoro_native_chunk","text_chunk_size","Model text chunk (characters)",OptionKind::Int,240,16,240,1},
    {Engine::KokoroNative,"kokoro_native_note",nullptr,"Requires the configured native reader helper. Voice-matched pronunciation; phoneme input, batch trim and pause controls require ONNX.",OptionKind::Note},
    {Engine::Kokoro,"kokoro_speed","speed","Speed",OptionKind::Float,1,.5,2,.05},
    {Engine::Kokoro,"kokoro_language","language","Pronunciation",OptionKind::Language},
    {Engine::Kokoro,"kokoro_is_phonemes","is_phonemes","Input is phonemes",OptionKind::Bool},
    {Engine::Kokoro,"kokoro_trim","trim","Trim batch silence",OptionKind::Bool,1,0,0,0,"Trim internal phoneme-batch silence."},
    {Engine::Kokoro,"kokoro_sentence_pause","sentence_pause","Sentence pause (s)",OptionKind::Float,.25,0,2,.05,"Applied at internal batch joins by the current audio-only model."},
    {Engine::Kokoro,"kokoro_clause_pause","clause_pause","Clause pause (s)",OptionKind::Float,.1,0,2,.05,"Applied at internal batch joins by the current audio-only model."},
    {Engine::Kitten2,"kitten2_seed","seed","Generation seed",OptionKind::Int,42,0,2147483647,1},
    {Engine::Kitten2,"kitten2_preset","preset","Vocal delivery",OptionKind::KittenPreset},
    {Engine::Kitten2,"kitten2_note",nullptr,"Optional qualified local Kitten 2 CPU pack; select the model directory containing kitten2/config.json and cpp/. Stable or expressive delivery; native child per chunk (model is not retained), whole chunks, no downloads or cloud fallback.",OptionKind::Note},
    {Engine::Moss,"moss_seed","seed","Generation seed",OptionKind::Int,42,0,2147483647,1},
    {Engine::Moss,"moss_note",nullptr,"Optional qualified MOSS 100M ONNX CPU pack. Select the parent directory containing moss/MOSS-TTS-Nano-100M-ONNX and its codec. Four built-in English voices; no downloads or cloud fallback.",OptionKind::Note},
    {Engine::SanoTTS,"sanotts_length_scale","length_scale","Phoneme length scale",OptionKind::Float,1,.5,2,.05,"Lower is faster; higher is slower."},
    {Engine::SanoTTS,"sanotts_note",nullptr,"Local CPU speech. Tiny uses native C inference; Nano and Heart use the packaged DSP runtime. Place the selected GPL-3.0 voice in sanotts/ under the model directory. No automatic download or fallback.",OptionKind::Note},
    {Engine::Piper,"piper_length_scale","length_scale","Phoneme length scale",OptionKind::Float,1,.5,2,.05,"Lower is faster; higher is slower."},
    {Engine::Piper,"piper_noise_scale","noise_scale","Generator noise",OptionKind::Float,.667,0,2,.001},
    {Engine::Piper,"piper_noise_w_scale","noise_w_scale","Phoneme width noise",OptionKind::Float,.8,0,2,.01},
    {Engine::Piper,"piper_normalize_audio","normalize_audio","Normalize speech",OptionKind::Bool,1},
    {Engine::Piper,"piper_volume","volume","Synthesis volume",OptionKind::Float,1,.05,2,.05},
    {Engine::Chatterbox,"chatterbox_temperature","temperature","Temperature",OptionKind::Float,.8,.1,1.5,.05},
    {Engine::Chatterbox,"chatterbox_top_k","top_k","Top-K (0 = disabled)",OptionKind::Int,1000,0,6563,1},
    {Engine::Chatterbox,"chatterbox_top_p","top_p","Top-P",OptionKind::Float,.95,.05,1,.01},
    {Engine::Chatterbox,"chatterbox_repetition_penalty","repetition_penalty","Repetition penalty",OptionKind::Float,1.2,.5,2,.05},
    {Engine::Chatterbox,"chatterbox_audio_prompt_path","audio_prompt_path","Reference audio (optional)",OptionKind::Reference,0,0,0,0,"Local WAV/FLAC, longer than 5 seconds, up to 60 seconds and 32 MiB. Use only recordings you have permission to use. Blank restores the built-in voice."},
    {Engine::Chatterbox,"chatterbox_norm_loudness","norm_loudness","Normalize reference loudness",OptionKind::Bool,1,0,0,0,"Only applies to reference audio."},
    {Engine::Edge,"edge_rate","rate","Speech rate (%)",OptionKind::Int,0,-50,100,1},
    {Engine::Edge,"edge_pitch","pitch","Pitch (Hz)",OptionKind::Int,0,-50,50,1},
    {Engine::Edge,"edge_volume","volume","Synthesis volume (%)",OptionKind::Int,0,-90,100,1},
    {Engine::TikTok,"tiktok_controls_note",nullptr,"TikTok supports voice selection only; use OBS audio filters for post-processing.",OptionKind::Note},
};
void option_defaults(obs_data_t* d){
    for(const auto& o:options){
        switch(o.kind){
        case OptionKind::Float:obs_data_set_default_double(d,o.key,o.initial);break;
        case OptionKind::Int:obs_data_set_default_int(d,o.key,int64_t(o.initial));break;
        case OptionKind::Bool:obs_data_set_default_bool(d,o.key,o.initial!=0);break;
        case OptionKind::KittenPreset:obs_data_set_default_string(d,o.key,"stable");break;
        case OptionKind::ZonosPhraseStyle:obs_data_set_default_string(d,o.key,"none");break;
        case OptionKind::ZonosLanguage:case OptionKind::Language:obs_data_set_default_string(d,o.key,"auto");break;
        case OptionKind::ScyllaGeneration:obs_data_set_default_string(d,o.key,"v2");break;
        case OptionKind::ScyllaMode:obs_data_set_default_string(d,o.key,"trained");break;
        case OptionKind::ScyllaVoice:obs_data_set_default_string(d,o.key,!strcmp(o.key,"scylla_parent_c")?"poppy":!strcmp(o.key,"scylla_parent_d")?"felix":"gwen");break;
        case OptionKind::ScyllaLocale:obs_data_set_default_string(d,o.key,"auto");break;
        case OptionKind::ScyllaStyle:obs_data_set_default_string(d,o.key,"Neutral");break;
        case OptionKind::ScyllaDesign:case OptionKind::JsonFile:case OptionKind::Text:
        case OptionKind::Reference:obs_data_set_default_string(d,o.key,"");break;
        default:break;
        }
    }
}
std::string selected_options(obs_data_t* d,Engine engine){
    auto* out=obs_data_create();
    for(const auto& o:options){
        if(o.engine!=engine||!o.param)continue;
        if(engine==Engine::Scylla&&strcmp(obs_data_get_string(d,"scylla_generation"),"v4")){
            const std::string key=o.key;
            if(key=="scylla_generation"||key=="scylla_punctuation_pause_ms"||key=="scylla_intensity"||key=="scylla_pace"||key=="scylla_model_pitch"||key.rfind("scylla_auto_",0)==0)continue;
        }
        switch(o.kind){
        case OptionKind::Float:{
            const auto v=obs_data_get_double(d,o.key);
            obs_data_set_double(out,o.param,std::isfinite(v)?std::clamp(v,o.low,o.high):o.initial);break;
        }
        case OptionKind::Int:obs_data_set_int(out,o.param,std::clamp<int64_t>(obs_data_get_int(d,o.key),int64_t(o.low),int64_t(o.high)));break;
        case OptionKind::Bool:obs_data_set_bool(out,o.param,obs_data_get_bool(d,o.key));break;
        case OptionKind::ScyllaGeneration:case OptionKind::ScyllaMode:case OptionKind::ScyllaVoice:case OptionKind::ScyllaLocale:case OptionKind::ScyllaStyle:case OptionKind::ScyllaDesign:case OptionKind::JsonFile:case OptionKind::Text:
        case OptionKind::KittenPreset:case OptionKind::ZonosPhraseStyle:case OptionKind::ZonosLanguage:case OptionKind::Language:case OptionKind::Reference:obs_data_set_string(out,o.param,obs_data_get_string(d,o.key));break;
        default:break;
        }
    }
    std::string json=obs_data_get_json(out);obs_data_release(out);return json;
}
bool zonos_detail(const Option& o){
    if(o.engine!=Engine::Zonos3)return false;
    const std::string key=o.key;
    return key=="zonos3_projection"||key=="zonos3_liveliness"||key=="zonos3_pitch"||key=="zonos3_intonation"||key=="zonos3_softness"||key=="zonos3_loudness"||key=="zonos3_temperature"||key=="zonos3_seed"||key=="zonos3_note";
}
void option_visibility(obs_properties_t* p,Engine engine,obs_data_t* d=nullptr){
    if(auto* f=obs_properties_get(p,"zonos3_details"))obs_property_set_visible(f,engine==Engine::Zonos3);
    if(auto* f=obs_properties_get(p,"zonos3_advanced"))obs_property_set_visible(f,engine==Engine::Zonos3&&d&&obs_data_get_bool(d,"zonos3_details"));
    for(const auto& o:options){
        if(auto* field=obs_properties_get(p,o.key)){
            bool show=o.engine==engine;
            if(show&&!strcmp(o.key,"zonos3_phrase"))show=d&&strcmp(obs_data_get_string(d,"zonos3_phrase_style"),"none");
            if(show&&d){
                if(o.kind==OptionKind::Language)show=!obs_data_get_bool(d,"kokoro_is_phonemes");
                else if(!strcmp(o.key,"chatterbox_norm_loudness"))show=*obs_data_get_string(d,"chatterbox_audio_prompt_path")!=0;
                if(engine==Engine::Scylla){
                    const std::string mode=obs_data_get_string(d,"scylla_mode"),style=obs_data_get_string(d,"scylla_style");
                    const bool multi=mode=="trio"||mode=="quartet",blend=mode=="blend"||multi,quad=mode=="quartet",independent=obs_data_get_bool(d,"scylla_independent");
                    const std::string key=o.key;
                    if(key=="scylla_parent_b"||key=="scylla_independent")show=blend;
                    else if(key=="scylla_parent_c")show=multi;
                    else if(key=="scylla_parent_d")show=quad;
                    else if(key=="scylla_blend_c")show=multi&&!independent;
                    else if(key=="scylla_blend_d")show=quad&&!independent;
                    else if(key=="scylla_identity_c"||key=="scylla_prosody_c"||key=="scylla_vocoder_c")show=multi&&independent;
                    else if(key=="scylla_identity_d"||key=="scylla_prosody_d"||key=="scylla_vocoder_d")show=quad&&independent;
                    else if(key=="scylla_blend")show=blend&&!independent;
                    else if(key=="scylla_identity"||key=="scylla_prosody"||key=="scylla_vocoder")show=blend&&independent;
                    else if(key=="scylla_recipe"||key=="scylla_design")show=mode=="recipe";
                    else if(key=="scylla_style_file")show=style=="File";
                    else if(key=="scylla_energy"||key=="scylla_tension"||key=="scylla_valence"||key=="scylla_assertiveness"||key=="scylla_pitch")show=style=="Custom"&&strcmp(obs_data_get_string(d,"scylla_generation"),"v4");
                    else if(key=="scylla_punctuation_pause_ms")show=!strcmp(obs_data_get_string(d,"scylla_generation"),"v4");
                    else if(key.rfind("scylla_auto_",0)==0)show=style=="Custom"&&!strcmp(obs_data_get_string(d,"scylla_generation"),"v4");
                    else if(key=="scylla_intensity"||key=="scylla_pace"||key=="scylla_model_pitch"){
                        const char* automatic=key=="scylla_intensity"?"scylla_auto_intensity":key=="scylla_pace"?"scylla_auto_pace":"scylla_auto_pitch";
                        show=style=="Custom"&&!strcmp(obs_data_get_string(d,"scylla_generation"),"v4")&&!obs_data_get_bool(d,automatic);
                    }else if(key=="scylla_weight"||key=="scylla_resonance"||key=="scylla_air")show=style=="Custom";
                }
            }
            obs_property_set_visible(field,show);
        }
    }
    if(auto* voice=obs_properties_get(p,"voice_zonos3"))
        obs_property_set_visible(voice,engine==Engine::Zonos3&&(!d||!*obs_data_get_string(d,"zonos3_reference_path")));
    if(auto* voice=obs_properties_get(p,"voice_scylla"))
        obs_property_set_visible(voice,engine==Engine::Scylla&&(!d||strcmp(obs_data_get_string(d,"scylla_mode"),"recipe")));
}
// This is a bounded UI-only catalog hint, not the worker's recipe
// validator. Never contact inference or parse a file on the audio thread.
std::vector<std::string> scylla_recipe_ids(const std::string& path){
    constexpr size_t limit=65536;
    if(path.empty()||path.front()!='/'||path.size()<5||path.substr(path.size()-5)!=".json")return {};
    const int fd=open(path.c_str(),O_RDONLY|O_CLOEXEC|O_NONBLOCK|O_NOFOLLOW);
    if(fd<0)return {};
    struct CloseFd{int value;~CloseFd(){close(value);}} close_fd{fd};
    struct stat info{};
    if(fstat(fd,&info)||!S_ISREG(info.st_mode)||info.st_size<=0||uint64_t(info.st_size)>limit)return {};
    std::string json;
    char buffer[4096];
    for(;;){
        const auto n=read(fd,buffer,sizeof(buffer));
        if(n<0)return {};
        if(!n)break;
        if(json.size()+size_t(n)>limit)return {};
        json.append(buffer,size_t(n));
    }
    if(json.find('\0')!=std::string::npos)return {};
    auto* doc=obs_data_create_from_json(json.c_str());
    if(!doc)return {};
    std::vector<std::string> ids;
    const auto version=obs_data_get_int(doc,"schema");
    auto* rows=obs_data_get_array(doc,"blends");
    if(version>=1&&version<=3&&rows&&obs_data_array_count(rows)<=32){
        for(size_t i=0;i<obs_data_array_count(rows);++i){
            auto* row=obs_data_array_item(rows,i);
            if(!row){ids.clear();break;}
            std::string id=obs_data_get_string(row,"name");obs_data_release(row);
            const bool valid=!id.empty()&&id.size()<=40&&id[0]>='a'&&id[0]<='z'&&
                std::all_of(id.begin(),id.end(),[](char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-';});
            if(!valid||std::find(ids.begin(),ids.end(),id)!=ids.end()){ids.clear();break;}
            ids.push_back(std::move(id));
        }
    }
    if(rows)obs_data_array_release(rows);
    obs_data_release(doc);
    return ids;
}
void refresh_scylla_catalog(obs_properties_t* p,obs_data_t* d){
    auto* field=obs_properties_get(p,"scylla_design");
    if(!field)return;
    obs_property_list_clear(field);
    if(strcmp(obs_data_get_string(d,"scylla_mode"),"recipe"))return;
    for(const auto& id:scylla_recipe_ids(obs_data_get_string(d,"scylla_recipe")))
        obs_property_list_add_string(field,id.c_str(),id.c_str());
    // Do not auto-select another design or mutate saved settings on failure.
}
bool option_changed(obs_properties_t* p,obs_property_t* field,obs_data_t* d){
    const auto engine=parse_engine(obs_data_get_string(d,"backend"));
    option_visibility(p,engine,d);
    if(engine==Engine::Scylla&&field&&(!strcmp(obs_property_name(field),"scylla_recipe")||!strcmp(obs_property_name(field),"scylla_mode")))
        refresh_scylla_catalog(p,d);
    return true;
}
void add_options(obs_properties_t* p,bool details=false){
    for(const auto& o:options){
        if(zonos_detail(o)!=details)continue;
        obs_property_t* field=nullptr;
        switch(o.kind){
        case OptionKind::Float:field=obs_properties_add_float_slider(p,o.key,o.label,o.low,o.high,o.step);break;
        case OptionKind::Int:field=o.high>100000?obs_properties_add_int(p,o.key,o.label,int(o.low),int(o.high),int(o.step)):obs_properties_add_int_slider(p,o.key,o.label,int(o.low),int(o.high),int(o.step));break;
        case OptionKind::Bool:field=obs_properties_add_bool(p,o.key,o.label);break;
        case OptionKind::KittenPreset:
            field=obs_properties_add_list(p,o.key,o.label,OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
            obs_property_list_add_string(field,"Stable","stable");
            obs_property_list_add_string(field,"Expressive","expressive");break;
        case OptionKind::Language:
            field=obs_properties_add_list(p,o.key,o.label,OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
            obs_property_list_add_string(field,"Match voice","auto");
            obs_property_list_add_string(field,"English (US)","en-us");
            obs_property_list_add_string(field,"English (UK)","en-gb");break;
        case OptionKind::ZonosPhraseStyle:
            field=obs_properties_add_list(p,o.key,o.label,OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
            for(auto item:{std::pair<const char*,const char*>{"No special phrase","none"},{"Whisper","whisper"},{"Emphasize","emphasis"},{"Excited","excited"},{"Calm","calm"}})obs_property_list_add_string(field,item.first,item.second);
            break;
        case OptionKind::ZonosLanguage:
            field=obs_properties_add_list(p,o.key,o.label,OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
            obs_property_list_add_string(field,"Default (English normalization)","auto");
            for(auto item:{std::pair<const char*,const char*>{"English (UK)","en_gb"},{"English (US)","en"},{"Arabic","ar"},{"Bengali","bn"},{"Bulgarian","bg"},{"Chinese","zh"},{"Czech","cs"},{"Danish","da"},{"Dutch","nl"},{"Finnish","fi"},{"French","fr"},{"Georgian","ka"},{"German","de"},{"Greek","el"},{"Gujarati","gu"},{"Hebrew","he"},{"Hindi","hi"},{"Hungarian","hu"},{"Indonesian","id"},{"Italian","it"},{"Japanese","ja"},{"Kannada","kn"},{"Korean","ko"},{"Malay","ms"},{"Malayalam","ml"},{"Marathi","mr"},{"Norwegian","no"},{"Odia","or"},{"Polish","pl"},{"Portuguese","pt"},{"Punjabi","pa"},{"Romanian","ro"},{"Russian","ru"},{"Slovak","sk"},{"Spanish","es"},{"Swedish","sv"},{"Tagalog","tl"},{"Tamil","ta"},{"Telugu","te"},{"Thai","th"},{"Turkish","tr"},{"Ukrainian","uk"},{"Urdu","ur"},{"Vietnamese","vi"}})obs_property_list_add_string(field,item.first,item.second);
            break;
        case OptionKind::ScyllaGeneration:case OptionKind::ScyllaMode:case OptionKind::ScyllaVoice:case OptionKind::ScyllaLocale:case OptionKind::ScyllaStyle:
            field=obs_properties_add_list(p,o.key,o.label,OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
            if(o.kind==OptionKind::ScyllaGeneration){
                obs_property_list_add_string(field,"V2 (legacy dynamic voices)","v2");
                obs_property_list_add_string(field,"V4 (measured delivery)","v4");
            }else if(o.kind==OptionKind::ScyllaMode){
                obs_property_list_add_string(field,"Trained voice","trained");
                obs_property_list_add_string(field,"Two-parent mix","blend");
                obs_property_list_add_string(field,"Three-parent mix","trio");
                obs_property_list_add_string(field,"Four-parent mix","quartet");
                obs_property_list_add_string(field,"Imported Voice Studio design","recipe");
            }else if(o.kind==OptionKind::ScyllaVoice){
                for(auto v:stts::ScyllaVoices)obs_property_list_add_string(field,v.label,v.id);
            }else if(o.kind==OptionKind::ScyllaLocale){
                obs_property_list_add_string(field,"Match design","auto");
                for(auto v:{"en_us","en_gb","de","es","fr","it","vi"})obs_property_list_add_string(field,v,v);
            }else for(auto v:{"Neutral","Soft","Assertive","Warm","Bright","Lower pitch","Higher pitch","Custom","File"})obs_property_list_add_string(field,v,v);
            break;
        case OptionKind::JsonFile:{
            char* directory=obs_module_config_path("scylla-designs");
            field=obs_properties_add_path(p,o.key,o.label,OBS_PATH_FILE,"JSON (*.json)",directory);
            bfree(directory);break;
        }
        case OptionKind::ScyllaDesign:field=obs_properties_add_list(p,o.key,o.label,OBS_COMBO_TYPE_EDITABLE,OBS_COMBO_FORMAT_STRING);break;
        case OptionKind::Text:field=obs_properties_add_text(p,o.key,o.label,OBS_TEXT_DEFAULT);break;
        case OptionKind::Reference:field=obs_properties_add_path(p,o.key,o.label,OBS_PATH_FILE,o.engine==Engine::Zonos3?"PCM WAV (*.wav)":"Audio (*.wav *.flac)",nullptr);break;
        case OptionKind::Note:field=obs_properties_add_text(p,o.key,o.label,OBS_TEXT_INFO);break;
        }
        if(o.detail)obs_property_set_long_description(field,o.detail);
        if(!strcmp(o.key,"kokoro_is_phonemes")||o.kind==OptionKind::Reference||o.kind==OptionKind::ZonosPhraseStyle||o.kind==OptionKind::ScyllaGeneration||o.kind==OptionKind::ScyllaMode||o.kind==OptionKind::ScyllaStyle||!strncmp(o.key,"scylla_auto_",12)||!strcmp(o.key,"scylla_independent")||!strcmp(o.key,"scylla_recipe"))
            obs_property_set_modified_callback(field,option_changed);
    }
}
struct Config {
    std::string voice,uuid,text;
    bool monitor=false;
    Engine selected=Engine::Invalid;
    int ttl=0;
    std::string synthesis_options;
    std::string reader_assets;
    ScyllaRoute scylla;
    std::string stt_source;
    bool stt=false,plugin_input=false,stt_barge_in=false,stt_allow_cloud=false,moshi_streaming=false,moshi_paired=false;
};
enum class SpeechPhase { Idle, Generating, Speaking, Failed };
struct State {
    obs_source_t* context;
    std::mutex mutex;
    std::condition_variable cv;
    Config config;
    std::string pending,observed,spoken;
    SpeechPhase phase=SpeechPhase::Idle;
    uint64_t phase_generation=0;
    bool worker_busy=false;
    struct Phrase {std::string text;uint64_t ticket=0;};
    std::deque<Phrase> relay_queue;
    lll_creative::Receipts receipts;
    uint64_t next_ticket=0,active_ticket=0;
    // All callers already hold mutex. Retire active and queued requests
    // before invalidating the worker generation. Never change terminal receipts.
    void retire_tickets(){
        receipts.set(active_ticket,"cancelled",true);
        for(const auto& phrase:relay_queue)receipts.set(phrase.ticket,"cancelled",true);
        relay_queue.clear();
    }
    uint64_t relay_sequence=0;
    bool relay_bound=false;
    stts::BargeIn barge;
    uint64_t barge_interrupts=0;
    std::chrono::steady_clock::time_point changed{},next_poll{};
    std::atomic<bool> stopping{false},active{false},enabled{true};
    std::atomic<uint64_t> generation{0},completed{0},failed{0};
    std::atomic<uint64_t> stream_completed{0},stream_frames{0},stream_underruns{0},stream_boundaries{0},stream_rebuffered{0},stream_steered_spans{0};
    std::thread worker,lease_worker;
    std::atomic<int64_t> reader_pid{0};
    std::map<int64_t,std::shared_ptr<ReaderSession>> explorer_leases;
    int64_t next_explorer_lease=0;
    const std::string lease_id;
    State(obs_source_t* c):context(c),
        lease_id(std::to_string(getpid())+"-"+std::to_string(os_gettime_ns())+"-"+std::to_string(reinterpret_cast<uintptr_t>(this))){}
    bool current(uint64_t g) const {
        return !stopping.load()&&active.load()&&enabled.load()&&generation.load()==g;
    }
};
// Called only by the source worker, never by the audio capture callback.
void speech_phase(State& s,uint64_t g,SpeechPhase phase){
    std::lock_guard lock(s.mutex);
    if(s.current(g)){s.phase=phase;s.phase_generation=g;}
}
const char* speech_activity_locked(const State& s){
    if(!s.active||!s.enabled||s.stopping)return "inactive";
    if(s.worker_busy&&s.phase_generation!=s.generation.load())return "stopping";
    if(s.worker_busy)return s.phase==SpeechPhase::Speaking?"speaking":"generating";
    if(!s.pending.empty()||!s.relay_queue.empty())return "queued";
    if(s.phase_generation==s.generation.load()&&s.phase==SpeechPhase::Failed)return "failed";
    if(s.config.plugin_input||s.config.stt||(s.config.monitor&&!s.config.uuid.empty()))return "waiting";
    return "ready";
}
bool known_voice(Engine e,const std::string& voice){
    if(e==Engine::Kokoro||e==Engine::KokoroNative){for(auto v:stts::KokoroVoices)if(voice==v.id)return true;return false;}
    if(e==Engine::Kitten2){for(auto v:stts::KittenVoices)if(voice==v.id)return true;return false;}
    if(e==Engine::Moss){for(auto v:stts::MossVoices)if(voice==v.id)return true;return false;}
    if(e==Engine::SanoTTS){for(auto v:stts::SanoVoices)if(voice==v.id)return true;return false;}
    if(e==Engine::Zonos3){for(auto v:stts::Zonos3Voices)if(voice==v.id)return true;return false;}
    if(e==Engine::Scylla){for(auto v:stts::ScyllaVoices)if(voice==v.id)return true;return false;}
    if(e==Engine::TikTok){for(auto v:stts::TikTokVoices)if(voice==v.id)return true;return false;}
    if(e==Engine::Edge){for(auto v:stts::EdgeVoices)if(voice==v.id)return true;return false;}
    if(e==Engine::Bark)return voice=="default"||voice=="en_speaker_0"||voice=="en_speaker_1";
    if(e==Engine::Spectral||e==Engine::SpectralVocal)return voice=="default"||voice=="gotrax";
    return (e==Engine::MoshiNative||e==Engine::Piper||e==Engine::Chatterbox||e==Engine::ChatterboxNative||e==Engine::CodecCpp||e==Engine::Bark)&&voice==default_voice(e);
}
struct StreamBuffer {
    uint32_t rate=44100;
    size_t max_bytes()const{return size_t(rate)*2*40;}
    std::mutex mutex;
    std::condition_variable cv;
    std::vector<uint8_t> bytes;
    bool done=false,success=false;
    std::chrono::steady_clock::time_point first_pcm{};
    std::atomic<bool> stop{false};
};
struct Transfer {
    State* state;
    uint64_t generation;
    std::vector<uint8_t> bytes;
    bool native_options=false;
    size_t max_bytes=9*1024*1024;
    StreamBuffer* stream=nullptr;
    bool pcm_header=false,chunked_header=false;
    const std::atomic<bool>* cancelled=nullptr;
    bool current() const {return state->current(generation)&&(!cancelled||!cancelled->load());}
};
size_t receive(char* p,size_t size,size_t nmemb,void* opaque){
    auto& t=*static_cast<Transfer*>(opaque);
    const size_t max=t.max_bytes;
    if(size&&nmemb>max/size)return 0;
    size_t n=size*nmemb;
    if(n>max-t.bytes.size()||!t.current())return 0;
    if(t.stream){
        auto& stream=*t.stream;
        if(stream.stop.load()||!t.native_options||!t.pcm_header||!t.chunked_header)return 0;
        try{
            std::lock_guard lock(stream.mutex);
            if(n>stream.max_bytes()-stream.bytes.size())return 0;
            if(n&&stream.bytes.empty())stream.first_pcm=std::chrono::steady_clock::now();
            stream.bytes.insert(stream.bytes.end(),p,p+n);
        }catch(...){return 0;}
        stream.cv.notify_one();return n;
    }
    t.bytes.insert(t.bytes.end(),p,p+n);return n;
}
size_t receive_header(char* p,size_t size,size_t nmemb,void* opaque){
    auto& t=*static_cast<Transfer*>(opaque);
    const size_t n=size*nmemb;
    const std::string line(p,n);
    if(line.rfind("HTTP/",0)==0){t.native_options=false;t.pcm_header=false;t.chunked_header=false;}
    if(t.stream){
        auto matches=[&](const char* key,const char* expected){
            const auto len=strlen(key);
            if(line.size()<len||strncasecmp(line.c_str(),key,len))return false;
            auto first=line.find_first_not_of(" \t\r\n",len),last=line.find_last_not_of(" \t\r\n");
            return first!=std::string::npos&&last>=first&&line.substr(first,last-first+1)==expected;
        };
        const std::string mime="audio/pcm;rate="+std::to_string(t.stream->rate)+";encoding=signed-int;bits=16";
        if(matches("content-type:",mime.c_str()))t.pcm_header=true;
        if(matches("transfer-encoding:","chunked"))t.chunked_header=true;
    }
    constexpr const char* key="x-sound-tts-options:";
    if(line.size()>=strlen(key)&&strncasecmp(line.c_str(),key,strlen(key))==0){
        auto value=line.substr(strlen(key));
        auto first=value.find_first_not_of(" \t\r\n");
        auto last=value.find_last_not_of(" \t\r\n");
        t.native_options=first!=std::string::npos&&value.substr(first,last-first+1)=="1";
    }
    return n;
}
int progress(void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t){
    auto& t=*static_cast<Transfer*>(p);
    return t.current()&&(!t.stream||!t.stream->stop.load())?0:1;
}
bool synth(State& s,Engine engine,const std::string& voice,const std::string& text,uint64_t g,int ttl,const std::string& options_json,stts::TtsPcm& pcm,StreamBuffer* stream=nullptr,const std::atomic<bool>* cancelled=nullptr){
    if(!s.current(g)||(cancelled&&cancelled->load())||engine_unavailable(engine))return false;
    if(text.size()>(engine==Engine::SpectralVocal?4096:stts::MaxChunkBytes)||!stts::valid_speech_text(text)||!known_voice(engine,voice))return false;
    const bool tiktok=engine==Engine::TikTok;
    std::string socket;
    std::shared_ptr<ReaderSession> reader;
    if(!tiktok){
        std::string assets;ScyllaRoute scylla;bool paired=false;
        {std::lock_guard lock(s.mutex);if(!s.current(g))return false;assets=s.config.reader_assets;scylla=s.config.scylla;paired=engine==Engine::MoshiNative&&s.config.moshi_paired;}
        if(paired&&assets.empty())return false;
        if(managed_reader_engine(engine)&&!assets.empty()){
            reader=engine==Engine::Scylla?acquire_scylla(scylla):acquire_reader(assets,engine,paired);
            if(!reader||!s.current(g))return false;
            socket=reader->child.path();
        }else socket=local_socket(engine);
        if(engine==Engine::Scylla&&!reader&&!socket.empty()){
            auto* opts=obs_data_create_from_json(options_json.c_str());
            if(!opts)return false;
            const bool v4=!strcmp(obs_data_get_string(opts,"generation"),"v4");
            obs_data_release(opts);
            if(v4)socket=std::string(std::getenv("XDG_RUNTIME_DIR"))+"/lll-sound-scylla-v4/speech.sock";
        }
        if(socket.empty())return false;
    }else if(text.size()>stts::TikTokChunkBytes)return false;
    auto* args=obs_data_create();
    obs_data_set_string(args,"voice",voice.c_str());
    if(tiktok){
        obs_data_set_string(args,"text",text.c_str());
    }else{
        obs_data_set_string(args,"model",model(engine));
        obs_data_set_string(args,"input",text.c_str());
        obs_data_set_string(args,"response_format",stream?"pcm16":"wav");
        if(local_model(engine)&&engine!=Engine::Spectral&&engine!=Engine::Scylla&&engine!=Engine::Bark)obs_data_set_int(args,"retention_ttl",ttl);
        auto* opts=obs_data_create_from_json(options_json.c_str());
        if(!opts){obs_data_release(args);return false;}
        obs_data_set_obj(args,"options",opts);obs_data_release(opts);
    }
    std::string json=obs_data_get_json(args);
    obs_data_release(args);
    auto* curl=curl_easy_init();
    if(!curl)return false;
    auto* headers=curl_slist_append(nullptr,"Content-Type: application/json");
    Transfer transfer{&s,g,{}};
    transfer.stream=stream;transfer.cancelled=cancelled;
    curl_easy_setopt(curl,CURLOPT_URL,tiktok?stts::TikTokEndpoint:stream?"http://localhost/v1/audio/stream":"http://localhost/v1/audio/speech");
    if(tiktok){
        transfer.max_bytes=stts::TikTokMaxResponse;
        curl_easy_setopt(curl,CURLOPT_USERAGENT,"LiveLatentLab-Sound/1.0");
        curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);
        curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
    }
    if(!tiktok)curl_easy_setopt(curl,CURLOPT_UNIX_SOCKET_PATH,socket.c_str());
    if(stream)curl_easy_setopt(curl,CURLOPT_FAILONERROR,1L);
    curl_easy_setopt(curl,CURLOPT_PROXY,"");
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,tiktok?5000L:1500L);
    // The packaged CUDA Python runtime can spend over 45 seconds on its
    // first local model load (particularly on a mounted volume). Preserve
    // generation cancellation but allow that bounded cold startup.
    curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,tiktok?15000L:engine==Engine::Chatterbox&&reader?120000L:45000L);
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
    curl_easy_setopt(curl,CURLOPT_POSTFIELDS,json.c_str());
    curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,long(json.size()));
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,receive);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&transfer);
    curl_easy_setopt(curl,CURLOPT_HEADERFUNCTION,receive_header);
    curl_easy_setopt(curl,CURLOPT_HEADERDATA,&transfer);
    curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,progress);
    curl_easy_setopt(curl,CURLOPT_XFERINFODATA,&transfer);
    const auto result=curl_easy_perform(curl);
    long status=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);
    curl_slist_free_all(headers);curl_easy_cleanup(curl);
    if(!tiktok&&result==CURLE_OK&&status==200&&!transfer.native_options){
        blog(LOG_WARNING,"[Sound/TTS] %s worker is older than the native options protocol; restart the service",model(engine));
        return false;
    }
    if(result!=CURLE_OK||status!=200||!transfer.current())return false;
    if(stream)return transfer.native_options&&transfer.pcm_header&&transfer.chunked_header&&!stream->stop.load();
    if(tiktok){
        if(!stts::decode_tiktok_response(std::string(transfer.bytes.begin(),transfer.bytes.end()),pcm)||!s.current(g))return false;
        blog(LOG_INFO,"[Sound/TTS] SOUND_TIKTOK_NATIVE_HTTP_PASS rate=%u frames=%zu",pcm.rate,pcm.samples.size());
        return true;
    }
    return stts::decode_tts_wav(transfer.bytes,pcm);
}
struct PlaybackClock {
    std::chrono::steady_clock::time_point next{};
    uint64_t timestamp=0;
};
bool play(State& s,const stts::TtsPcm& pcm,uint64_t g,PlaybackClock* timeline=nullptr){
    speech_phase(s,g,SpeechPhase::Speaking);
    // Preserve the end of the previous PCM chunk when it is ready on time.
    // Rebase only for a real generation stall; never backdate late speech.
    auto start=std::chrono::steady_clock::now();
    auto clock=os_gettime_ns();
    if(timeline&&timeline->timestamp){
        if(start<=timeline->next+20ms){
            start=timeline->next;
            clock=timeline->timestamp;
        }else{
            blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_PREFETCH_REBUFFER ms=%lld",
                (long long)std::chrono::duration_cast<std::chrono::milliseconds>(start-timeline->next).count());
        }
    }
    const size_t block=pcm.rate/50;
    for(size_t i=0;i<pcm.samples.size();i+=block){
        if(!s.current(g))return false;
        const auto elapsed=std::chrono::nanoseconds(uint64_t(i)*1000000000ULL/pcm.rate);
        {
            std::unique_lock<std::mutex> lock(s.mutex);
            s.cv.wait_until(lock,start+elapsed,[&]{return !s.current(g);});
        }
        if(!s.current(g))return false;
        if(std::chrono::steady_clock::now()>start+elapsed+250ms)return false;
        obs_source_audio audio{};
        audio.data[0]=reinterpret_cast<const uint8_t*>(pcm.samples.data()+i);
        audio.frames=uint32_t(std::min(block,pcm.samples.size()-i));
        audio.format=AUDIO_FORMAT_FLOAT_PLANAR;audio.speakers=SPEAKERS_MONO;
        audio.samples_per_sec=pcm.rate;audio.timestamp=clock+uint64_t(elapsed.count());
        obs_source_output_audio(s.context,&audio);
    }
    // Keep the last packet's duration before the next utterance.
    std::unique_lock<std::mutex> lock(s.mutex);
    const auto duration=std::chrono::nanoseconds(uint64_t(pcm.samples.size())*1000000000ULL/pcm.rate);
    s.cv.wait_until(lock,start+duration,[&]{return !s.current(g);});
    if(!s.current(g))return false;
    if(timeline){timeline->next=start+duration;timeline->timestamp=clock+uint64_t(duration.count());}
    return true;
}
bool play_cloud_chunks(State& s,Engine engine,const std::string& voice,
                       std::vector<std::string>& chunks,uint64_t g,int ttl,
                       const std::string& options,size_t& played,size_t& total_frames){
    chunks.erase(std::remove_if(chunks.begin(),chunks.end(),[](const auto& c){return !stts::has_speech(c);}),chunks.end());
    if(chunks.empty())return false;
    stts::TtsPcm pcm;
    speech_phase(s,g,SpeechPhase::Generating);
    if(!synth(s,engine,voice,chunks.front(),g,ttl,options,pcm))return false;
    PlaybackClock timeline;
    for(size_t i=0;i<chunks.size();++i){
        if(!s.current(g))return false;
        // Exactly one next chunk may be synthesized while this one plays.
        // The producer never calls OBS, and its future is joined on every exit.
        std::atomic<bool> cancelled{false};
        std::future<std::pair<bool,stts::TtsPcm>> next;
        if(i+1<chunks.size()){
            next=std::async(std::launch::async,[&,index=i+1]{
                stts::TtsPcm result;
                const bool ok=synth(s,engine,voice,chunks[index],g,ttl,options,result,nullptr,&cancelled);
                return std::make_pair(ok,std::move(result));
            });
        }
        bool ok=false;
        try{ok=play(s,pcm,g,&timeline);}catch(...){cancelled=true;throw;}
        if(!ok){cancelled=true;return false;}
        ++played;total_frames+=pcm.samples.size();
        blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_CLOCKED_20261118_T721 backend=%s rate=%u frames=%zu",
             model(engine),pcm.rate,pcm.samples.size());
        if(!next.valid())break;
        if(next.wait_for(0ms)!=std::future_status::ready)speech_phase(s,g,SpeechPhase::Generating);
        auto result=next.get();
        if(!result.first||!s.current(g))return false;
        pcm=std::move(result.second);
    }
    return s.current(g);
}
// Only the source worker plays audio; the bounded curl producer never calls OBS.
// Prebuffer 400 ms for Zonos or 1200 ms for Moshi unless already ended.
// A delayed chunk boundary may rebuffer briefly; mid-chunk starvation and
// truncated streams fail rather than repeating or synthesizing silence.
template<uint32_t rate=44100>
bool stream_play(State& s,Engine engine,const std::string& voice,const std::vector<stts::PhraseChunk>& chunks,uint64_t g,int ttl,const std::string& opts,size_t& played,size_t& frames){
    constexpr size_t block=rate/50;
    bool paired=false;
    {std::lock_guard lock(s.mutex);paired=engine==Engine::MoshiNative&&s.config.moshi_paired;}
    // Called only while holding the buffer mutex; cold model loading is
    // excluded from the measured PCM arrival rate.
    auto prebuffer=[&](const StreamBuffer& buffer){
        unsigned ms=rate==24000?1200:400;
        if(paired){
            const auto elapsed=buffer.first_pcm==std::chrono::steady_clock::time_point{}?0:
                std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-buffer.first_pcm).count();
            ms=stts::moshi_pair_prebuffer_ms(buffer.bytes.size()*1000ULL/(rate*2),uint64_t(std::max<int64_t>(0,elapsed)));
        }
        return size_t(rate)*2*ms/1000;
    };
    // Two reusable slots: one playing, one being prefetched. Exactly one
    // upstream request at a time, even if playback is much slower than inference.
    std::array<StreamBuffer,2> slots;
    for(auto& slot:slots)slot.rate=rate;
    std::mutex gate;std::condition_variable ready;size_t consumed=0;
    std::atomic<bool> stop{false};
    std::thread producer([&]{
        for(size_t i=0;i<chunks.size();++i){
            {
                std::unique_lock lock(gate);
                while(i>=consumed+slots.size()&&!stop.load()&&s.current(g))ready.wait_for(lock,20ms);
                if(stop.load()||!s.current(g))return;
            }
            auto& buffer=slots[i%slots.size()];bool ok=false;
            try{
                if(engine==Engine::MoshiNative){
                    stts::TtsPcm unused;ok=synth(s,engine,voice,chunks[i].text,g,ttl,opts,unused,&buffer);
                }else{
                    auto* data=obs_data_create_from_json(opts.c_str());
                    if(data){
                        auto* spans=obs_data_array_create();
                        for(auto span:chunks[i].spans){auto* item=obs_data_create();obs_data_set_int(item,"start",span.first);obs_data_set_int(item,"end",span.second);obs_data_array_push_back(spans,item);obs_data_release(item);}
                        obs_data_set_array(data,"phrase_spans",spans);obs_data_array_release(spans);
                        std::string request=obs_data_get_json(data);obs_data_release(data);
                        stts::TtsPcm unused;ok=synth(s,engine,voice,chunks[i].text,g,ttl,request,unused,&buffer);
                    }
                }
            }catch(...){ok=false;}
            {
                std::lock_guard lock(buffer.mutex);
                buffer.success=ok&&!buffer.bytes.empty()&&buffer.bytes.size()%2==0;
                buffer.done=true;ok=buffer.success;
            }
            buffer.cv.notify_all();if(!ok)return;
        }
    });
    struct Join {std::array<StreamBuffer,2>& slots;std::atomic<bool>& stop;std::condition_variable& ready;std::thread& t;~Join(){stop.store(true);for(auto& b:slots){b.stop.store(true);b.cv.notify_all();}ready.notify_all();if(t.joinable())t.join();}} join{slots,stop,ready,producer};
    const auto requested=std::chrono::steady_clock::now();
    {
        auto& buffer=slots[0];std::unique_lock lock(buffer.mutex);
        while(!buffer.done&&buffer.bytes.size()<prebuffer(buffer)&&s.current(g))buffer.cv.wait_for(lock,20ms);
        if(!s.current(g)||(buffer.done&&!buffer.success))return false;
    }
    speech_phase(s,g,SpeechPhase::Speaking);
    auto start=std::chrono::steady_clock::now();auto clock=os_gettime_ns();
    std::array<float,block> pcm{};
    for(size_t i=0;i<chunks.size();++i){
        auto& buffer=slots[i%slots.size()];size_t offset=0;bool audible=false,rebuffered=false;
        if(i){
            // A delayed next phrase is recoverable at a linguistic boundary.
            // Never replay samples or invent PCM. Paired worker recycling may
            // require a longer, bounded cold-start wait. Resume with a shifted clock
            // after the bounded wait, keeping the normal ready path gap-free.
            std::unique_lock lock(buffer.mutex);
            if(buffer.done&&!buffer.success)return false;
            if(!buffer.done&&buffer.bytes.size()<(paired?prebuffer(buffer):block*2)){
                const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(stts::speech_boundary_wait_ms(paired));
                if(paired)speech_phase(s,g,SpeechPhase::Generating);
                while(!buffer.done&&buffer.bytes.size()<prebuffer(buffer)&&s.current(g)&&std::chrono::steady_clock::now()<deadline)
                    buffer.cv.wait_until(lock,std::min(deadline,std::chrono::steady_clock::now()+20ms));
                if(!s.current(g)||(buffer.done&&!buffer.success))return false;
                if(!buffer.done&&buffer.bytes.size()<prebuffer(buffer)){++s.stream_underruns;return false;}
                const auto boundary=start+std::chrono::nanoseconds(uint64_t(frames)*1000000000ULL/rate);
                const auto pause=std::max(std::chrono::nanoseconds::zero(),std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-boundary));
                start+=pause;clock+=uint64_t(pause.count());rebuffered=true;
                if(paired)speech_phase(s,g,SpeechPhase::Speaking);
                blog(LOG_INFO,"[Sound/TTS] %s_BOUNDARY_REBUFFER ms=%lld",engine==Engine::MoshiNative?"SOUND_MOSHI":"SOUND_ZONOS3",(long long)std::chrono::duration_cast<std::chrono::milliseconds>(pause).count());
            }
        }
        for(;;){
            const auto elapsed=std::chrono::nanoseconds(uint64_t(frames+offset/2)*1000000000ULL/rate);
            {
                std::unique_lock lock(s.mutex);
                s.cv.wait_until(lock,start+elapsed,[&]{return !s.current(g);});
            }
            if(!s.current(g)||std::chrono::steady_clock::now()>start+elapsed+250ms)return false;
            size_t count=0;
            {
                std::lock_guard lock(buffer.mutex);
                if(buffer.done&&!buffer.success)return false;
                auto available=(buffer.bytes.size()-offset)/2;
                if(!available&&buffer.done)break;
                if(available<block&&!buffer.done){++s.stream_underruns;return false;}
                count=std::min(block,available);
                if(engine==Engine::MoshiNative&&!offset&&!buffer.done&&count)
                    blog(LOG_INFO,"[Sound/TTS] SOUND_MOSHI_STREAM_EARLY chunk=%zu",i+1);
                for(size_t j=0;j<count;++j){
                    auto v=stts::wav_u16(buffer.bytes.data()+offset+2*j);
                    pcm[j]=float(int32_t(v)-(v>=32768?65536:0))/32768.f;audible|=v!=0;
                }
            }
            if(!s.current(g))return false;
            obs_source_audio audio{};audio.data[0]=reinterpret_cast<const uint8_t*>(pcm.data());
            audio.frames=uint32_t(count);audio.format=AUDIO_FORMAT_FLOAT_PLANAR;audio.speakers=SPEAKERS_MONO;
            audio.samples_per_sec=rate;audio.timestamp=clock+uint64_t(elapsed.count());
            obs_source_output_audio(s.context,&audio);offset+=count*2;
        }
        if(!audible||!offset||!s.current(g))return false;
        frames+=offset/2;++played;++s.stream_completed;s.stream_frames+=offset/2;s.stream_steered_spans+=chunks[i].spans.size();
        if(i){if(rebuffered)++s.stream_rebuffered;else ++s.stream_boundaries;}
        blog(LOG_INFO,"[Sound/TTS] %s_STREAM frames=%zu prebuffer_ms=%lld chunk=%zu",engine==Engine::MoshiNative?"SOUND_MOSHI":"SOUND_ZONOS3",offset/2,(long long)(i?0:std::chrono::duration_cast<std::chrono::milliseconds>(start-requested).count()),i+1);
        {
            std::lock_guard lock(buffer.mutex);buffer.bytes.clear();buffer.done=false;buffer.success=false;buffer.first_pcm={};
        }
        {std::lock_guard lock(gate);++consumed;}ready.notify_one();
    }
    return s.current(g);
}

void run(State* s){
    while(!s->stopping.load()){
        std::string text,voice,options_json;uint64_t g,ticket=0;Engine engine;int ttl;bool moshi_streaming;
        {
            std::unique_lock<std::mutex> lock(s->mutex);
            s->cv.wait(lock,[&]{return s->stopping.load()||(s->active.load()&&s->enabled.load()&&(!s->pending.empty()||!s->relay_queue.empty()));});
            if(s->stopping.load())break;
            if(!s->pending.empty()){text=std::move(s->pending);s->pending.clear();}
            else{text=std::move(s->relay_queue.front().text);ticket=s->relay_queue.front().ticket;s->relay_queue.pop_front();}
            s->active_ticket=ticket;s->receipts.set(ticket,"running");
            voice=s->config.voice;engine=s->config.selected;ttl=s->config.ttl;options_json=s->config.synthesis_options;moshi_streaming=s->config.moshi_streaming;g=s->generation.load();
            s->worker_busy=true;s->phase=SpeechPhase::Generating;s->phase_generation=g;
        }
        try {
            if(engine==Engine::Bark)text=stts::normalize_bark_text(text);
            auto chunks=engine==Engine::SpectralVocal?std::vector<std::string>{text}:stts::split_speech(text,engine==Engine::TikTok?stts::TikTokChunkBytes:(engine==Engine::ChatterboxNative||engine==Engine::SanoTTS||extra_engine(engine))?size_t(128):(engine==Engine::CodecCpp||engine==Engine::Zonos3||engine==Engine::Bark||engine==Engine::MoshiNative)?size_t(160):engine==Engine::Spectral?size_t(96):stts::MaxChunkBytes);
            bool ok=!chunks.empty();
            size_t played=0,total_frames=0;
            if(engine==Engine::Zonos3){
                auto* data=obs_data_create_from_json(options_json.c_str());
                if(!data)ok=false;
                else{
                    const std::string phrase=strcmp(obs_data_get_string(data,"phrase_style"),"none")?obs_data_get_string(data,"phrase"):"";
                    obs_data_erase(data,"phrase");std::string request=obs_data_get_json(data);obs_data_release(data);
                    auto annotated=stts::split_zonos_phrase(text,phrase,160);
                    annotated.erase(std::remove_if(annotated.begin(),annotated.end(),[](const auto& c){return !stts::has_speech(c.text);}),annotated.end());
                    ok=!annotated.empty()&&stream_play(*s,engine,voice,annotated,g,ttl,request,played,total_frames);
                }
            }else if(engine==Engine::MoshiNative&&moshi_streaming){
                std::vector<stts::PhraseChunk> parts;
                for(const auto& chunk:chunks)if(stts::has_speech(chunk))parts.push_back({chunk,{}});
                ok=!parts.empty()&&stream_play<24000>(*s,engine,voice,parts,g,ttl,options_json,played,total_frames);
            }else if(engine==Engine::Edge||engine==Engine::TikTok){
                ok=play_cloud_chunks(*s,engine,voice,chunks,g,ttl,options_json,played,total_frames);
            }else for(const auto& chunk:chunks){
                if(!s->current(g)){ok=false;break;}
                if(!stts::has_speech(chunk))continue;
                size_t frames=0;uint32_t rate=44100;
                stts::TtsPcm pcm;
                speech_phase(*s,g,SpeechPhase::Generating);
                if(!synth(*s,engine,voice,chunk,g,ttl,options_json,pcm)||!play(*s,pcm,g)){ok=false;break;}
                frames=pcm.samples.size();rate=pcm.rate;
                ++played;total_frames+=frames;
                blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_CLOCKED_20261118_T721 backend=%s rate=%u frames=%zu",model(engine),rate,frames);
            }
            std::lock_guard lock(s->mutex);
            if(ok&&played&&s->current(g)){
                s->receipts.set(ticket,"audio_submitted",true);
                s->phase=SpeechPhase::Idle;s->worker_busy=false;++s->completed;
                blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_LONG_TEXT_20261118_L673 backend=%s bytes=%zu chunks=%zu frames=%zu",
                     model(engine),text.size(),played,total_frames);
            } else if(s->current(g)){
                s->receipts.set(ticket,"failed",true);s->phase=SpeechPhase::Failed;s->worker_busy=false;++s->failed;
                blog(LOG_WARNING,"[Sound/TTS] %s failed after %zu chunks; remaining text not spoken",model(engine),played);
            }
        }catch(...){std::lock_guard lock(s->mutex);if(s->current(g)){s->receipts.set(ticket,"failed",true);s->phase=SpeechPhase::Failed;s->worker_busy=false;++s->failed;}}
        {std::lock_guard lock(s->mutex);s->receipts.set(ticket,"cancelled",true);s->active_ticket=0;s->worker_busy=false;}
    }
}
size_t discard_reply(char*,size_t size,size_t count,void*){return size*count;}
bool lease_request(State& s,Engine engine,bool acquire,int ttl,const std::string& socket){
    if(socket.empty())return false;
    auto* args=obs_data_create();
    obs_data_set_string(args,"model",model(engine));
    obs_data_set_string(args,"client",s.lease_id.c_str());
    obs_data_set_string(args,"action",acquire?"acquire":"release");
    obs_data_set_int(args,"ttl",ttl);
    std::string json=obs_data_get_json(args);obs_data_release(args);
    auto* curl=curl_easy_init();if(!curl)return false;
    auto* headers=curl_slist_append(nullptr,"Content-Type: application/json");
    curl_easy_setopt(curl,CURLOPT_URL,"http://localhost/v1/models/lease");
    curl_easy_setopt(curl,CURLOPT_UNIX_SOCKET_PATH,socket.c_str());
    curl_easy_setopt(curl,CURLOPT_PROXY,"");
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,400L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,1200L);
    curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
    curl_easy_setopt(curl,CURLOPT_POSTFIELDS,json.c_str());
    curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,long(json.size()));
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,discard_reply);
    const auto result=curl_easy_perform(curl);
    long status=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);
    curl_slist_free_all(headers);curl_easy_cleanup(curl);
    return result==CURLE_OK&&status==200;
}
Engine wanted_model(const State& s){
    if(engine_unavailable(s.config.selected))return Engine::Invalid;
    if(!s.stopping&&spectral_engine(s.config.selected)&&!s.config.reader_assets.empty())return s.config.selected;
    // A configured Scylla source is also a Voice Explorer target, even when
    // it is not on the program mix. The worker loads models on first request.
    if(!s.stopping&&s.config.selected==Engine::Scylla&&!s.config.reader_assets.empty())return Engine::Scylla;
    return !s.stopping.load()&&s.active.load()&&s.enabled.load()&&local_model(s.config.selected)&&!spectral_engine(s.config.selected)&&s.config.selected!=Engine::Scylla&&(s.config.selected!=Engine::Bark||!s.config.reader_assets.empty())?s.config.selected:Engine::Invalid;
}
void maintain_leases(State* s){
    constexpr Engine local[]={Engine::Kokoro,Engine::KokoroNative,Engine::MoshiNative,Engine::SanoTTS,Engine::Kitten2,Engine::Moss,Engine::Piper,Engine::Chatterbox,Engine::ChatterboxNative,Engine::CodecCpp,Engine::Zonos3};
    bool touched[sizeof(local)/sizeof(local[0])]={};
    std::string root;
    Engine service=Engine::Invalid;
    bool previous_pair=false;
    ScyllaRoute previous_scylla;
    std::shared_ptr<ReaderSession> reader;
    auto socket_for=[&](Engine e){
        if(previous_pair&&root.empty())return std::string{};
        if(managed_reader_engine(e)&&!root.empty())return reader?reader->child.path():std::string{};
        return local_socket(e);
    };
    while(true){
        Engine desired;int ttl;bool stopping,paired;std::string assets;ScyllaRoute scylla;
        {
            std::lock_guard lock(s->mutex);
            desired=wanted_model(*s);ttl=s->config.ttl;stopping=s->stopping.load();assets=s->config.reader_assets;scylla=s->config.scylla;paired=desired==Engine::MoshiNative&&s->config.moshi_paired;
        }
        const Engine next_service=desired==Engine::Bark?Engine::Bark:desired==Engine::Scylla?Engine::Scylla:spectral_engine(desired)?Engine::Spectral:desired==Engine::Chatterbox?Engine::Chatterbox:Engine::Kokoro;
        if(root!=assets||previous_pair!=paired||(desired!=Engine::Invalid&&(service!=next_service||
            (next_service==Engine::Scylla&&previous_scylla!=scylla)))||
            ((service==Engine::Scylla||service==Engine::Spectral)&&desired==Engine::Invalid)){
            // Release leases on the exact previous worker before changing routes.
            for(size_t i=0;i<sizeof(local)/sizeof(local[0]);++i)if(touched[i]){
                lease_request(*s,local[i],false,0,socket_for(local[i]));touched[i]=false;
            }
            reader.reset();s->reader_pid=0;root=assets;service=next_service;previous_scylla=scylla;previous_pair=paired;
        }
        for(size_t i=0;i<sizeof(local)/sizeof(local[0]);++i)
            if(local[i]!=desired&&touched[i]&&lease_request(*s,local[i],false,0,socket_for(local[i])))touched[i]=false;
        if(stopping)break;
        if(reader&&!reader->alive()){
            // No leases survive the death of their owning process.
            reader.reset();s->reader_pid=0;
            for(auto& lease:touched)lease=false;
        }
        if(managed_reader_engine(desired)&&!root.empty()&&!reader){
            reader=desired==Engine::Scylla?acquire_scylla(scylla):acquire_reader(root,desired,paired);
            if(reader)s->reader_pid=reader->pid();
        }
        for(size_t i=0;i<sizeof(local)/sizeof(local[0]);++i)if(local[i]==desired){
            const auto socket=socket_for(local[i]);
            if(!socket.empty()){
                touched[i]=true;
                lease_request(*s,local[i],true,ttl,socket);
            }
        }
        std::unique_lock lock(s->mutex);
        s->cv.wait_for(lock,2s,[&]{return s->stopping.load()||wanted_model(*s)!=desired||s->config.ttl!=ttl||s->config.reader_assets!=assets||s->config.scylla!=scylla||(wanted_model(*s)==Engine::MoshiNative&&s->config.moshi_paired)!=paired;});
    }
    s->reader_pid=0;
}

bool text_source(obs_source_t* source){
    const char* id=obs_source_get_unversioned_id(source);
    return id&&(!strcmp(id,"text_ft2_source")||!strcmp(id,"text_gdiplus"));
}
void relay_monitor(State& s,const std::string& key,uint64_t g){
    auto result=sound_signals::read_transcript(key,true,true);
    std::lock_guard lock(s.mutex);
    if(!s.current(g)||!s.config.stt||s.config.stt_source!=key)return;
    if(!result.connected){
        if(s.relay_bound){++s.generation;s.retire_tickets();s.pending.clear();s.cv.notify_all();}
        s.relay_bound=false;return;
    }
    // Baseline the current sequence at attachment/activation. Never read
    // a caption which existed before the link became live. Identical
    // phrases with different event sequences are intentional new speech.
    if(!s.relay_bound||result.sequence<s.relay_sequence){
        s.relay_bound=true;s.relay_sequence=result.sequence;return;
    }
    if(result.sequence==s.relay_sequence)return;
    s.relay_sequence=result.sequence;
    if(!result.available||engine_unavailable(s.config.selected)||!stts::valid_speech_text(result.text))return;
    if(!local_model(s.config.selected)&&!s.config.stt_allow_cloud)return;
    if(s.relay_queue.size()>=8){
        blog(LOG_WARNING,"[Sound/STTTS] Speech queue full; newest phrase dropped");return;
    }
    s.relay_queue.push_back({std::move(result.text),0});s.cv.notify_all();
}
// The partial is only a cancellation event. Never enqueue its text,
// grant cloud permission, or infer acoustic echo cancellation.
void barge_monitor(State& s,const std::string& key,uint64_t g){
    auto result=sound_signals::read_transcript(key,false,true);
    std::lock_guard lock(s.mutex);
    if(!s.current(g)||!s.config.plugin_input||!s.config.stt_barge_in||
       !local_model(s.config.selected)||s.config.stt_source!=key)return;
    const bool event=s.barge.observe(result.connected&&result.status=="ready",
        result.sequence,result.revision,result.available&&!result.final&&stts::valid_speech_text(result.text));
    if(!event)return;
    const bool busy=s.worker_busy&&s.phase_generation==g;
    if(!busy&&s.relay_queue.empty())return;
    ++s.generation;s.pending.clear();s.retire_tickets();++s.barge_interrupts;
    s.cv.notify_all();
}
void monitor(void* ptr,float){
    auto& s=*static_cast<State*>(ptr);
    if(!s.active.load()||!s.enabled.load())return;
    std::string uuid;uint64_t g;bool relay=false,barge=false;
    {
        std::lock_guard lock(s.mutex);
        barge=s.config.plugin_input&&s.config.stt_barge_in&&local_model(s.config.selected);
        if(s.config.plugin_input&&!barge)return;
        relay=s.config.stt;
        if(relay||barge){if(s.config.stt_source.empty())return;uuid=s.config.stt_source;}
        else{if(!s.config.monitor||s.config.uuid.empty())return;uuid=s.config.uuid;}
        g=s.generation.load();
        const auto now=std::chrono::steady_clock::now();
        if(now<s.next_poll)return;
        s.next_poll=now+100ms;
    }
    if(barge){barge_monitor(s,uuid,g);return;}
    if(relay){relay_monitor(s,uuid,g);return;}
    auto* source=obs_get_source_by_uuid(uuid.c_str());
    std::string text;
    if(source){
        if(text_source(source)&&obs_source_enabled(source)){
            auto* settings=obs_source_get_settings(source);
            // File mode is deliberately excluded; don't read the file on video thread.
            if(!obs_data_get_bool(settings,"read_from_file")&&!obs_data_get_bool(settings,"from_file"))
                text=obs_data_get_string(settings,"text");
            obs_data_release(settings);
        }
        obs_source_release(source);
    }
    std::lock_guard lock(s.mutex);
    if(!s.current(g)||s.config.uuid!=uuid)return;
    const auto now=std::chrono::steady_clock::now();
    if(text!=s.observed){s.observed=std::move(text);s.changed=now;return;}
    if(s.observed!=s.spoken&&now-s.changed>=450ms){
        s.spoken=s.observed;
        if(stts::valid_speech_text(s.observed)){
            s.pending=s.observed;s.cv.notify_all();
        }else if(stts::has_speech(s.observed)){
            blog(LOG_WARNING,"[Sound/TTS] Monitored text rejected: invalid UTF-8 or over %zu bytes",stts::MaxSpeechBytes);
        }
    }
}
void update(void* ptr,obs_data_t* settings){
    auto& s=*static_cast<State*>(ptr);
    Config next{"",obs_data_get_string(settings,"text_source"),
        obs_data_get_string(settings,"text"),obs_data_get_bool(settings,"monitor_text")};
    next.stt=!strcmp(obs_data_get_string(settings,"speech_input"),"stt");
    next.plugin_input=!strcmp(obs_data_get_string(settings,"speech_input"),"plugin");
    next.stt_barge_in=next.plugin_input&&obs_data_get_bool(settings,"stt_barge_in");
    next.stt_source=obs_data_get_string(settings,"stt_source");
    next.stt_allow_cloud=obs_data_get_bool(settings,"stt_allow_cloud");
    next.ttl=retention_ttl(settings);
    next.selected=parse_engine(obs_data_get_string(settings,"backend"));
    next.voice=obs_data_get_string(settings,voice_key(next.selected));
    next.synthesis_options=selected_options(settings,next.selected);
    next.moshi_paired=next.selected==Engine::MoshiNative&&obs_data_get_bool(settings,"moshi_paired");
    next.moshi_streaming=next.selected==Engine::MoshiNative&&obs_data_get_bool(settings,"moshi_streaming");
    next.reader_assets=obs_data_get_string(settings,"reader_assets");
    next.scylla={next.reader_assets,obs_data_get_string(settings,"scylla_generation"),
        obs_data_get_string(settings,"scylla_design_directory"),obs_data_get_string(settings,"scylla_preview_directory")};
    std::lock_guard lock(s.mutex);
    if(next.scylla!=s.config.scylla||next.reader_assets!=s.config.reader_assets||next.synthesis_options!=s.config.synthesis_options||next.moshi_streaming!=s.config.moshi_streaming||next.moshi_paired!=s.config.moshi_paired||next.selected!=s.config.selected||next.voice!=s.config.voice||next.uuid!=s.config.uuid||next.monitor!=s.config.monitor||
       next.stt!=s.config.stt||next.plugin_input!=s.config.plugin_input||next.stt_source!=s.config.stt_source||next.stt_allow_cloud!=s.config.stt_allow_cloud||next.stt_barge_in!=s.config.stt_barge_in){
        ++s.generation;s.pending.clear();s.retire_tickets();s.barge.reset();
        if(next.stt!=s.config.stt||next.stt_source!=s.config.stt_source)s.relay_bound=false;
        if((next.selected==s.config.selected&&next.voice!=s.config.voice)||next.uuid!=s.config.uuid||next.monitor!=s.config.monitor){
            s.observed.clear();s.spoken.clear();s.changed={};
        }
    }
    s.config=std::move(next);s.cv.notify_all();
}
void activate(void* ptr){
    auto& s=*static_cast<State*>(ptr);std::lock_guard lock(s.mutex);
    s.enabled=obs_source_enabled(s.context);
    s.active=true;s.relay_bound=false;s.barge.reset();s.retire_tickets();s.observed.clear();s.spoken.clear();s.changed={};s.cv.notify_all();
}
void deactivate(void* ptr){
    auto& s=*static_cast<State*>(ptr);std::lock_guard lock(s.mutex);
    s.active=false;++s.generation;s.pending.clear();s.retire_tickets();s.relay_bound=false;s.barge.reset();s.cv.notify_all();
}
void enabled_changed(void* ptr,calldata_t* call){
    auto& s=*static_cast<State*>(ptr);
    std::lock_guard lock(s.mutex);
    s.enabled=calldata_bool(call,"enabled");
    ++s.generation;s.pending.clear();s.retire_tickets();s.relay_bound=false;s.barge.reset();
    s.observed.clear();s.spoken.clear();s.changed={};s.cv.notify_all();
}
void destroy(void* ptr){
    auto* s=static_cast<State*>(ptr);
    signal_handler_disconnect(obs_source_get_signal_handler(s->context),"enable",enabled_changed,s);
    {
        std::lock_guard lock(s->mutex);
        s->stopping=true;++s->generation;s->retire_tickets();s->cv.notify_all();
    }
    if(s->worker.joinable())s->worker.join();
    if(s->lease_worker.joinable())s->lease_worker.join();
    delete s;
}
bool speak(obs_properties_t*,obs_property_t*,void* ptr){
    auto* s=static_cast<State*>(ptr);if(!s)return false;
    auto* settings=obs_source_get_settings(s->context);
    std::string text=obs_data_get_string(settings,"text");obs_data_release(settings);
    std::lock_guard lock(s->mutex);
    if(s->config.stt||s->config.plugin_input||engine_unavailable(s->config.selected)||
       (has_packaged_reader&&local_model(s->config.selected)&&s->config.reader_assets.empty()))return false;
    if(!s->active.load()||!s->enabled.load()){
        blog(LOG_WARNING,"[Sound/TTS] Speak requires an active, enabled source");return false;
    }
    if(!stts::valid_speech_text(text)){
        blog(LOG_WARNING,"[Sound/TTS] Speak rejected: enter nonempty UTF-8 text up to %zu bytes (received %zu)",stts::MaxSpeechBytes,text.size());
        return false;
    }
    s->pending=std::move(text);s->cv.notify_all();return false;
}
bool stop_speech(State& s){
    std::lock_guard lock(s.mutex);
    if(s.stopping)return false;
    ++s.generation;s.pending.clear();s.retire_tickets();s.cv.notify_all();return true;
}
bool stop(obs_properties_t*,obs_property_t*,void* ptr){
    if(ptr)stop_speech(*static_cast<State*>(ptr));
    return false;
}
bool audition_locked(State& s){
    // Explicit sample on the normal audio output, not private monitoring.
    // Never inject test speech into an automatic input or a cloud engine.
    if(s.stopping||!s.active||!s.enabled||s.config.stt||s.config.plugin_input||engine_unavailable(s.config.selected)||
       (has_packaged_reader&&local_model(s.config.selected)&&s.config.reader_assets.empty())||
       (s.config.monitor&&!s.config.uuid.empty())||!local_model(s.config.selected)||
       !known_voice(s.config.selected,s.config.voice)||s.worker_busy||!s.pending.empty()||!s.relay_queue.empty())return false;
    s.pending="Hello. This is a short sample of my voice.";s.cv.notify_all();return true;
}
std::string speech_status_label(State* s){
    if(!s)return "Speech status: not attached";
    std::lock_guard lock(s->mutex);
    if(s->config.selected==Engine::Invalid)
        return "Speech setup: select an available backend.";
    if(extra_engine(s->config.selected)&&!has_extra_tts)
        return "Speech setup: install the optional qualified Kitten / MOSS local runtime pack.";
    if(engine_unavailable(s->config.selected))
        return "Speech setup: install Sound with the packaged reader runtime.";
    if(has_packaged_reader&&local_model(s->config.selected)&&s->config.reader_assets.empty())
        return "Speech setup: select the Local model directory containing your selected voice.";
    const std::string state=speech_activity_locked(*s);
    if(state=="inactive")return "Speech status: source inactive or disabled";
    if(state=="queued")return "Speech status: queued";
    if(state=="generating")return "Speech status: preparing audio (may be loading model)";
    if(state=="speaking")return "Speech status: speaking";
    if(state=="stopping")return "Speech status: stopping";
    if(state=="waiting")return "Speech status: waiting for input";
    if(state=="failed")return "Speech status: last request failed — check selected voice, model, reader and OBS log";
    return "Speech status: ready for text";
}
bool refresh_status(obs_properties_t* p,obs_property_t*,void* ptr){
    if(auto* f=obs_properties_get(p,"speech_status"))obs_property_set_description(f,speech_status_label(static_cast<State*>(ptr)).c_str());
    return true;
}
bool audition(obs_properties_t* p,obs_property_t* prop,void* ptr){
    auto* s=static_cast<State*>(ptr);if(!s)return false;
    {std::lock_guard lock(s->mutex);if(!audition_locked(*s)){
        if(auto* f=obs_properties_get(p,"speech_status"))obs_property_set_description(f,
            has_packaged_reader&&local_model(s->config.selected)&&s->config.reader_assets.empty()?
            "Voice setup: select the Local model directory containing the selected voice.":
            "Voice test requires an idle, active local source with manual input");
        return true;
    }}
    return refresh_status(p,prop,ptr);
}
// Local automation may use the committed manual phrase, but must never
// initiate a cloud request or replay text from a relay without its consent.
void discover_actions(void*,calldata_t* call){
    calldata_set_string(call,"json",
        R"([{"id":"speak","label":"Speak configured local phrase"},{"id":"audition","label":"Test local voice on source output"},{"id":"stop","label":"Stop speech"}])");
}
void invoke_action(void* ptr,calldata_t* call){
    auto& s=*static_cast<State*>(ptr);
    calldata_set_bool(call,"accepted",false);
    const char* id=calldata_string(call,"id");
    if(!id||obs_source_removed(s.context))return;
    if(!strcmp(id,"stop")){calldata_set_bool(call,"accepted",stop_speech(s));return;}
    if(!strcmp(id,"audition")){std::lock_guard lock(s.mutex);calldata_set_bool(call,"accepted",audition_locked(s));return;}
    if(strcmp(id,"speak"))return;
    std::lock_guard lock(s.mutex);
    if(s.stopping||!s.active||!s.enabled||s.config.stt||s.config.plugin_input||engine_unavailable(s.config.selected)||
       !local_model(s.config.selected)||!known_voice(s.config.selected,s.config.voice)||
       !s.pending.empty()||!stts::valid_speech_text(s.config.text))return;
    try{
        s.pending=s.config.text;
        s.cv.notify_all();
        calldata_set_bool(call,"accepted",true);
    }catch(...){return;}
}
bool list_texts(void* ptr,obs_source_t* source){
    if(text_source(source)){
        auto* p=static_cast<obs_property_t*>(ptr);
        obs_property_list_add_string(p,obs_source_get_name(source),obs_source_get_uuid(source));
    }
    return true;
}
void speech_input_visibility(obs_properties_t* p,obs_data_t* d){
    const std::string mode=obs_data_get_string(d,"speech_input");
    const bool relay=mode=="stt",plugin=mode=="plugin",manual=!relay&&!plugin;
    const auto engine=parse_engine(obs_data_get_string(d,"backend"));
    for(auto key:{"text_source","text","speak"})
        if(auto* field=obs_properties_get(p,key))obs_property_set_visible(field,manual);
    if(auto* field=obs_properties_get(p,"audition"))obs_property_set_visible(field,manual&&local_model(engine)&&!(obs_data_get_bool(d,"monitor_text")&&*obs_data_get_string(d,"text_source")));
    if(auto* field=obs_properties_get(p,"monitor_text"))obs_property_set_visible(field,manual&&*obs_data_get_string(d,"text_source"));
    const bool barge=plugin&&local_model(engine);
    if(auto* field=obs_properties_get(p,"stt_barge_in"))obs_property_set_visible(field,barge);
    if(auto* field=obs_properties_get(p,"stt_barge_note"))obs_property_set_visible(field,barge&&obs_data_get_bool(d,"stt_barge_in"));
    if(auto* field=obs_properties_get(p,"stt_source"))obs_property_set_visible(field,relay||(barge&&obs_data_get_bool(d,"stt_barge_in")));
    if(auto* field=obs_properties_get(p,"stt_allow_cloud"))obs_property_set_visible(field,(relay||plugin)&&(engine==Engine::Edge||engine==Engine::TikTok));
    if(auto* field=obs_properties_get(p,"stt_note"))obs_property_set_visible(field,relay);
    if(auto* field=obs_properties_get(p,"plugin_note"))obs_property_set_visible(field,plugin);
}
bool speech_input_changed(obs_properties_t* p,obs_property_t*,obs_data_t* d){
    speech_input_visibility(p,d);return true;
}
void add_voices(obs_properties_t* p,Engine e,const char* key){
    auto* voice=obs_properties_add_list(p,key,"Voice",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    if(e==Engine::Kokoro||e==Engine::KokoroNative){for(auto v:stts::KokoroVoices)obs_property_list_add_string(voice,v.label,v.id);}
    else if(e==Engine::Kitten2){for(auto v:stts::KittenVoices)obs_property_list_add_string(voice,v.label,v.id);}
    else if(e==Engine::Moss){for(auto v:stts::MossVoices)obs_property_list_add_string(voice,v.label,v.id);}
    else if(e==Engine::SanoTTS){for(auto v:stts::SanoVoices)obs_property_list_add_string(voice,v.label,v.id);}
    else if(e==Engine::MoshiNative)obs_property_list_add_string(voice,"Qualified Expresso voice","default");
    else if(e==Engine::Bark){obs_property_list_add_string(voice,"Unconditioned expressive voice","default");obs_property_list_add_string(voice,"English speaker 0 (history preset)","en_speaker_0");obs_property_list_add_string(voice,"English speaker 1 (history preset)","en_speaker_1");}
    else if(e==Engine::Zonos3){for(auto v:stts::Zonos3Voices)obs_property_list_add_string(voice,v.label,v.id);}
    else if(e==Engine::Scylla){for(auto v:stts::ScyllaVoices)obs_property_list_add_string(voice,v.label,v.id);}
    else if(e==Engine::Spectral||e==Engine::SpectralVocal){
        obs_property_list_add_string(voice,"Default private bank (Dandy by default)","default");
        obs_property_list_add_string(voice,"Gotrax (optional private bank)","gotrax");
    }
    else if(e==Engine::TikTok){for(auto v:stts::TikTokVoices)obs_property_list_add_string(voice,v.label,v.id);}
    else if(e==Engine::Edge){for(auto v:stts::EdgeVoices)obs_property_list_add_string(voice,v.label,v.id);}
    else obs_property_list_add_string(voice,e==Engine::Piper?"Amy (English US)":e==Engine::ChatterboxNative?"Embedded Turbo voice":e==Engine::CodecCpp?"Soprano built-in voice":e==Engine::Spectral?"Configured private voice bank":"Cached Nano built-in voice",default_voice(e));
}
void show_backend(obs_properties_t* p,Engine selected){
    for(auto e:backends)obs_property_set_visible(obs_properties_get(p,voice_key(e)),e==selected);
    if(auto* field=obs_properties_get(p,"reader_assets"))obs_property_set_visible(field,managed_reader_engine(selected));
    for(auto key:{"scylla_design_directory","scylla_preview_directory"})
        if(auto* field=obs_properties_get(p,key))obs_property_set_visible(field,selected==Engine::Scylla);
    obs_property_set_visible(obs_properties_get(p,"cloud_note"),selected==Engine::TikTok||selected==Engine::Edge);
}
void retention_visibility(obs_properties_t* p,Engine e,int mode){
    if(auto* field=obs_properties_get(p,"retention_mode"))obs_property_set_visible(field,local_model(e)&&e!=Engine::Spectral&&e!=Engine::Scylla&&e!=Engine::Bark&&e!=Engine::Kitten2);
    if(auto* field=obs_properties_get(p,"retention_ttl"))obs_property_set_visible(field,local_model(e)&&e!=Engine::Spectral&&e!=Engine::Scylla&&e!=Engine::Bark&&e!=Engine::Kitten2&&mode==1);
}
bool backend_changed(obs_properties_t* p,obs_property_t*,obs_data_t* settings){
    const auto e=parse_engine(obs_data_get_string(settings,"backend"));
    show_backend(p,e);
    speech_input_visibility(p,settings);
    option_visibility(p,e,settings);
    if(e==Engine::Scylla)refresh_scylla_catalog(p,settings);
    retention_visibility(p,e,int(obs_data_get_int(settings,"retention_mode")));
    return true;
}
obs_properties_t* props(void* ptr){
    auto* p=obs_properties_create();
    {
        auto* selector=obs_properties_add_list(p,"backend","Speech backend",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
        for(auto e:backends){
            auto index=obs_property_list_add_string(selector,engine_label(e),model(e));
            if(engine_unavailable(e))obs_property_list_item_disable(selector,index,true);
            add_voices(p,e,voice_key(e));
        }
        auto* assets=obs_properties_add_path(p,"reader_assets","Local model directory",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("tts","TTS").c_str());
        obs_property_set_long_description(assets,has_packaged_reader?
            "Choose the parent folder for your voice models (for Piper, piper/en_US-amy-low.onnx; for sanoTTS, sanotts/en-hfc-26k/; Kitten 2: kitten2/; MOSS: moss/). Sound starts the packaged reader for you.":
            "Choose the folder containing kokoro/, piper/, soprano/, native-kokoro/, native-turbo/, moshi/, chatterbox-nano/, zonos3/, bark/, spectral/ and/or scylla/v2 or scylla/v4/. Starts the packaged reader. Blank retains the existing external reader service.");
        auto* designs=obs_properties_add_path(p,"scylla_design_directory","Voice designs directory (optional)",OBS_PATH_DIRECTORY,nullptr,nullptr);
        obs_property_set_long_description(designs,"Blank uses the existing Sound scylla-designs configuration directory.");
        auto* scratch=obs_properties_add_path(p,"scylla_preview_directory","Preview scratch directory (optional)",OBS_PATH_DIRECTORY,nullptr,nullptr);
        obs_property_set_long_description(scratch,"Choose a writable local volume with room for temporary model graphs. Blank uses the private runtime directory.");
        auto* cloud=obs_properties_add_text(p,"cloud_note","Cloud: TikTok sends selected text directly to Ottsy (ottsy.weilbyte.dev), a third-party community proxy; Edge sends selected text to Microsoft online speech. No automatic fallback.",OBS_TEXT_INFO);
        (void)cloud;
        Engine selected=default_engine;
        if(ptr){
            auto& s=*static_cast<State*>(ptr);std::lock_guard lock(s.mutex);
            selected=s.config.selected;
        }
        if(selected==Engine::Invalid){
            auto* settings=ptr?obs_source_get_settings(static_cast<State*>(ptr)->context):nullptr;
            if(settings){
                auto index=obs_property_list_add_string(selector,"Saved backend (unavailable)",obs_data_get_string(settings,"backend"));
                obs_property_list_item_disable(selector,index,true);
                obs_data_release(settings);
            }
        }
        show_backend(p,selected);
        obs_property_set_modified_callback(selector,backend_changed);
    }
    auto* input=obs_properties_add_list(p,"speech_input","Speech input",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(input,"Type text / follow a text source","text");
    obs_property_list_add_string(input,"Transcribed speech (STT)","stt");
    obs_property_list_add_string(input,"Text from another plugin","plugin");
    obs_property_set_modified_callback(input,speech_input_changed);
    auto* stt=obs_properties_add_list(p,"stt_source","Transcription filter",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(stt,"None","");
    for(const auto& endpoint:sound_signals::discover()){
        if(endpoint.kind!=sound_signals::Kind::Transcript||!endpoint.relay_safe)continue;
        obs_property_list_add_string(stt,endpoint.label.c_str(),endpoint.channel.c_str());
    }
    auto* barge=obs_properties_add_bool(p,"stt_barge_in","Interrupt speech when new microphone recognition begins");
    obs_property_set_modified_callback(barge,speech_input_changed);
    obs_properties_add_text(p,"stt_barge_note","Local plugin input only. Select an isolated microphone STT filter. Fresh partials cancel current and queued replies; they are never spoken or submitted automatically. Use headphones; acoustic echo is not removed.",OBS_TEXT_INFO);
    obs_properties_add_text(p,"plugin_note","Receives text from connected native plugins (up to 8 waiting). Speech starts when an accepted message arrives.",OBS_TEXT_INFO);
    obs_properties_add_bool(p,"stt_allow_cloud","Allow this input to be sent to cloud TTS");
    obs_properties_add_text(p,"stt_note","Speaks finalized transcripts in order (up to 8 waiting). Use isolated microphone audio or headphones to avoid feedback.",OBS_TEXT_INFO);
    auto* list=obs_properties_add_list(p,"text_source","Follow an OBS text source (optional)",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_set_modified_callback(list,speech_input_changed);
    obs_property_set_long_description(list,"Choose a source and enable automatic speech below. The manual text and Speak button remain independent.");
    obs_property_list_add_string(list,"None","");
    obs_enum_sources(list_texts,list);
    if(ptr){
        auto& s=*static_cast<State*>(ptr);std::lock_guard lock(s.mutex);
        bool found=false;
        for(size_t i=0;i<obs_property_list_item_count(list);++i)
            found|=s.config.uuid==obs_property_list_item_string(list,i);
        if(!found){
            auto i=obs_property_list_add_string(list,"Saved text source (unavailable)",s.config.uuid.c_str());
            obs_property_list_item_disable(list,i,true);
        }
    }
    auto* monitor=obs_properties_add_bool(p,"monitor_text","Speak changed text automatically");
    obs_property_set_modified_callback(monitor,speech_input_changed);
    auto* manual=obs_properties_add_text(p,"text","Text to speak",OBS_TEXT_MULTILINE);
    obs_property_set_long_description(manual,"Up to 16 KiB of UTF-8 text, split automatically. Speak uses this field; following a text source uses its text instead.");
    obs_properties_add_button2(p,"speak","Speak",speak,ptr);
    obs_properties_add_button2(p,"stop","Stop speech",stop,ptr);
    auto* sample=obs_properties_add_button2(p,"audition","Test voice (on source output)",audition,ptr);
    obs_property_set_long_description(sample,"Plays a fixed short English sample using current local voice settings. Does not replace your text. Requires an idle active source with manual input. Can be heard in the normal source mix.");
    obs_properties_add_text(p,"speech_status",speech_status_label(static_cast<State*>(ptr)).c_str(),OBS_TEXT_INFO);
    obs_properties_add_button2(p,"refresh_status","Refresh speech status",refresh_status,ptr);
    if(ptr){
        auto& s=*static_cast<State*>(ptr);std::lock_guard lock(s.mutex);
        bool found=false;
        for(size_t i=0;i<obs_property_list_item_count(stt);++i)found|=s.config.stt_source==obs_property_list_item_string(stt,i);
        if(!found){auto i=obs_property_list_add_string(stt,"Saved transcription filter (unavailable)",s.config.stt_source.c_str());obs_property_list_item_disable(stt,i,true);}
    }
    {
        auto* settings=ptr?obs_source_get_settings(static_cast<State*>(ptr)->context):obs_data_create();
        speech_input_visibility(p,settings);obs_data_release(settings);
    }
    add_options(p);
    {
        auto* settings=ptr?obs_source_get_settings(static_cast<State*>(ptr)->context):obs_data_create();
        if(!ptr)option_defaults(settings);
        const auto selected=ptr?parse_engine(obs_data_get_string(settings,"backend")):default_engine;
        option_visibility(p,selected,settings);
        if(selected==Engine::Scylla)refresh_scylla_catalog(p,settings);
        obs_data_release(settings);
    }
    {
        auto* policy=obs_properties_add_list(p,"retention_mode","Local model retention",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
        obs_property_list_add_int(policy,"Unload when unused",0);
        obs_property_list_add_int(policy,"Idle timeout (TTL)",1);
        obs_property_list_add_int(policy,"Keep warm",2);
        auto* ttl=obs_properties_add_int(p,"retention_ttl","Idle TTL (seconds)",1,3600,1);
        obs_property_int_set_suffix(ttl," s");
        obs_property_set_long_description(policy,"Models load on first speech. Active enabled sources share a model; eviction begins after the last source releases it. Keep warm lasts until worker restart or this source releases with a different policy.");
        obs_property_set_modified_callback(policy,[](obs_properties_t* p,obs_property_t*,obs_data_t* d){
            const auto e=parse_engine(obs_data_get_string(d,"backend"));
            retention_visibility(p,e,int(obs_data_get_int(d,"retention_mode")));return true;
        });
        auto* settings=ptr?obs_source_get_settings(static_cast<State*>(ptr)->context):nullptr;
        const auto e=settings?parse_engine(obs_data_get_string(settings,"backend")):default_engine;
        retention_visibility(p,e,settings?int(obs_data_get_int(settings,"retention_mode")):0);
        if(settings)obs_data_release(settings);
    }

    auto* details=obs_properties_add_bool(p,"zonos3_details","Show detailed voice controls");
    obs_property_set_long_description(details,"Only changes what is shown. Saved voice shaping and generation values remain active when hidden.");
    obs_property_set_modified_callback(details,option_changed);
    auto* advanced=obs_properties_create();add_options(advanced,true);
    obs_properties_add_group(p,"zonos3_advanced","Voice shaping & generation",OBS_GROUP_NORMAL,advanced);
    {
        auto* settings=ptr?obs_source_get_settings(static_cast<State*>(ptr)->context):obs_data_create();
        if(!ptr)option_defaults(settings);
        option_visibility(p,ptr?parse_engine(obs_data_get_string(settings,"backend")):default_engine,settings);
        obs_data_release(settings);
    }

    obs_properties_add_text(p,"note",
        "Switch backends without recreating this source. Each backend remembers its voice. No automatic fallback.",
        OBS_TEXT_INFO);
    return p;
}
void defaults(obs_data_t* settings){
    obs_data_set_default_string(settings,"backend",model(default_engine));
    for(auto e:backends)obs_data_set_default_string(settings,voice_key(e),default_voice(e));
    option_defaults(settings);
    obs_data_set_default_bool(settings,"zonos3_details",false);
    obs_data_set_default_string(settings,"text","");
    obs_data_set_default_string(settings,"text_source","");
    obs_data_set_default_bool(settings,"monitor_text",false);
    obs_data_set_default_string(settings,"speech_input","text");
    obs_data_set_default_string(settings,"stt_source","");
    obs_data_set_default_bool(settings,"stt_allow_cloud",false);
    obs_data_set_default_bool(settings,"stt_barge_in",false);
    obs_data_set_default_int(settings,"retention_mode",0);
    obs_data_set_default_int(settings,"retention_ttl",30);
}
void stream_stats(void* p,calldata_t* call){
    auto& s=*static_cast<State*>(p);
    calldata_set_int(call,"completed",s.stream_completed.load());
    calldata_set_int(call,"frames",s.stream_frames.load());
    calldata_set_int(call,"underruns",s.stream_underruns.load());
    calldata_set_int(call,"prefetched_boundaries",s.stream_boundaries.load());
    calldata_set_int(call,"rebuffered_boundaries",s.stream_rebuffered.load());
    calldata_set_int(call,"steered_spans",s.stream_steered_spans.load());
}
void activity(void* p,calldata_t* call){
    auto& s=*static_cast<State*>(p);std::lock_guard lock(s.mutex);
    calldata_set_string(call,"state",speech_activity_locked(s));
}
void barge_status(void* p,calldata_t* call){
    auto& s=*static_cast<State*>(p);std::lock_guard lock(s.mutex);
    calldata_set_int(call,"interruptions",s.barge_interrupts);
}
void status(void* p,calldata_t* call){
    auto& s=*static_cast<State*>(p);
    calldata_set_int(call,"completed",s.completed.load());
    calldata_set_int(call,"failed",s.failed.load());
}
// Explicit opt-in destination. Callers own event deduplication; acceptance
// only means queued, not successful synthesis. No I/O on the calling thread.
void enqueue_signal_impl(void* ptr,calldata_t* call,bool local_only,bool ticketed=false){
    if(ticketed)calldata_set_int(call,"request",0);
    calldata_set_bool(call,"accepted",false);
    auto& s=*static_cast<State*>(ptr);
    const char* raw=calldata_string(call,"text");
    if(!raw||strnlen(raw,stts::MaxSpeechBytes+1)>stts::MaxSpeechBytes)return;
    std::string text(raw);
    if(!stts::valid_speech_text(text))return;
    std::lock_guard lock(s.mutex);
    if(!s.config.plugin_input||!s.active||!s.enabled||s.stopping||
       s.config.selected==Engine::Invalid||engine_unavailable(s.config.selected)||(!local_model(s.config.selected)&&(local_only||!s.config.stt_allow_cloud))||
       s.relay_queue.size()>=8||obs_source_removed(s.context)||!obs_source_enabled(s.context))return;
    if(ticketed&&s.next_ticket>=INT64_MAX)return;
    const auto ticket=ticketed?s.next_ticket+1:0;
    try{s.relay_queue.push_back({std::move(text),ticket});}catch(...){return;}
    if(ticket){s.next_ticket=ticket;s.receipts.admit(ticket);calldata_set_int(call,"request",ticket);}
    s.cv.notify_all();
    calldata_set_bool(call,"accepted",true);
}
void enqueue_signal(void* ptr,calldata_t* call){enqueue_signal_impl(ptr,call,false);}
void enqueue_local_signal(void* ptr,calldata_t* call){enqueue_signal_impl(ptr,call,true);}
void enqueue_local_ticket(void* ptr,calldata_t* call){enqueue_signal_impl(ptr,call,true,true);}
void request_status(void* ptr,calldata_t* call){
    auto& s=*static_cast<State*>(ptr);std::lock_guard lock(s.mutex);
    const auto id=calldata_int(call,"request");
    calldata_set_string(call,"state",id>0?s.receipts.get(static_cast<uint64_t>(id)):"unknown");
}
void local_route(void* ptr,calldata_t* call){
    auto& s=*static_cast<State*>(ptr);
    std::lock_guard lock(s.mutex);
    calldata_set_bool(call,"available",s.config.plugin_input&&s.active&&s.enabled&&!s.stopping&&
        local_model(s.config.selected)&&!engine_unavailable(s.config.selected)&&s.relay_queue.size()<8);
    calldata_set_string(call,"backend",model(s.config.selected));
}
void explorer_route(void* ptr,calldata_t* call){
    auto& s=*static_cast<State*>(ptr);
    calldata_set_int(call,"lease",0);calldata_set_string(call,"socket","");
    ScyllaRoute route;
    const char* generation=calldata_string(call,"generation");
    {
        std::lock_guard lock(s.mutex);
        if(s.stopping||s.config.selected!=Engine::Scylla||s.config.reader_assets.empty()||
           !generation||s.config.scylla.generation!=generation)return;
        route=s.config.scylla;
        const char* assets=calldata_string(call,"assets");
        const char* designs=calldata_string(call,"designs");
        const char* preview=calldata_string(call,"preview");
        if(!assets||!designs||!preview||route.assets!=assets||route.designs!=designs||route.preview!=preview)return;
    }
    auto session=acquire_scylla(route);
    if(!session)return;
    std::lock_guard lock(s.mutex);
    if(s.stopping||s.config.selected!=Engine::Scylla||s.config.scylla!=route||
       s.explorer_leases.size()>=16||s.next_explorer_lease==INT64_MAX)return;
    auto token=++s.next_explorer_lease;
    s.explorer_leases.emplace(token,session);
    calldata_set_int(call,"lease",token);
    calldata_set_string(call,"socket",session->child.path().c_str());
    calldata_set_int(call,"pid",session->pid());
}
void explorer_release(void* ptr,calldata_t* call){
    auto& s=*static_cast<State*>(ptr);std::shared_ptr<ReaderSession> retired;
    {
        std::lock_guard lock(s.mutex);
        auto it=s.explorer_leases.find(calldata_int(call,"lease"));
        if(it!=s.explorer_leases.end()){retired=std::move(it->second);s.explorer_leases.erase(it);}
    }
    // Last-reference process reaping happens outside the state lock.
}
void* create(obs_data_t* settings,obs_source_t* context){
    auto* s=new State(context);
    try {
        update(s,settings);
        s->worker=std::thread(run,s);
        s->lease_worker=std::thread(maintain_leases,s);
    }catch(...){
        {std::lock_guard lock(s->mutex);s->stopping=true;s->cv.notify_all();}
        if(s->worker.joinable())s->worker.join();
        if(s->lease_worker.joinable())s->lease_worker.join();
        delete s;return nullptr;
    }
    // libobs sets enabled=true AFTER calling create; activation and
    // the enable signal observe the initialized source instead.
    signal_handler_connect(obs_source_get_signal_handler(context),"enable",enabled_changed,s);
    proc_handler_add(obs_source_get_proc_handler(context),
                     "void sound_tts_status_v1(out int completed, out int failed)",status,s);
    proc_handler_add(obs_source_get_proc_handler(context),"void sound_tts_enqueue_v1(in string text, out bool accepted)",enqueue_signal,s);
    auto* proc=obs_source_get_proc_handler(context);
    proc_handler_add(proc,"void sound_scylla_route_v1(in string generation, in string assets, in string designs, in string preview, out int lease, out string socket, out int pid)",explorer_route,s);
    proc_handler_add(proc,"void sound_scylla_release_v1(in int lease)",explorer_release,s);
    proc_handler_add(proc,"void sound_tts_reader_status_v1(out int pid)",
        [](void* ptr,calldata_t* c){calldata_set_int(c,"pid",static_cast<State*>(ptr)->reader_pid.load());},s);
    proc_handler_add(proc,"void sound_tts_activity_v1(out string state)",activity,s);
    proc_handler_add(proc,"void sound_tts_barge_status_v1(out int interruptions)",barge_status,s);
    proc_handler_add(proc,"void sound_tts_stream_stats(out int completed, out int frames, out int underruns, out int prefetched_boundaries, out int rebuffered_boundaries, out int steered_spans)",stream_stats,s);
    proc_handler_add(proc,"void sound_tts_local_route_v1(out bool available, out string backend)",local_route,s);
    proc_handler_add(proc,"void sound_tts_enqueue_local_v1(in string text, out bool accepted)",enqueue_local_signal,s);
    proc_handler_add(proc,"void sound_tts_enqueue_local_ticket_v1(in string text, out bool accepted, out int request)",enqueue_local_ticket,s);
    proc_handler_add(proc,"void sound_tts_request_status_v1(in int request, out string state)",request_status,s);
    proc_handler_add(proc,"void mqr_source_actions_v1(out string json)",discover_actions,s);
    proc_handler_add(proc,"void mqr_source_action_v1(string id, out bool accepted)",invoke_action,s);
    sound_signals::register_broker(context);
    return s;
}
// Dedicated musical source: same bounded worker/clocked transport, but
// no speech relay, cloud backend, model lease or text chunk splitting.
bool vocal_mode_changed(obs_properties_t* p,obs_property_t*,obs_data_t* settings){
    const bool lyrics=!strcmp(obs_data_get_string(settings,"vocal_mode"),"lyrics");
    for(auto key:{"lyrics","melody","vocal_speed","vocal_schwa"})
        obs_property_set_visible(obs_properties_get(p,key),lyrics);
    obs_property_set_visible(obs_properties_get(p,"score"),!lyrics);
    return true;
}
void vocal_defaults(obs_data_t* d){
    obs_data_set_default_string(d,"vocal_mode","score");
    obs_data_set_default_string(d,"vocal_voice","default");
    obs_data_set_default_string(d,"score","AA:250:196 REST:100 IY:250:220");
    obs_data_set_default_string(d,"lyrics","Daisy!");
    obs_data_set_default_string(d,"melody","196:250+220:200+246.94:300 261.63:400");
    obs_data_set_default_double(d,"vocal_speed",1.);
    obs_data_set_default_bool(d,"vocal_schwa",false);
}
void vocal_update(void* ptr,obs_data_t* d){
    auto& s=*static_cast<State*>(ptr);
    Config next;
    next.selected=Engine::SpectralVocal;next.voice=obs_data_get_string(d,"vocal_voice");
    next.reader_assets=obs_data_get_string(d,"reader_assets");
    const std::string mode=obs_data_get_string(d,"vocal_mode");
    const bool lyrics=mode=="lyrics";
    next.text=obs_data_get_string(d,lyrics?"lyrics":"score");
    auto* opts=obs_data_create();
    obs_data_set_string(opts,"mode",mode.c_str());
    if(lyrics){
        obs_data_set_string(opts,"melody",obs_data_get_string(d,"melody"));
        const auto speed=obs_data_get_double(d,"vocal_speed");
        obs_data_set_double(opts,"speed",std::isfinite(speed)?std::clamp(speed,.5,2.):1.);
        obs_data_set_bool(opts,"approximate_schwa",obs_data_get_bool(d,"vocal_schwa"));
    }
    next.synthesis_options=obs_data_get_json(opts);obs_data_release(opts);
    std::lock_guard lock(s.mutex);
    if(next.reader_assets!=s.config.reader_assets||next.voice!=s.config.voice||next.text!=s.config.text||next.synthesis_options!=s.config.synthesis_options){
        ++s.generation;s.pending.clear();
    }
    s.config=std::move(next);s.cv.notify_all();
}
bool vocal_queue(State& s){
    std::lock_guard lock(s.mutex);
    if(s.stopping||!s.active||!s.enabled||!s.pending.empty()||
       s.config.text.size()>4096||!stts::valid_speech_text(s.config.text)||!known_voice(s.config.selected,s.config.voice))return false;
    try{s.pending=s.config.text;s.cv.notify_all();return true;}catch(...){return false;}
}
bool vocal_play_button(obs_properties_t*,obs_property_t*,void* ptr){
    if(ptr)vocal_queue(*static_cast<State*>(ptr));
    return false;
}
void vocal_actions(void*,calldata_t* c){
    calldata_set_string(c,"json",R"([{"id":"play","label":"Play vocal score"},{"id":"stop","label":"Stop vocal score"}])");
}
void vocal_action(void* ptr,calldata_t* c){
    auto& s=*static_cast<State*>(ptr);
    const char* id=calldata_string(c,"id");
    bool ok=false;
    if(id&&!obs_source_removed(s.context)){
        if(!strcmp(id,"play"))ok=vocal_queue(s);
        else if(!strcmp(id,"stop"))ok=stop_speech(s);
    }
    calldata_set_bool(c,"accepted",ok);
}
obs_properties_t* vocal_props(void* ptr){
    auto* p=obs_properties_create();
    add_voices(p,Engine::SpectralVocal,"vocal_voice");
    auto* assets=obs_properties_add_path(p,"reader_assets","Local model directory",OBS_PATH_DIRECTORY,nullptr,sound_preferences::model_directory("tts","TTS").c_str());
    obs_property_set_long_description(assets,"Choose the parent containing spectral/bank.plgfmt and spectral/cmudict.rep. Blank uses the legacy external service.");
    auto* mode=obs_properties_add_list(p,"vocal_mode","Input mode",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
    obs_property_list_add_string(mode,"Phoneme score","score");
    obs_property_list_add_string(mode,"Lyrics and syllable melody","lyrics");
    obs_property_set_modified_callback(mode,vocal_mode_changed);
    obs_properties_add_text(p,"score","Score (PHONE:ms:Hz[:endHz], REST:ms)",OBS_TEXT_MULTILINE);
    obs_properties_add_text(p,"lyrics","Lyrics",OBS_TEXT_MULTILINE);
    obs_properties_add_text(p,"melody","Melody (note or Hz:ms; @BPM for beats; + for melisma)",OBS_TEXT_MULTILINE);
    obs_properties_add_float_slider(p,"vocal_speed","Consonant timing speed",.5,2.,.05);
    obs_properties_add_bool(p,"vocal_schwa","Approximate missing schwa");
    obs_properties_add_button2(p,"play","Play score",vocal_play_button,ptr);
    obs_properties_add_button2(p,"stop","Stop",stop,ptr);
    obs_properties_add_text(p,"vocal_note","Packaged local spectral runtime or legacy external worker with pitched renderer required. Up to 30 seconds per score. Offline synthesis followed by clocked audio playback; not live MIDI.",OBS_TEXT_INFO);
    auto* d=ptr?obs_source_get_settings(static_cast<State*>(ptr)->context):obs_data_create();
    if(!ptr)vocal_defaults(d);
    vocal_mode_changed(p,nullptr,d);obs_data_release(d);
    return p;
}
void* vocal_create(obs_data_t* d,obs_source_t* context){
    auto* s=new State(context);
    try{vocal_update(s,d);s->worker=std::thread(run,s);s->lease_worker=std::thread(maintain_leases,s);}
    catch(...){
        {std::lock_guard lock(s->mutex);s->stopping=true;s->cv.notify_all();}
        if(s->worker.joinable())s->worker.join();
        if(s->lease_worker.joinable())s->lease_worker.join();
        delete s;return nullptr;
    }
    signal_handler_connect(obs_source_get_signal_handler(context),"enable",enabled_changed,s);
    auto* proc=obs_source_get_proc_handler(context);
    proc_handler_add(proc,"void sound_tts_status_v1(out int completed, out int failed)",status,s);
    proc_handler_add(proc,"void sound_tts_reader_status_v1(out int pid)",
        [](void* ptr,calldata_t* c){calldata_set_int(c,"pid",static_cast<State*>(ptr)->reader_pid.load());},s);
    proc_handler_add(proc,"void mqr_source_actions_v1(out string json)",vocal_actions,s);
    proc_handler_add(proc,"void mqr_source_action_v1(string id, out bool accepted)",vocal_action,s);
    return s;
}
const char* vocal_name(void*){return "lll.sound Vocal Synth";}
obs_source_info vocal_info(){
    obs_source_info x{};
    x.id="lll.sound.vocal_synth_source";x.type=OBS_SOURCE_TYPE_INPUT;x.output_flags=OBS_SOURCE_AUDIO;
    x.get_name=vocal_name;x.create=vocal_create;x.destroy=destroy;x.get_defaults=vocal_defaults;
    x.get_properties=vocal_props;x.update=vocal_update;x.activate=activate;x.deactivate=deactivate;
    return x;
}
const char* name(void*){return "lll.sound TTS";}
obs_source_info info(){
    obs_source_info x{};
    x.id="lll.sound.tts_source";x.type=OBS_SOURCE_TYPE_INPUT;x.output_flags=OBS_SOURCE_AUDIO;
    x.get_name=name;x.create=create;x.destroy=destroy;x.get_defaults=defaults;
    x.get_properties=props;x.update=update;x.activate=activate;x.deactivate=deactivate;
    x.video_tick=monitor; // text event monitoring only, never audio output
    return x;
}
}
void register_sound_tts(){
    curl_global_init(CURL_GLOBAL_DEFAULT);
    static auto unified=info();
    obs_register_source(&unified);
    static auto vocal=vocal_info();
    obs_register_source(&vocal);
    blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_UNIFIED_20261118_U481");
    blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_PREFETCH_20261214_P517");
    blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_EDGE_20261118_E521");
    blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_RETENTION_20261118_R621");
    blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_LONG_INPUT_20261118_L673");
    blog(LOG_INFO,"[Sound/TTS] SOUND_TTS_NATIVE_OPTIONS_20261118_O536");
    blog(LOG_INFO,"[Sound/TTS] SOUND_STTTS_RELAY_20261120_R820");
    blog(LOG_INFO,"[Sound/Signals] SOUND_SIGNAL_INTEROP_20261120_I421");
}
