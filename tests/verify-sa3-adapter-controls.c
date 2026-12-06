/* Real-model probe for the v0.2.8 extended adapter ABI. Test-only adapter. */
#include "libsa3_v1.h"
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); goto done; } } while(0)
static double delta(const float* a,const float* b,size_t n) {
    double sum=0; for(size_t i=0;i<n;i++){double d=a[i]-b[i];sum+=d*d;} return sqrt(sum/n);
}
int main(int argc,char** argv) {
    if(argc!=4)return 2;
    void* lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if(!lib){fprintf(stderr,"%s\n",dlerror());return 2;}
    const sa3_api_v1* (*get)(uint32_t)=(const sa3_api_v1*(*)(uint32_t))dlsym(lib,"sa3_get_api");
    const sa3_api_v1* api=get?get(SA3_ABI_VERSION_1):NULL;
    if(!api||api->size<offsetof(sa3_api_v1,scheduled_adapter_init)+sizeof(api->scheduled_adapter_init)||!api->filtered_adapter_init||!api->scheduled_adapter_init){dlclose(lib);return 3;}
    sa3_context* ctx=NULL; sa3_result_v1 out={.size=sizeof out};api->result_init(&out);
    sa3_error_v1 err={.size=sizeof err};api->error_init(&err);
    sa3_context_config_v1 cfg={.size=sizeof cfg};api->context_config_init(&cfg);
    cfg.models_dir=argv[2];cfg.variant="small-music";cfg.dit_encoding="q4_k_m";cfg.text_encoder_encoding="f16";cfg.autoencoder_encoding="f16";cfg.device="gpu:CUDA0";
    float* pcm[5]={0};const size_t n=2*4*44100;int ok=0;
    CHECK(api->context_create(&cfg,&ctx,&err)==SA3_STATUS_OK_V1);
    sa3_request_v1 req={.size=sizeof req};api->request_init(&req);
    req.prompt="warm toy keyboard melody and drums";req.duration_seconds=4;req.steps=8;req.seed=42;req.cfg_scale=1;req.residency=SA3_RESIDENCY_FRUGAL_V1;
    sa3_scheduled_adapter_v1 ad={0};ad.filtered.adapter.size=sizeof ad;api->scheduled_adapter_init(&ad);
    ad.filtered.adapter.path_or_name=argv[3];ad.filtered.adapter.strength=1;
    /* Baseline, identical repeat, full adapter, excluded sole tensor, low-noise adapter. */
    for(int i=0;i<5;i++){
        req.adapters=i<2?NULL:&ad.filtered.adapter;req.adapter_count=i<2?0:1;req.adapter_stride=sizeof ad;
        ad.filtered.layer_filter=i==3?"dit.0.self.qkv":NULL;ad.sigma_min=0;ad.sigma_max=i==4?.5f:1;
        CHECK(api->generate(ctx,&req,&out,&err)==SA3_STATUS_OK_V1);
        CHECK(out.samples&&out.n_channels==2&&out.sample_rate==44100&&out.n_samples==n/2&&out.layout==SA3_AUDIO_PLANAR_V1);
        pcm[i]=malloc(n*sizeof(float));CHECK(pcm[i]);
        double power=0;for(size_t k=0;k<n;k++){CHECK(isfinite(out.samples[k]));power+=(double)out.samples[k]*out.samples[k];}
        CHECK(power/n>1e-8);memcpy(pcm[i],out.samples,n*sizeof(float));api->result_free(&out);api->result_init(&out);
    }
    const double repeat=delta(pcm[0],pcm[1],n),full=delta(pcm[0],pcm[2],n),excluded=delta(pcm[0],pcm[3],n),scheduled=delta(pcm[2],pcm[4],n);
    printf("SA3_ADAPTER_CONTROL_DELTA repeat=%.9g full=%.9g excluded=%.9g scheduled=%.9g\n",repeat,full,excluded,scheduled);
    CHECK(full>fmax(1e-7,repeat*4));CHECK(excluded<=fmax(1e-6,repeat*4));CHECK(scheduled>fmax(1e-7,repeat*4));
    ad.sigma_min=.8f;ad.sigma_max=.2f;
    CHECK(api->generate(ctx,&req,&out,&err)==SA3_STATUS_INVALID_ARGUMENT_V1);CHECK(!out.samples);
    ok=1;
done:
    if(!ok)fprintf(stderr,"SA3: %s\n",err.message);
    api->result_free(&out);for(int i=0;i<5;i++)free(pcm[i]);if(ctx)api->context_destroy(ctx);dlclose(lib);
    printf("SA3_ADAPTER_CONTROLS_PASS=%d\n",ok);return ok?0:1;
}
