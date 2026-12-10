#pragma once
/* Bounded local PCM16 WAV reader for user-selected reference recordings.
 * No shell, decoder subprocess, network or temporary audio files. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

static uint16_t mvc2_u16(const unsigned char *p) {
    return (uint16_t)(p[0]|((uint16_t)p[1]<<8));
}
static uint32_t mvc2_u32(const unsigned char *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static float mvc2_mono(const unsigned char *p,unsigned channels) {
    int sum=0;
    for(unsigned c=0;c<channels;++c) {
        uint16_t v=mvc2_u16(p+2*c);
        sum+=(int)v-(v>=32768?65536:0);
    }
    return (float)sum/(32768.f*channels);
}
static float *mvc2_read_reference_wav(const char *path,size_t *count) {
    *count=0;
    int fd=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    if(fd<0)return NULL;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<44||st.st_size>24*1024*1024) {
        close(fd);return NULL;
    }
    FILE *f=fdopen(fd,"rb");
    if(!f){close(fd);return NULL;}
    size_t n=(size_t)st.st_size;
    unsigned char *b=(unsigned char*)malloc(n);
    if(!b||fread(b,1,n,f)!=n||fgetc(f)!=EOF){free(b);fclose(f);return NULL;}
    fclose(f);
    unsigned channels=0,rate=0;
    const unsigned char *data=NULL;
    size_t bytes=0;
    float *out=NULL;
    if(memcmp(b,"RIFF",4)||memcmp(b+8,"WAVE",4)||mvc2_u32(b+4)!=n-8)goto done;
    size_t pos=12;
    while(pos+8<=n) {
        const unsigned char *tag=b+pos;
        size_t len=mvc2_u32(tag+4);pos+=8;
        if(len>n-pos)goto done;
        if(!memcmp(tag,"fmt ",4)){
            if(rate||len<16||mvc2_u16(b+pos)!=1||mvc2_u16(b+pos+14)!=16)goto done;
            channels=mvc2_u16(b+pos+2);rate=mvc2_u32(b+pos+4);
            if(channels<1||channels>2||rate<8000||rate>48000||
               mvc2_u16(b+pos+12)!=channels*2||mvc2_u32(b+pos+8)!=rate*channels*2)goto done;
        }else if(!memcmp(tag,"data",4)){
            if(data)goto done;
            data=b+pos;bytes=len;
        }
        pos+=len;
        if(len&1){if(pos==n)goto done;++pos;}
    }
    if(pos!=n||!rate||!data||!bytes||bytes%(channels*2))goto done;
    size_t frames=bytes/(channels*2);
    if(frames>rate*120u)goto done;
    size_t samples=frames*16000u/rate;
    if(!samples)goto done;
    out=(float*)malloc(samples*sizeof(float));
    if(!out)goto done;
    int audible=0;
    for(size_t i=0;i<samples;++i){
        double start=(double)i*rate/16000.0;
        size_t a=(size_t)start;
        if(rate>=16000){
            /* Area average downsampling attenuates high-frequency aliasing. */
            double end=(double)(i+1)*rate/16000.0,sum=0;
            if(end>frames)end=frames;
            for(size_t j=a;j<frames&&(double)j<end;++j){
                double lo=start>j?start:j,hi=end<j+1?end:j+1;
                sum+=(hi-lo)*mvc2_mono(data+j*channels*2,channels);
            }
            out[i]=(float)(sum/(end-start));
        }else{
            size_t next=a+1<frames?a+1:a;
            float fraction=(float)(start-a);
            out[i]=(1-fraction)*mvc2_mono(data+a*channels*2,channels)+
                fraction*mvc2_mono(data+next*channels*2,channels);
        }
        if(out[i]!=0.f)audible=1;
    }
    if(!audible){free(out);out=NULL;}else *count=samples;
done:
    free(b);return out;
}
