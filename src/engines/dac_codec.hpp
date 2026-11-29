#pragma once
// Only include in isolated native worker/test. Never link libcodec into OBS.
#include <codec.h>
#include "framework/dac_tokens.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>
#include <cstdlib>
namespace sound_dac {
using Vec=std::vector<float>;
class Codec {
    TokenEditor editor_;
    const bool cache_enabled_;
    // Only the fixed 28-frame live window is cached. At most eight phases,
    // 280 KiB of PCM, no unbounded input or history retention.
    std::array<Vec,8> cache_;
public:
    struct Stats {uint64_t encodes=0,decodes=0,hits=0;};
private:
    Stats stats_;
    int last_phase_=-1;


public:
    codec_model* model=nullptr;
    codec_context* ctx=nullptr;
    Codec(const char* path,bool gpu,bool cache_enabled=true):cache_enabled_(cache_enabled){
        auto mp=codec_model_default_params();mp.use_gpu=gpu;mp.n_threads=4;
        model=codec_model_load_from_file(path,mp);
        if(!model)throw std::runtime_error("model load");
        if(codec_model_arch(model)!=CODEC_ARCH_DAC||codec_model_sample_rate(model)!=24000||
           codec_model_hop_size(model)!=320||codec_model_n_q(model)!=2||!codec_model_has_encoder(model)||!codec_model_has_decoder(model)){
            codec_model_free(model);throw std::runtime_error("unsupported model contract");
        }
        auto cp=codec_context_default_params();cp.seed=42;
        ctx=codec_init_from_model(model,cp);
        if(!ctx){codec_model_free(model);throw std::runtime_error("context load");}
    }
    Codec(const Codec&)=delete;
    Codec& operator=(const Codec&)=delete;
    ~Codec(){codec_free(ctx);codec_model_free(model);}
    Stats stats()const{return stats_;}
    int last_phase()const{return last_phase_;}
    Vec process(const Vec&input,int n_q=0,TokenEffect effect={},int64_t origin=0){
        return process_lazy(input.size(),[&]() -> const Vec& {return input;},n_q,effect,origin);
    }
    // Input is materialized only when an actual encode is necessary.
    template<class Input>
    Vec process_lazy(size_t input_count,Input&& input_provider,int n_q=0,TokenEffect effect={},int64_t origin=0){
        last_phase_=-1;
        if(!input_count||input_count%320||input_count>24000*60||
           (n_q!=0&&n_q!=1&&n_q!=2))throw std::invalid_argument("Invalid DAC input geometry");

        auto ep=codec_encode_default_params();ep.n_threads=4;if(n_q>0)ep.n_q=n_q;
        auto dp=codec_decode_default_params();dp.n_threads=4;if(n_q>0)dp.n_q=n_q;
        codec_token_buffer t{};codec_pcm_buffer p{};
        struct Buffers{codec_token_buffer& t;codec_pcm_buffer& p;~Buffers(){codec_pcm_buffer_free(&p);codec_token_buffer_free(&t);}} buffers{t,p};
        const int frames=int(input_count/320),q=n_q?n_q:2;
        const int size=codec_model_codebook_size(model);
        const bool eligible=cache_enabled_&&frames==28&&effect.mode==3;
        const int phase=eligible?editor_.repeat_phase(frames,q,size,origin,effect):-1;
        if(phase<0)for(auto&v:cache_)v.clear();
        if(phase>=0){
            if(!cache_[phase].empty()){
                if(!editor_.advance_repeat(frames,q,size,origin,effect))
                    throw std::runtime_error("Invalid frozen phase");
                last_phase_=phase;++stats_.hits;return cache_[phase];
            }
            t.n_frames=frames;t.n_q=q;t.n_tokens=frames*q;t.hop_size=320;
            t.sample_rate=24000;t.codebook_size=size;
            t.data=static_cast<int32_t*>(std::malloc(size_t(t.n_tokens)*sizeof(int32_t)));
            if(!t.data||!editor_.repeat(t.data,frames,q,size,origin,effect))
                throw std::runtime_error("Invalid frozen token state");
        }else{
            const auto& input=input_provider();
            if(input.size()!=input_count)throw std::runtime_error("Input provider geometry");
            codec_audio audio{input.data(),int(input_count),24000,1,CODEC_PCM_TYPE_F32};
            ++stats_.encodes;
            auto a=codec_encode(ctx,&audio,&t,ep);
            if(a!=CODEC_STATUS_SUCCESS||t.n_frames!=frames||
                t.n_q!=q||t.n_tokens!=t.n_frames*t.n_q||
                t.hop_size!=320||t.sample_rate!=24000||t.codebook_size!=size||
                !editor_.apply(t.data,size_t(t.n_tokens),t.n_frames,t.n_q,t.codebook_size,origin,effect))
                throw std::runtime_error("Invalid DAC token buffer or edit");
        }
        ++stats_.decodes;
        auto b=codec_decode(ctx,&t,&p,dp);
        if(b!=CODEC_STATUS_SUCCESS||p.n_samples!=int(input_count)-8)
            std::fprintf(stderr,"DAC decode status=%d samples=%d error=%s\n",int(b),p.n_samples,codec_get_last_error(ctx));
        Vec out;
        if(b==CODEC_STATUS_SUCCESS&&t.n_q==(n_q>0?n_q:2)&&p.data&&p.n_samples==int(input_count)-8&&p.sample_rate==24000&&p.n_channels==1)
            out.assign(p.data,p.data+p.n_samples);
        if(!out.empty())out.resize(input_count,0.f); // only discarded right context for stitched output
        if(out.size()!=input_count||!std::all_of(out.begin(),out.end(),[](float v){return std::isfinite(v);}))
            throw std::runtime_error("encode/decode geometry or finite check failed");
        if(eligible){
            // First capture anchors the phrase at origin+8. Future requests
            // identify the exact phase relative to that same anchor.
            const int initial=(int(effect.amount)-8%int(effect.amount))%int(effect.amount);
            last_phase_=phase>=0?phase:initial;
            cache_[last_phase_]=out;
        }
        return out;
    }
};
}
