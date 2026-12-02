/* Build within the pinned Opus target to inherit its exact internal ABI. */
#ifdef HAVE_CONFIG_H
#include "config.h"
#endif
#include "fargan_adapter.h"
#include "fargan.h"
#include "lpcnet.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct sound_fargan {
    LPCNetEncState *analysis;
    FARGANState synthesis;
    int primed;
};
sound_fargan *sound_fargan_create(void) {
    sound_fargan *s=calloc(1,sizeof(*s));
    if(!s)return NULL;
    s->analysis=lpcnet_encoder_create();
    if(!s->analysis){free(s);return NULL;}
    fargan_init(&s->synthesis);
    return s;
}
void sound_fargan_destroy(sound_fargan *s) {
    if(s){lpcnet_encoder_destroy(s->analysis);free(s);}
}
int sound_fargan_process(sound_fargan *s,const float *in,float *out) {
    if(!s||!in||!out)return 0;
    opus_int16 pcm[LPCNET_FRAME_SIZE];
    float features[NB_TOTAL_FEATURES];
    for(int i=0;i<LPCNET_FRAME_SIZE;++i){
        float x=isfinite(in[i])?in[i]:0.f;
        x=fmaxf(-1.f,fminf(1.f,x));
        pcm[i]=(opus_int16)lrintf(x*32767.f);
    }
    if(lpcnet_compute_single_frame_features(s->analysis,pcm,features,s->synthesis.arch)!=0)return 0;
    if(!s->primed){
        float warm[5*NB_FEATURES],zeros[FARGAN_CONT_SAMPLES]={0};
        for(int j=0;j<5;++j)memcpy(warm+j*NB_FEATURES,features,NB_FEATURES*sizeof(float));
        fargan_cont(&s->synthesis,zeros,warm);
        s->primed=1;
        memset(out,0,LPCNET_FRAME_SIZE*sizeof(float));
        return 1;
    }
    fargan_synthesize(&s->synthesis,out,features);
    for(int i=0;i<LPCNET_FRAME_SIZE;++i)out[i]=isfinite(out[i])?fmaxf(-1.f,fminf(1.f,out[i])):0.f;
    return 1;
}
