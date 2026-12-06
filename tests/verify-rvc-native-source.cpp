#include "rvc_native_source.hpp"
#include <cassert>
#include <cmath>
#include <limits>
#include <cstdio>
int main(){
    float f[2]={0,100},noise[640]={},out[640]={};
    assert(rvc_source::generate(f,2,32000,1,0,noise,640,out));
    for(int i=0;i<320;++i)assert(out[i]==0);
    assert(std::abs(out[320]-std::tanh(.1f*std::sin(6.283185307f/320)))<1e-6f);
    assert(!rvc_source::generate(f,2,32000,1,0,noise,639,out));
    assert(!rvc_source::generate(f,2,22050,1,0,noise,640,out));
    f[0]=std::numeric_limits<float>::quiet_NaN();
    assert(!rvc_source::generate(f,2,32000,1,0,noise,640,out));
    f[0]=0;noise[639]=std::numeric_limits<float>::infinity();
    assert(!rvc_source::generate(f,2,32000,1,0,noise,640,out));
    puts("RVC_NATIVE_SOURCE PASS");
}
