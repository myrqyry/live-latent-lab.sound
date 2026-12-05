#pragma once
#include "framework/rvc_streaming_geometry.hpp"
#include <cuda_runtime_api.h>
#include <string>
namespace rvc_stream {
inline void device_check(cudaError_t error){if(error!=cudaSuccess)throw std::runtime_error(std::string("RVC CUDA bridge: ")+cudaGetErrorString(error));}
template<class T>class DeviceBuffer{
    T* p_=nullptr;size_t n_;
public:
    explicit DeviceBuffer(size_t n):n_(n){device_check(cudaMalloc(reinterpret_cast<void**>(&p_),n*sizeof(T)));}
    ~DeviceBuffer(){if(p_)cudaFree(p_);}
    DeviceBuffer(const DeviceBuffer&)=delete;DeviceBuffer&operator=(const DeviceBuffer&)=delete;
    T* data(){return p_;}size_t size()const{return n_;}
    void upload(const T*p){device_check(cudaMemcpy(p_,p,n_*sizeof(T),cudaMemcpyHostToDevice));}
    void download(T*p){device_check(cudaMemcpy(p,p_,n_*sizeof(T),cudaMemcpyDeviceToHost));}
};
void device_expand(const float*,float*,int*);
void device_crop(const float*,float*,int*,size_t,size_t);
class DeviceBridge{
    const Region r_=region(context,hop);
    DeviceBuffer<float> features_{59*768},phone_{context*768},latent_{latent_channels*context},slice_{latent_channels*(r_.end-r_.begin)};
    DeviceBuffer<int> bad_{1};
    void prepare(){device_check(cudaMemset(bad_.data(),0,sizeof(int)));}
    void validate(){int flag=0;bad_.download(&flag);if(flag)throw std::runtime_error("Nonfinite RVC device tensor");}
public:
    size_t frames()const{return r_.end-r_.begin;}
    float* features(){return features_.data();}float* phone(){return phone_.data();}
    float* latent(){return latent_.data();}float* slice(){return slice_.data();}
    void expand_features(){prepare();device_expand(features(),phone(),bad_.data());validate();}
    void slice_latent(){prepare();device_crop(latent(),slice(),bad_.data(),r_.begin,frames());validate();}
    // Explicit test utilities, not used by the inference path.
    void upload_features(const float*p){features_.upload(p);}void download_phone(float*p){phone_.download(p);}
    void upload_latent(const float*p){latent_.upload(p);}void download_slice(float*p){slice_.download(p);}
};
}
