#pragma once
// Offline isolated inference only. No OBS or libcodec linkage.
// Tensor order [1,channels,frames]; DAC indices are categorical.
#include <onnxruntime_cxx_api.h>
#include "framework/dac44_latent.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <vector>
namespace sound_dac44 {
class Codec{
    Ort::Env env_{ORT_LOGGING_LEVEL_WARNING,"sound-dac44"};
    Ort::SessionOptions opts_;
    Ort::MemoryInfo memory_=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    Ort::Session enc_{nullptr},rvq_{nullptr},dec_{nullptr},ref_{nullptr};
    std::filesystem::path root_;
    static void shape(const Ort::Value& v,ONNXTensorElementDataType type,std::array<int64_t,3> dims){
        require(v.IsTensor(),"Non-tensor output");
        auto i=v.GetTensorTypeAndShapeInfo();
        require(i.GetElementType()==type&&i.GetShape()==std::vector<int64_t>(dims.begin(),dims.end()),"Unexpected DAC output shape");
    }
    template<class T>std::vector<Ort::Value> run(Ort::Session& session,const char* key,const std::vector<T>& v,std::array<int64_t,3> dims,const char*const* outputs,size_t n){
        // ORT input tensor borrows storage only for this synchronous call.
        auto input=Ort::Value::CreateTensor<T>(memory_,const_cast<T*>(v.data()),v.size(),dims.data(),dims.size());
        return session.Run(Ort::RunOptions{nullptr},&key,&input,1,outputs,n);
    }
    Vec waveform(Ort::Value& v,size_t frames,size_t n){
        shape(v,ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,{1,1,int64_t(frames*hop)});
        require(n&&n<=frames*hop&&n>=(frames-1)*hop+1,"Invalid crop length");
        const float*p=v.GetTensorData<float>();Vec out(p,p+n);finite(out);return out;
    }
public:
    // Explicit CPU qualification. No GPU fallback implied. Production GPU
    // provider must be selected and qualified separately.
    explicit Codec(std::filesystem::path root,int threads=4):root_(std::move(root)){
        require(threads>=1&&threads<=16,"Invalid thread count");
        opts_.SetIntraOpNumThreads(threads);opts_.SetInterOpNumThreads(1);
        opts_.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
        enc_=Ort::Session(env_,(root_/"encoder_model.onnx").c_str(),opts_);
        rvq_=Ort::Session(env_,(root_/"split-v1/rvq.onnx").c_str(),opts_);
        dec_=Ort::Session(env_,(root_/"split-v1/latent_decoder.onnx").c_str(),opts_);
    }
    Codes encode(const Vec& audio){
        require(!audio.empty()&&audio.size()<=max_samples,"Audio exceeds bounded offline clip length");finite(audio);
        require(std::all_of(audio.begin(),audio.end(),[](float v){return std::abs(v)<=1.f;}),"PCM outside [-1,1]");
        const size_t frames=(audio.size()+hop-1)/hop;
        Vec padded=audio;padded.resize(frames*hop);
        const char* name="audio_codes";
        auto out=run(enc_,"input_values",padded,{1,1,int64_t(padded.size())},&name,1);
        shape(out[0],ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64,{1,books,int64_t(frames)});
        auto*p=out[0].GetTensorData<int64_t>();Codes c{frames,{p,p+frames*books}};validate(c);return c;
    }
    Latent latent(const Codes& c,float quality){
        validate(c);require(std::isfinite(quality)&&quality>=1&&quality<=books,"Codebook count must be in [1,9]");
        const size_t lo=size_t(std::floor(quality)),hi=size_t(std::ceil(quality));
        const char* names[]={cumulative[lo-1],cumulative[hi-1]};
        auto out=run(rvq_,"audio_codes",c.values,{1,books,int64_t(c.frames)},names,lo==hi?1:2);
        shape(out[0],ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,{1,latent_dim,int64_t(c.frames)});
        auto*p=out[0].GetTensorData<float>();Latent z{c.frames,Vec(p,p+c.frames*latent_dim)};
        if(hi!=lo){
            shape(out[1],ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,{1,latent_dim,int64_t(c.frames)});
            auto*q=out[1].GetTensorData<float>();
            for(size_t i=0;i<z.values.size();++i)z.values[i]=blend(z.values[i],q[i],quality-float(lo));
        }validate(z);return z;
    }
    Vec decode(const Latent& z,size_t n){
        validate(z);require(n&&n<=max_samples&&n<=z.frames*hop&&n>(z.frames-1)*hop,"Invalid crop length");
        const char* name="audio_values";
        auto out=run(dec_,cumulative.back(),z.values,{1,latent_dim,int64_t(z.frames)},&name,1);
        return waveform(out[0],z.frames,n);
    }
    // Original unsplit decoder, loaded lazily for the parity test.
    Vec reference(const Codes& c){
        validate(c);if(!ref_)ref_=Ort::Session(env_,(root_/"decoder_model.onnx").c_str(),opts_);
        const char* name="audio_values";
        auto out=run(ref_,"audio_codes",c.values,{1,books,int64_t(c.frames)},&name,1);
        return waveform(out[0],c.frames,c.frames*hop);
    }
};
}
