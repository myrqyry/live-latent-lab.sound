#include "rvc_native_source.hpp"
extern "C" int rvc_generate(const float*f0,size_t frames,int rate,float weight,float bias,const float*noise,size_t samples,float*out){
    return rvc_source::generate(f0,frames,rate,weight,bias,noise,samples,out)?1:0;
}
