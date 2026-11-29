#pragma once
// Only include in isolated native worker/test. Never link libcodec into OBS.
#include <codec.h>
#include "framework/dac_tokens.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>
namespace sound_dac {
using Vec=std::vector<float>;
class Codec {
    TokenEditor editor_;
public:
    codec_model* model=nullptr;
    codec_context* ctx=nullptr;
    Codec(const char* path,bool gpu){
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
    Vec process(const Vec&input,int n_q=0,TokenEffect effect={},int64_t origin=0){
        if(input.empty()||input.size()%320||input.size()>24000*60||
           (n_q!=0&&n_q!=1&&n_q!=2))throw std::invalid_argument("Invalid DAC input geometry");

        codec_audio audio{input.data(),int(input.size()),24000,1,CODEC_PCM_TYPE_F32};
        auto ep=codec_encode_default_params();ep.n_threads=4;if(n_q>0)ep.n_q=n_q;
        auto dp=codec_decode_default_params();dp.n_threads=4;if(n_q>0)dp.n_q=n_q;
        codec_token_buffer t{};codec_pcm_buffer p{};
        struct Buffers{codec_token_buffer& t;codec_pcm_buffer& p;~Buffers(){codec_pcm_buffer_free(&p);codec_token_buffer_free(&t);}} buffers{t,p};
        auto a=codec_encode(ctx,&audio,&t,ep);
        if(a!=CODEC_STATUS_SUCCESS||t.n_frames!=int(input.size()/320)||
            t.n_q!=(n_q>0?n_q:2)||t.n_tokens!=t.n_frames*t.n_q||
            t.hop_size!=320||t.sample_rate!=24000||t.codebook_size!=codec_model_codebook_size(model)||
            !editor_.apply(t.data,size_t(t.n_tokens),t.n_frames,t.n_q,t.codebook_size,origin,effect))
            throw std::runtime_error("Invalid DAC token buffer or edit");
        auto b=codec_decode(ctx,&t,&p,dp);
        if(b!=CODEC_STATUS_SUCCESS||p.n_samples!=int(input.size())-8)std::fprintf(stderr,"geometry input=%zu encode=%d decode=%d samples=%d frames=%d hop=%d nq=%d rate=%d error=%s\n",input.size(),int(a),int(b),p.n_samples,t.n_frames,t.hop_size,t.n_q,p.sample_rate,codec_get_last_error(ctx));
        Vec out;
        if(b==CODEC_STATUS_SUCCESS&&t.n_q==(n_q>0?n_q:2)&&p.data&&p.n_samples==int(input.size())-8&&p.sample_rate==24000&&p.n_channels==1)
            out.assign(p.data,p.data+p.n_samples);
        if(!out.empty())out.resize(input.size(),0.f); // only discarded right context for stitched output
        if(out.size()!=input.size()||!std::all_of(out.begin(),out.end(),[](float v){return std::isfinite(v);}))
            throw std::runtime_error("encode/decode geometry or finite check failed");
        return out;
    }
};
}
