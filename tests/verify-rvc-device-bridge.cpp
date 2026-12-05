#include "engines/rvc_device_bridge.hpp"
#include <cassert>
#include <iostream>
#include <limits>
int main(){using namespace rvc_stream;
 DeviceBridge b;
 std::vector<float> h(59*768),z(latent_channels*context),phone(context*768),slice(latent_channels*b.frames());
 for(size_t i=0;i<h.size();++i)h[i]=float(i%997)/997;
 for(size_t i=0;i<z.size();++i)z[i]=float(i%311)/311;
 b.upload_features(h.data());b.expand_features();b.download_phone(phone.data());
 for(size_t i=0;i<phone.size();++i)assert(phone[i]==h[std::min<size_t>((i/768)/2,58)*768+i%768]);
 b.upload_latent(z.data());b.slice_latent();b.download_slice(slice.data());auto r=region(context,hop);
 for(size_t i=0;i<slice.size();++i)assert(slice[i]==z[(i/b.frames())*context+r.begin+i%b.frames()]);
 h.back()=std::numeric_limits<float>::quiet_NaN();b.upload_features(h.data());bool rejected=false;try{b.expand_features();}catch(const std::runtime_error&){rejected=true;}assert(rejected);
 z[0]=std::numeric_limits<float>::infinity();b.upload_latent(z.data());rejected=false;try{b.slice_latent();}catch(const std::runtime_error&){rejected=true;}assert(rejected); // also validate cropped-out values
 h.back()=.1f;b.upload_features(h.data());b.expand_features();b.download_phone(phone.data());assert(phone.back()==.1f);
 std::cout<<"RVC_DEVICE_BRIDGE PASS\n";
}
