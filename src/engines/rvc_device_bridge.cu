#include "rvc_device_bridge.hpp"
#include <cuda_runtime.h>
namespace rvc_stream {
__global__ void expand_kernel(const float* h,float* phone,int* bad){
    size_t i=blockIdx.x*blockDim.x+threadIdx.x;
    if(i>=context*768)return;
    const size_t row=(i/768)/2;
    float v=h[(row<58?row:58)*768+i%768];
    if(!isfinite(v))atomicExch(bad,1);
    phone[i]=v;
}
__global__ void crop_kernel(const float*z,float* slice,int*bad,size_t begin,size_t n){
    size_t i=blockIdx.x*blockDim.x+threadIdx.x;
    if(i>=latent_channels*context)return;
    float v=z[i];if(!isfinite(v))atomicExch(bad,1);
    size_t t=i%context;
    if(t>=begin&&t<begin+n)slice[(i/context)*n+t-begin]=v;
}
void device_expand(const float*h,float*phone,int*bad){
    expand_kernel<<<(context*768+255)/256,256>>>(h,phone,bad);device_check(cudaGetLastError());
}
void device_crop(const float*z,float*slice,int*bad,size_t begin,size_t n){
    crop_kernel<<<(latent_channels*context+255)/256,256>>>(z,slice,bad,begin,n);device_check(cudaGetLastError());
}
}
