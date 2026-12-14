#pragma once
#include <obs-module.h>
#include <string>
namespace sound_model_links {
// Native OBS URL buttons use the frontend's confirmation and browser.
// No subprocess, service, Qt dependency or transfer on a media callback.
inline void add(obs_properties_t* props,const char* key,const char* label,const char* url){
    auto* p=obs_properties_add_button2(props,key,label,nullptr,nullptr);
    if(!p)return;
    obs_property_button_set_type(p,OBS_BUTTON_URL);
    std::string copy(url);
    obs_property_button_set_url(p,copy.data());
}
inline void responsibility(obs_properties_t* props){
    obs_properties_add_text(props,"model_responsibility",
        "Third-party models are obtained separately. Choose trusted files, check their licenses, and obtain the permissions needed for your use, including voice consent where applicable. Compatibility checks do not establish usage rights.",
        OBS_TEXT_INFO);
}
}
