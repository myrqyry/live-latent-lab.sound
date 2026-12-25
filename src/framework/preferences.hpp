#pragma once
// Read model/runtime browsing preferences even in the Qt-free module.
// Only called from property/control paths, never the audio callback.
#include <obs-module.h>
#include <util/config-file.h>
#include <util/bmem.h>
#include <filesystem>
#include <string>
#include <map>
#include <vector>

namespace sound_preferences {
#ifdef SOUND_WITH_SETTINGS_PAGE
// Older Qt-written INI values may use QSettings-specific quoting/escapes.
std::string legacy_directory(bool runtime);
#endif
inline std::string configured_directory(bool runtime=false){
    char* path=obs_module_config_path("preferences.ini");
    if(!path)return {};
    config_t* config=nullptr;
    const auto status=config_open(&config,path,CONFIG_OPEN_EXISTING);
    bfree(path);
    if(status!=CONFIG_SUCCESS)return {};
    const char* value=config_get_string(config,"General",runtime?"runtimes":"models");
    std::string result=value?value:"";
    config_close(config);
    if(result.empty())return {};
    std::error_code ec;
    auto dir=std::filesystem::u8path(result);
    if(dir.is_absolute()&&std::filesystem::is_directory(dir,ec))return result;
#ifdef SOUND_WITH_SETTINGS_PAGE
    return legacy_directory(runtime);
#else
    return {};
#endif
}
// The Settings page and native source configuration use the same registry.
// Only installation dependencies belong here, never a selected voice/model,
// mix, device, prompt, socket endpoint or other per-instance behavior.
struct RuntimeField { const char* key; const char* backend; const char* title; bool directory; };
inline const std::vector<RuntimeField>& runtime_fields(){
    static const std::vector<RuntimeField> fields={
#if defined(SOUND_WITH_YAMNET) || defined(SOUND_WITH_STT)
        {"mediapipe","MediaPipe","MediaPipe Tasks 1.2.3 library",false},
#endif
#ifdef SOUND_WITH_STT
        {"moshi_worker","Speech recognition","Moshi native executable",false},
        {"moshi_runtime","Speech recognition","Moshi release libraries",true},
        {"nemotron_library","Speech recognition","Nemotron native library",false},
        {"vibeasr_worker","Speech recognition","VibeASR native worker",false},
#endif
#ifdef SOUND_WITH_DDSP
        {"ddsp_runtime","DDSP","LiteRT CPU library",false},
#endif
#ifdef SOUND_WITH_RVC
        {"rvc_helper","RVC GGUF","Native worker",false},
        {"rvc_library","RVC GGUF","CUDA runtime",false},
#endif
#ifdef SOUND_WITH_RAVE
        {"rave_helper","RAVE","Native worker",false},
#ifdef SOUND_RAVE_CONTEXT
        {"rave_context_helper","RAVE","CUDA context worker",false},
#endif
#endif
#ifdef SOUND_WITH_STEM_LIVE
        {"stem_python","Stem separation","Python interpreter",false},
        {"stem_safetensors","Stem separation","Optional safetensors package",true},
#endif
#ifdef SOUND_WITH_CREPE
        {"crepe_helper","CREPE","Native worker",false},
#endif
#ifdef SOUND_WITH_NEURAL_RESONATOR
        {"resonator_helper","Neural resonator","Native worker",false},
#endif
#ifdef SOUND_WITH_NEURAL_INFERENCE
        {"anira_helper","Neural inference","Anira native worker",false},
#endif
#ifdef SOUND_WITH_CODEC_DAC
        {"dac_helper","DAC","Native worker",false},
#endif
#ifdef SOUND_WITH_CODEC_DAC44
        {"dac44_helper","DAC44","Native worker",false},
#endif
    };
    return fields;
}
struct RuntimeOverrides {
    std::map<std::string,std::string> paths;
    static RuntimeOverrides read(){
        RuntimeOverrides result;
        char* path=obs_module_config_path("preferences.ini");
        config_t* config=nullptr;
        if(path&&config_open(&config,path,CONFIG_OPEN_EXISTING)==CONFIG_SUCCESS){
            for(const auto& field:runtime_fields()){
                const char* raw=config_get_string(config,"RuntimeOverrides",field.key);
                if(raw&&*raw){
                    std::string value(raw);
                    if(value.find_first_of("\r\n")==std::string::npos&&std::filesystem::u8path(value).is_absolute())
                        result.paths[field.key]=std::move(value);
                }
            }
            config_close(config);
        }
        bfree(path);
        return result;
    }
    bool configured(const char* key)const{return paths.find(key)!=paths.end();}
    std::string value(obs_data_t* settings,const char* key,const char* legacy)const{
        auto it=paths.find(key);
        if(it!=paths.end())return it->second;
        return obs_data_get_string(settings,legacy);
    }
    void hide(obs_properties_t* props,const char* key,const char* legacy)const{
        if(!configured(key))return;
        if(auto* field=obs_properties_get(props,legacy)){
            obs_property_set_visible(field,false);
            if(!obs_properties_get(props,"shared_runtime_note"))
                obs_properties_add_text(props,"shared_runtime_note","Runtime paths are managed in OBS Settings → Live Latent Lab → lll.sound.",OBS_TEXT_INFO);
        }
    }
};
inline std::string runtime_value(obs_data_t* settings,const char* key,const char* legacy){
    return RuntimeOverrides::read().value(settings,key,legacy);
}
// Prefer the exact-version sibling when available so Sound and Sight can
// share a library. A standalone Sound install also resolves its own package.
inline std::string native_mediapipe(){
    auto* module=obs_current_module();
    if(!module)return {};
    const auto* binary=obs_get_module_binary_path(module);
    if(!binary||!*binary)return {};
    const auto dir=std::filesystem::u8path(binary).parent_path();
    const auto sibling=dir.parent_path().parent_path().parent_path()/
        "live-latent-lab-sight/bin/64bit/libmediapipe-1.2.3.so";
    const auto bundled=dir/"stt-runtime/mediapipe/libmediapipe-1.2.3.so";
    std::error_code error;
    if(std::filesystem::is_regular_file(sibling,error))return sibling.string();
    if(std::filesystem::is_regular_file(bundled,error))return bundled.string();
    return {};
}
inline void hide_managed_runtime(obs_properties_t* props,const char* key,const char* legacy){
    RuntimeOverrides::read().hide(props,key,legacy);
}
// Shared writable defaults for both the settings page and every picker.
inline std::string default_directory(bool runtime=false){
    namespace fs=std::filesystem;
    char* local=obs_module_config_path(runtime?"runtimes":"models");
    std::string result=local?local:"";
    bfree(local);
    if(result.empty())return {};
    auto dir=fs::u8path(result);
    if(!dir.is_absolute())return {};
    std::error_code ec;
    fs::create_directories(dir,ec);
    ec.clear();
    return fs::is_directory(dir,ec)?result:std::string{};
}
inline std::string directory(bool runtime=false){
    auto root=configured_directory(runtime);
    return root.empty()?default_directory(runtime):root;
}
// One plugin-owned models directory by default. Existing custom library
// layouts and explicit family overrides remain compatible.
inline std::string model_directory(const char* family,const char* relative){
    namespace fs=std::filesystem;
    auto utf8=[](const fs::path& p){auto bytes=p.u8string();return std::string(bytes.begin(),bytes.end());};
    auto valid=[](const fs::path& p){std::error_code ec;return p.is_absolute()&&fs::is_directory(p,ec);};
    char* path=obs_module_config_path("preferences.ini");
    config_t* config=nullptr;
    std::string override_dir;
    if(path&&config_open(&config,path,CONFIG_OPEN_EXISTING)==CONFIG_SUCCESS){
        const char* value=config_get_string(config,"ModelDirectories",family);
        if(value)override_dir=value;
        config_close(config);
    }
    bfree(path);
    if(!override_dir.empty()&&valid(fs::u8path(override_dir)))return override_dir;
    auto root=configured_directory(false);
    if(!root.empty()){
        auto specific=fs::u8path(root)/relative;
        if(valid(specific))return utf8(specific);
        // Reset and explicitly choosing the plugin-owned root must behave
        // like a fresh installation, not like an external custom library.
        auto owned=default_directory(false);
        std::error_code ec;
        if(owned.empty()||!fs::equivalent(fs::u8path(root),fs::u8path(owned),ec)||ec)return root;
    }else root=default_directory(false);
    if(root.empty())return {};
    auto specific=fs::u8path(root)/relative;
    std::error_code ec;
    fs::create_directories(specific,ec);
    return valid(specific)?utf8(specific):root;
}
}
