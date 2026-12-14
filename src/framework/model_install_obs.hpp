#pragma once
#include "model_install.hpp"
#include "preferences.hpp"
#include <obs-module.h>
namespace sound_model_install {
struct Controls{
 Job job;
 obs_source_t* source=nullptr;
 Model model;
 const char* family;
 const char* folder;
 Controls(Model m,const char* f,const char* d):model(m),family(f),folder(d){}
 static bool start(obs_properties_t*,obs_property_t*,void* ptr){
  auto* s=static_cast<Controls*>(ptr);if(!s)return false;
  auto directory=sound_preferences::model_directory(s->family,s->folder);
  // Reuse an already-selected pinned filename (including legacy RVC model
  // locations on external drives) rather than downloading a second copy.
  if(s->source){
   auto* d=obs_source_get_settings(s->source);
   fs::path selected=obs_data_get_string(d,"model");obs_data_release(d);
   std::error_code ec;
   if(selected.is_absolute()&&selected.filename()==s->model.filename&&fs::is_regular_file(selected,ec))
    directory=selected.parent_path().string();
  }
  return s->job.start(s->model,directory);
 }
 static bool cancel(obs_properties_t*,obs_property_t*,void* ptr){
  auto* s=static_cast<Controls*>(ptr);if(!s)return false;s->job.cancel();return true;
 }
 static bool apply(obs_properties_t*,obs_property_t*,void* ptr){
  auto* s=static_cast<Controls*>(ptr);if(!s||!s->source)return false;
  auto r=s->job.snapshot();if(r.phase!=Phase::Ready||r.path.empty())return false;
  auto* d=obs_data_create();obs_data_set_string(d,"model",r.path.c_str());
  obs_source_update(s->source,d);obs_data_release(d);return true;
 }
 static bool refresh(obs_properties_t*,obs_property_t*,void*){return true;}
 static void properties(obs_properties_t* p,Controls* self){
  auto r=self?self->job.snapshot():Result{};
  std::string status;
  switch(r.phase){
   case Phase::Idle:status="Model installation: choose Download & install to obtain the pinned model.";break;
   case Phase::Running:status="Downloading/verifying: "+std::to_string(r.total?100*r.bytes/r.total:0)+"%";break;
   case Phase::Ready:status="Verified model ready — click Use installed model.";break;
   case Phase::Cancelled:status="Model installation cancelled.";break;
   case Phase::Error:status="Error: "+r.detail;break;
  }
  obs_properties_add_text(p,"model_install_status",status.c_str(),OBS_TEXT_INFO);
  auto* start_button=obs_properties_add_button2(p,"install_model","Download & install model",start,self);
  auto* cancel_button=obs_properties_add_button2(p,"cancel_model_install","Cancel download",cancel,self);
  auto* use_button=obs_properties_add_button2(p,"use_installed_model","Use installed model",apply,self);
  obs_property_set_enabled(start_button,self&&r.phase!=Phase::Running);
  obs_property_set_enabled(cancel_button,self&&r.phase==Phase::Running);
  obs_property_set_enabled(use_button,self&&r.phase==Phase::Ready);
  obs_properties_add_button2(p,"refresh_model_install","Refresh download progress",refresh,self);
 }
};
}
