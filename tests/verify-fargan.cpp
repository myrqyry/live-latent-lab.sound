#include "engines/fargan_adapter.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FARGAN FAIL %d %s\n",__LINE__,#x);return 1;}}while(0)
int main(){
    using P=std::unique_ptr<sound_fargan,decltype(&sound_fargan_destroy)>;
    P a(sound_fargan_create(),sound_fargan_destroy),b(sound_fargan_create(),sound_fargan_destroy);
    CHECK(a&&b);
    std::array<float,160> in{},x{},y{};
    double energy=0,delta=0;
    for(unsigned k=0;k<200;++k){
        for(unsigned i=0;i<160;++i){
            double t=(k*160+i)/16000.;
            in[i]=float((.18+.05*std::sin(t*8))*std::sin(t*900+3*std::sin(t*4))+.08*std::sin(t*1800)+.04*std::sin(t*2700));
        }
        CHECK(sound_fargan_process(a.get(),in.data(),x.data())&&sound_fargan_process(b.get(),in.data(),y.data()));
        CHECK(x==y);
        for(unsigned i=0;i<160;++i){CHECK(std::isfinite(x[i])&&std::abs(x[i])<=1.f);if(k>20){energy+=x[i]*x[i];delta+=(x[i]-in[i])*(x[i]-in[i]);}}
    }
    CHECK(energy>1&&delta>1);
    std::printf("FARGAN_CORE energy=%g difference=%g deterministic=1\n",energy,delta);
}
