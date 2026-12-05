#pragma once
#include "framework/rvc_streaming_geometry.hpp"
#include <onnxruntime_cxx_api.h>
#include <string_view>

namespace rvc_stream {
// Local session options only; no model or manifest mutation. Do not fix the
// RMVPE time dimension: initial and steady-state mel inputs differ in length.
inline void fixed_session_shapes(Ort::SessionOptions& options,std::string_view model,size_t rate){
    if(rate!=32000&&rate!=40000&&rate!=48000)throw std::invalid_argument("RVC session native rate");
    auto set=[&](const char* name,int64_t value){
        Ort::ThrowOnError(Ort::GetApi().AddFreeDimensionOverrideByName(options,name,value));
    };
    if(model=="hubert"){
        set("samples",int64_t(context*160));
    }else if(model=="voice.dec"){
        const auto r=region(context,hop);
        set("batch",1);
        set("time",int64_t(r.end-r.begin));
    }
}
}
