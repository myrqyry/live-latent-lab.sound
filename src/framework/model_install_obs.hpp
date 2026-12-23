#pragma once
#include "model_install.hpp"
#include "preferences.hpp"
#include <obs-module.h>
namespace sound_model_install {
struct Controls{
 Job job;
 obs_source_t* source=nullptr;
 std::vector<Model> models;
 const char* family;
 const char* folder;
 const char* setting_key="model";
 bool select_directory=false;
 Controls(Model m,const char* f,const char* d,const char* key="model",bool dir_setting=false)
  :models{m},family(f),folder(d),setting_key(key),select_directory(dir_setting){}
 Controls(const Model* ms,size_t n,const char* f,const char* d,const char* key)
  :models(ms,ms+n),family(f),folder(d),setting_key(key),select_directory(true){}
 static bool start(obs_properties_t*,obs_property_t*,void* ptr){
  auto* s=static_cast<Controls*>(ptr);if(!s||s->models.empty())return false;
  auto directory=sound_preferences::model_directory(s->family,s->folder);
  // Reuse an already-selected pinned filename or directory (including legacy
  // locations on external drives) rather than downloading a second copy.
  if(s->source){
   auto* d=obs_source_get_settings(s->source);
   fs::path selected=obs_data_get_string(d,s->setting_key);obs_data_release(d);
   std::error_code ec;
   if(s->select_directory){
    if(selected.is_absolute()&&fs::is_directory(selected,ec))
     directory=selected.string();
   }else if(selected.is_absolute()&&selected.filename()==s->models[0].filename&&fs::is_regular_file(selected,ec)){
    directory=selected.parent_path().string();
   }
  }
  return s->models.size()==1?s->job.start(s->models[0],directory):s->job.start_all(s->models,directory);
 }
 static bool cancel(obs_properties_t*,obs_property_t*,void* ptr){
  auto* s=static_cast<Controls*>(ptr);if(!s)return false;s->job.cancel();return true;
 }
 static bool apply(obs_properties_t*,obs_property_t*,void* ptr){
  auto* s=static_cast<Controls*>(ptr);if(!s||!s->source)return false;
  auto r=s->job.snapshot();if(r.phase!=Phase::Ready||r.path.empty())return false;
  std::string target=r.path;
  if(s->select_directory&&s->models.size()==1)target=fs::path(r.path).parent_path().string();
  auto* d=obs_data_create();obs_data_set_string(d,s->setting_key,target.c_str());
  obs_source_update(s->source,d);obs_data_release(d);return true;
 }
 static bool refresh(obs_properties_t*,obs_property_t*,void*){return true;}
 static void properties(obs_properties_t* p,Controls* self,const char* prefix=""){
  const std::string pre=prefix?prefix:"";
  auto r=self?self->job.snapshot():Result{};
  std::string status;
  switch(r.phase){
   case Phase::Idle:status="Model installation: choose Download & install to obtain the pinned model.";break;
   case Phase::Running:status="Downloading/verifying: "+std::to_string(r.total?100*r.bytes/r.total:0)+"%";break;
   case Phase::Ready:status="Verified model ready — click Use installed model.";break;
   case Phase::Cancelled:status="Model installation cancelled.";break;
   case Phase::Error:status="Error: "+r.detail;break;
  }
  obs_properties_add_text(p,(pre+"model_install_status").c_str(),status.c_str(),OBS_TEXT_INFO);
  auto* start_button=obs_properties_add_button2(p,(pre+"install_model").c_str(),"Download & install model",start,self);
  auto* cancel_button=obs_properties_add_button2(p,(pre+"cancel_model_install").c_str(),"Cancel download",cancel,self);
  auto* use_button=obs_properties_add_button2(p,(pre+"use_installed_model").c_str(),"Use installed model",apply,self);
  obs_property_set_enabled(start_button,self&&r.phase!=Phase::Running);
  obs_property_set_enabled(cancel_button,self&&r.phase==Phase::Running);
  obs_property_set_enabled(use_button,self&&r.phase==Phase::Ready);
  obs_properties_add_button2(p,(pre+"refresh_model_install").c_str(),"Refresh download progress",refresh,self);
 }
};
}
