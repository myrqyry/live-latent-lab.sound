#define _GNU_SOURCE
#include "meanvc2-reference-wav.h"
#include <assert.h>
#include <math.h>
static void put16(unsigned char *p,unsigned n){p[0]=n;p[1]=n>>8;}
static void put32(unsigned char *p,unsigned n){put16(p,n);put16(p+2,n>>16);}
int main(void){
    char path[]="/tmp/mvc2-wav-test-XXXXXX";
    int fd=mkstemp(path);assert(fd>=0);close(fd);
    unsigned char b[60]={0};
    memcpy(b,"RIFF",4);put32(b+4,52);memcpy(b+8,"WAVEfmt ",8);
    put32(b+16,16);put16(b+20,1);put16(b+22,2);put32(b+24,32000);
    put32(b+28,128000);put16(b+32,4);put16(b+34,16);
    memcpy(b+36,"data",4);put32(b+40,16);
    for(unsigned i=0;i<4;++i){put16(b+44+i*4,16384);put16(b+46+i*4,i<2?0:16384);}
    FILE *f=fopen(path,"wb");assert(f);assert(fwrite(b,1,sizeof b,f)==sizeof b);fclose(f);
    size_t count=0;float *v=mvc2_read_reference_wav(path,&count);
    assert(v&&count==2&&fabsf(v[0]-.25f)<1e-6f&&fabsf(v[1]-.5f)<1e-6f);free(v);
    put32(b+40,17);f=fopen(path,"wb");assert(f);assert(fwrite(b,1,sizeof b,f)==sizeof b);fclose(f);
    assert(!mvc2_read_reference_wav(path,&count)&&count==0);
    put32(b+40,16);memset(b+44,0,16);
    f=fopen(path,"wb");assert(f);assert(fwrite(b,1,sizeof b,f)==sizeof b);fclose(f);
    assert(!mvc2_read_reference_wav(path,&count)&&count==0);
    unlink(path);puts("MVC2_REFERENCE_WAV_PASS=1");
}
