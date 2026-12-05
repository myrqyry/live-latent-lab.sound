#include "framework/rvc_streaming_host.hpp"
#include <cassert>
#include <iostream>
#include <cmath>
int main(){using namespace rvc_stream;for(size_t rate:{44100,48000}){
    HostBridge b(rate);const auto n=rate*15/100,skip=rate*6/100;std::vector<float> l(n),r(n),v(pcm_out,0.25f);
    for(size_t i=0;i<n;++i)l[i]=r[i]=.2f*std::sin(6.28318530718*220*i/rate);
    auto& input=b.capture(l.data(),r.data());assert(input.size()==pcm_in);auto first=b.render(v);assert(first.size()==n-skip);auto second=b.render(v);assert(second.size()==n);assert(std::abs(second.back()-.25f)<.0001f);
    b.reset();assert(b.render(v).size()==n-skip);
    // 40 kHz -> host: persistent history must reproduce steady DC across boundaries.
    for(int k=0;k<20;++k){auto y=b.render(v);assert(y.size()==n);for(float x:y)assert(std::abs(x-.25f)<.0001f);}
    // Check the phase of consecutive rational blocks against one continuous
    // signal, then reject a tone above the 16 kHz output Nyquist frequency.
    BlockResampler res(n,pcm_in);double error=0,alias=0;size_t count=0;
    for(size_t k=0;k<3;++k){for(size_t i=0;i<n;++i)l[i]=.3f*std::sin(6.28318530718*317*(k*n+i)/rate);
        const auto& y=res.run(l.data(),n);if(k)for(size_t i=0;i<y.size();++i){double expected=.3*std::sin(6.28318530718*317*(double(k*n)+double(i)*rate/16000-25)/rate);error+=std::pow(y[i]-expected,2);++count;}}
    assert(std::sqrt(error/count)<.001);
    res.reset();count=0;for(size_t k=0;k<3;++k){for(size_t i=0;i<n;++i)l[i]=.3f*std::sin(6.28318530718*12000*(k*n+i)/rate);const auto&y=res.run(l.data(),n);if(k)for(float x:y){alias+=x*x;++count;}}
    assert(std::sqrt(alias/count)<.005);
    std::cout<<"RVC_HOST rate="<<rate<<" hop="<<n<<" first="<<n-skip<<" PASS\n";
}}
