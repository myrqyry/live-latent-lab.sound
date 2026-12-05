#pragma once
// Offline isolated inference only. No OBS or libcodec linkage.
// Tensor order [1,channels,frames]; DAC indices are categorical.
#include <onnxruntime_cxx_api.h>
#include "framework/dac44_latent.hpp"
#include "framework/dac44-live-crop.hpp"
#include "engines/dac44-live-encoder.hpp"
#include <memory>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <vector>
namespace sound_dac44 {
enum class Provider {Cpu,Cuda};
class Codec{
    Ort::Env env_{ORT_LOGGING_LEVEL_WARNING,"sound-dac44"};
    Ort::SessionOptions opts_;
    Ort::MemoryInfo memory_=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    Ort::Session enc_{nullptr},rvq_{nullptr},dec_{nullptr},ref_{nullptr};
    std::filesystem::path root_,profile_;
    bool cropped_=false;
    std::unique_ptr<LiveEncoder> live_encoder_;
    Ort::Session session(const std::filesystem::path& path,const char* label){
        auto options=opts_.Clone();
        if(!profile_.empty())options.EnableProfiling((profile_.string()+"-"+label).c_str());
        return Ort::Session(env_,path.c_str(),options);
    }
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
    // CPU remains the default. A requested CUDA provider must initialize;
    // unsupported/shape/control operators may still run on the CPU EP.
    explicit Codec(std::filesystem::path root,int threads=4,Provider provider=Provider::Cpu,std::filesystem::path profile={},const std::vector<char>& live_crop={},const std::vector<char>& seed={},const std::vector<char>& partial={},bool compact_arena=false,bool shared_arena=false)
        :root_(std::move(root)),profile_(std::move(profile)),cropped_(!live_crop.empty()){
        require((!cropped_&&seed.empty())||provider==Provider::Cuda,"Live specialization requires CUDA");
        require(seed.empty()==partial.empty(),"Incomplete live encoder package");
        require(!shared_arena||(compact_arena&&provider==Provider::Cuda&&cropped_&&!seed.empty()),"Shared arena requires compact CUDA, live crop and partial encoder");
        require(threads>=1&&threads<=16,"Invalid thread count");
        opts_.SetIntraOpNumThreads(threads);opts_.SetInterOpNumThreads(1);
        opts_.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
        if(provider==Provider::Cuda){
            const auto providers=Ort::GetAvailableProviders();
            require(std::find(providers.begin(),providers.end(),"CUDAExecutionProvider")!=providers.end(),"CUDA execution provider unavailable");
            const auto& api=Ort::GetApi();
            OrtCUDAProviderOptionsV2* raw=nullptr;
            Ort::ThrowOnError(api.CreateCUDAProviderOptions(&raw));
            struct Guard{OrtCUDAProviderOptionsV2* p;~Guard(){Ort::GetApi().ReleaseCUDAProviderOptions(p);}} guard{raw};
            const char* keys[]={"device_id","cudnn_conv_algo_search","use_tf32","gpu_mem_limit","arena_extend_strategy"};
            const char* values[]={"0","HEURISTIC","0","2147483648","kSameAsRequested"};
            Ort::ThrowOnError(api.UpdateCUDAProviderOptions(raw,keys,values,compact_arena?5:4));
            opts_.AppendExecutionProvider_CUDA_V2(*raw);
            if(shared_arena){
                const Ort::MemoryInfo gpu("Cuda",OrtDeviceAllocator,0,OrtMemTypeDefault);
                const Ort::ArenaCfg arena(2147483648ULL,1,-1,-1);
                env_.CreateAndRegisterAllocatorV2("CUDAExecutionProvider",gpu,{{"device_id","0"},{"arena_extend_strategy","kSameAsRequested"}},arena);
                opts_.AddConfigEntry("session.use_env_allocators","1");
            }
        }
        if(seed.empty())enc_=session(root_/"encoder_model.onnx","encoder");
        else{
            require(profile_.empty(),"Live partial encoder profiling not supported");
            live_encoder_=std::make_unique<LiveEncoder>(Ort::Session(env_,seed.data(),seed.size(),opts_),Ort::Session(env_,partial.data(),partial.size(),opts_));
        }
        rvq_=session(root_/"split-v1/rvq.onnx","rvq");
        if(cropped_){
            auto options=opts_.Clone();
            if(!profile_.empty())options.EnableProfiling((profile_.string()+"-decoder").c_str());
            // Consume exactly the verified bytes, not a reopened path.
            dec_=Ort::Session(env_,live_crop.data(),live_crop.size(),options);
        }else dec_=session(root_/"split-v1/latent_decoder.onnx","decoder");
    }
    std::vector<std::string> finish_profiles(){
        std::vector<std::string> paths;
        if(profile_.empty())return paths;
        Ort::AllocatorWithDefaultOptions alloc;
        for(auto* s:{&enc_,&rvq_,&dec_,&ref_})if(*s)paths.emplace_back(s->EndProfilingAllocated(alloc).get());
        profile_.clear();return paths;
    }
    Codes encode(const Vec& audio){
        require(!live_encoder_,"Partial encoder is live-only");
        require(!audio.empty()&&audio.size()<=max_samples,"Audio exceeds bounded offline clip length");finite(audio);
        require(std::all_of(audio.begin(),audio.end(),[](float v){return std::abs(v)<=1.f;}),"PCM outside [-1,1]");
        const size_t frames=(audio.size()+hop-1)/hop;
        Vec padded=audio;padded.resize(frames*hop);
        const char* name="audio_codes";
        auto out=run(enc_,"input_values",padded,{1,1,int64_t(padded.size())},&name,1);
        shape(out[0],ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64,{1,books,int64_t(frames)});
        auto*p=out[0].GetTensorData<int64_t>();Codes c{frames,{p,p+frames*books}};validate(c);return c;
    }
    Codes encode_live(const Vec& audio,uint32_t seq){
        return live_encoder_?live_encoder_->encode(audio,seq):encode(audio);
    }
    uint64_t live_encoder_reuses()const noexcept{return live_encoder_?live_encoder_->reuse_count():0;}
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
        require(!cropped_,"Cropped decoder is live-only");
        validate(z);require(n&&n<=max_samples&&n<=z.frames*hop&&n>(z.frames-1)*hop,"Invalid crop length");
        const char* name="audio_values";
        auto out=run(dec_,cumulative.back(),z.values,{1,latent_dim,int64_t(z.frames)},&name,1);
        return waveform(out[0],z.frames,n);
    }
    Vec decode_live(const Latent& z){
        if(!cropped_)return decode(z,live_window);
        validate(z);require(z.frames==live_window/hop,"Invalid live latent shape");
        const char* name="audio_values";
        auto out=run(dec_,cumulative.back(),z.values,{1,latent_dim,int64_t(z.frames)},&name,1);
        shape(out[0],ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,{1,1,int64_t(live_crop_count)});
        const auto* p=out[0].GetTensorData<float>();
        return expand_live_crop(Vec(p,p+live_crop_count));
    }
    // Original unsplit decoder, loaded lazily for the parity test.
    Vec reference(const Codes& c){
        validate(c);if(!ref_)ref_=session(root_/"decoder_model.onnx","reference");
        const char* name="audio_values";
        auto out=run(ref_,"audio_codes",c.values,{1,books,int64_t(c.frames)},&name,1);
        return waveform(out[0],c.frames,c.frames*hop);
    }
};
}
