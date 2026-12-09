#pragma once
#include <NAM/lstm.h>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <vector>
namespace sound_nam {
constexpr unsigned block_size=256;
class Capture {
    using Clock=std::chrono::steady_clock;
    std::array<std::unique_ptr<nam::lstm::LSTM>,2> models_;
    std::array<std::array<float,block_size>,2> input_{},output_{};
    unsigned channels_,rate_;
    double budget_=0;
    bool failed_=false;
    void prepare(const std::vector<float>& weights,int layers,int hidden){
        for(unsigned c=0;c<channels_;++c){
            auto copy=weights;
            models_[c]=std::make_unique<nam::lstm::LSTM>(1,1,layers,1,hidden,copy,rate_);
            models_[c]->Reset(rate_,block_size);
        }
    }
    void infer(unsigned count){
        for(unsigned c=0;c<channels_;++c){float* in=input_[c].data(),*out=output_[c].data();models_[c]->process(&in,&out,count);}
    }
public:
    Capture(const std::filesystem::path& path,unsigned rate,unsigned channels):channels_(channels),rate_(rate){
        if((rate!=44100&&rate!=48000)||channels<1||channels>2)throw std::runtime_error("Neural Capture requires mono/stereo at 44.1 or 48 kHz");
        if(path.extension()!=".nam"||!std::filesystem::is_regular_file(path)||std::filesystem::file_size(path)>2*1024*1024)throw std::runtime_error("Choose a local .nam file up to 2 MiB");
        std::ifstream file(path,std::ios::binary);
        // Bounded read even if the file changes after stat.
        std::string bytes(2*1024*1024+1,'\0');file.read(bytes.data(),bytes.size());bytes.resize(size_t(file.gcount()));
        if(bytes.size()>2*1024*1024)throw std::runtime_error("Capture exceeds 2 MiB");
        auto j=nlohmann::json::parse(bytes);
        const auto version=j.at("version").get<std::string>();
        if(version!="0.5.0"&&version!="0.5.1"&&version!="0.5.2"&&version!="0.5.3"&&version!="0.5.4"&&version!="0.5.5"&&version!="0.6.0"&&version!="0.7.0")throw std::runtime_error("Unsupported capture file version");
        if(j.at("architecture")!="LSTM")throw std::runtime_error("This direct CPU release supports LSTM captures only");
        if(!j.contains("sample_rate")||j.at("sample_rate").get<double>()!=rate_)throw std::runtime_error("Capture training rate must match OBS; no implicit resampling");
        const auto& cfg=j.at("config");
        auto integer=[&](const char* key,int fallback,int low,int high){
            if(!cfg.contains(key)){if(fallback>=low&&fallback<=high)return fallback;throw std::runtime_error("Missing model dimension");}
            const auto& n=cfg.at(key);if(!n.is_number_integer()||n<low||n>high)throw std::runtime_error("Unsupported model dimension");return n.get<int>();
        };
        integer("in_channels",1,1,1);integer("out_channels",1,1,1);integer("input_size",0,1,1);
        int layers=integer("num_layers",0,1,2),hidden=integer("hidden_size",0,1,32);
        size_t count=hidden+1;
        for(int l=0;l<layers;++l)count+=4*hidden*((l?hidden:1)+hidden)+6*hidden;
        if(!j.at("weights").is_array()||j.at("weights").size()!=count)throw std::runtime_error("Capture weight count mismatch");
        auto weights=j.at("weights").get<std::vector<float>>();
        for(auto w:weights)if(!std::isfinite(w)||std::abs(w)>1e4f)throw std::runtime_error("Invalid capture weights");
        prepare(weights,layers,hidden);
        // Admission is measured on the actual host, both channels, varied blocks.
        for(unsigned n:{64u,128u,256u}){
            for(unsigned k=0;k<32;++k){
                for(unsigned c=0;c<channels_;++c)for(unsigned i=0;i<n;++i)input_[c][i]=.5f*std::sin(.173f*(i+k*n));
                auto start=Clock::now();infer(n);
                auto elapsed=std::chrono::duration<double>(Clock::now()-start).count();
                budget_=std::max(budget_,elapsed*rate_/n);
                for(unsigned c=0;c<channels_;++c)for(unsigned i=0;i<n;++i)if(!std::isfinite(output_[c][i]))throw std::runtime_error("Nonfinite model during qualification");
            }
        }
        if(budget_>.5)throw std::runtime_error("Capture exceeded 50% of audio block budget during admission; choose a smaller capture");
        prepare(weights,layers,hidden); // Fresh, prewarmed state, not benchmark state.
    }
    double budget()const noexcept{return budget_;}
    unsigned rate()const noexcept{return rate_;}
    unsigned channels()const noexcept{return channels_;}
    bool process(float* const* pcm,unsigned frames,float input_gain,float output_gain,float mix) noexcept {
        if(failed_)return false;
        for(unsigned c=0;c<channels_;++c)if(!pcm[c])return false;
        for(unsigned off=0;off<frames;off+=block_size){
            const unsigned n=std::min(block_size,frames-off);
            for(unsigned c=0;c<channels_;++c)for(unsigned i=0;i<n;++i){
                auto x=pcm[c][off+i]*input_gain;
                if(!std::isfinite(x)){failed_=true;return false;}
                input_[c][i]=std::clamp(x,-4.f,4.f);
            }
            auto start=Clock::now();
            try{infer(n);}catch(...){failed_=true;return false;}
            if(n>=64&&std::chrono::duration<double>(Clock::now()-start).count()*rate_/n>1.){failed_=true;return false;}
            for(unsigned c=0;c<channels_;++c)for(unsigned i=0;i<n;++i)
                if(!std::isfinite(output_[c][i])){failed_=true;return false;}
            for(unsigned c=0;c<channels_;++c)for(unsigned i=0;i<n;++i){
                auto& dry=pcm[c][off+i];if(mix>0)dry=dry*(1-mix)+std::clamp(output_[c][i]*output_gain,-4.f,4.f)*mix;
            }
        }
        return true;
    }
};
}
