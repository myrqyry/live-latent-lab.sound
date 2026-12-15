#pragma once
#include <obs-module.h>
#include <util/config-file.h>
#include <util/bmem.h>
#include <filesystem>
#include <string>
#include <string_view>
#include <map>
namespace rvc_stream {
// Shared setup only: never store selected checkpoint, index, output or active voice.
inline constexpr const char* library_keys[]={
    "library_raw","library_prepared","library_qualification_root","library_qualification_modules","library_rmvpe_worker","library_fcpe_worker",
    "import_python","import_shared","import_template_32","import_template_40",
    "import_template_48","import_fcpe","import_worker","import_retrieval_worker","import_pitch","import_backend"
};
inline constexpr const char* library_section="RVCStreamingLibrary";
inline bool valid_library_value(const char* key,const std::string& value){
    if(std::string_view(key)=="import_backend")return value=="torch"||value=="native";
    if(std::string_view(key)=="import_pitch")return value=="rmvpe"||value=="fcpe";
    return value.empty()||(value.front()=='/'&&value.size()<=4096&&value.find_first_of("\r\n")==std::string::npos);
}
// Managed paths are installation-wide; pitch/backend and voice selection
// remain per preparation job. A saved legacy library is not automatically
// promoted because existing scenes may deliberately use different paths.
inline constexpr const char* managed_keys[]={
    "library_raw","library_prepared","library_qualification_root","library_qualification_modules",
    "library_rmvpe_worker","library_fcpe_worker","import_python","import_shared",
    "import_template_32","import_template_40","import_template_48","import_fcpe","import_retrieval_worker"
};
struct ManagedLibrarySetup {
    bool enabled=false;
    std::map<std::string,std::string> paths;
    static ManagedLibrarySetup read(){
        ManagedLibrarySetup result;
        char* path=obs_module_config_path("preferences.ini");
        config_t* c=nullptr;
        if(path&&config_open(&c,path,CONFIG_OPEN_EXISTING)==CONFIG_SUCCESS){
            result.enabled=config_get_bool(c,library_section,"managed");
            for(auto key:managed_keys){
                const char* raw=config_get_string(c,library_section,key);
                if(raw&&valid_library_value(key,raw))result.paths[key]=raw;
            }
            config_close(c);
        }
        bfree(path);
        return result;
    }
    std::string value(obs_data_t* d,const char* key)const{
        if(enabled){
            if(std::string_view(key)=="import_worker")
                key=std::string_view(obs_data_get_string(d,"import_pitch"))=="fcpe"?
                    "library_fcpe_worker":"library_rmvpe_worker";
            for(auto managed:managed_keys)if(std::string_view(key)==managed){
                auto it=paths.find(key);return it==paths.end()?std::string{}:it->second;
            }
        }
        return obs_data_get_string(d,key);
    }
};
inline bool shared_library_settings(obs_data_t* data,bool save,bool defaults=false){
    if(!data)return false;
    char* raw=obs_module_config_path("preferences.ini");
    std::string path=raw?raw:"";bfree(raw);
    if(path.empty())return false;
    if(save){
        for(auto key:library_keys)if(!valid_library_value(key,obs_data_get_string(data,key)))return false;
        std::error_code e;std::filesystem::create_directories(std::filesystem::path(path).parent_path(),e);
        if(e)return false;
    }
    config_t* c=nullptr;
    if(config_open(&c,path.c_str(),save?CONFIG_OPEN_ALWAYS:CONFIG_OPEN_EXISTING)!=CONFIG_SUCCESS)return false;
    struct Guard{config_t* c;~Guard(){config_close(c);}} guard{c};
    bool found=false;
    for(auto key:library_keys){
        if(save)config_set_string(c,library_section,key,obs_data_get_string(data,key));
        else if(config_has_user_value(c,library_section,key)){
            const char* raw_value=config_get_string(c,library_section,key);
            std::string value=raw_value?raw_value:"";
            if(valid_library_value(key,value)){
                found=true;
                if(defaults)obs_data_set_default_string(data,key,value.c_str());
                else obs_data_set_string(data,key,value.c_str());
            }
        }
    }
    return save?config_save_safe(c,"tmp","bak")==CONFIG_SUCCESS:found;
}
}
