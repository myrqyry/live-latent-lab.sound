#include "engines/dac_codec.hpp"
#include <cmath>
#include <cstdio>
#include <chrono>
#include <numeric>
using namespace sound_dac;
int main(int argc,char**argv){
    if(argc!=2)return 2;
    Codec cache(argv[1],true), reference(argv[1],true,false);
    Vec input(8960);
    for(unsigned length=2;length<=8;++length){
        auto start=cache.stats();
        double hit_ms=0.; unsigned hits=0,materializations=0;
        for(int j=0;j<12;++j){
            for(size_t i=0;i<input.size();++i)
                input[i]=.15f*std::sin(6.283185307*(220+37*j)*i/24000.);
            auto expected=reference.process(input,2,{3,length,42},8*j-8);
            auto before=cache.stats();
            const auto t=std::chrono::steady_clock::now();
            auto out=cache.process_lazy(input.size(),[&]() -> const Vec& {++materializations;return input;},2,{3,length,42},8*j-8);
            auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
            if(out!=expected){std::fprintf(stderr,"PCM mismatch length=%u block=%d\n",length,j);return 3;}
            if(cache.stats().hits>before.hits){hit_ms+=ms;++hits;}
        }
        auto end=cache.stats();
        const auto phases=length/std::gcd(length,8u);
        if(end.encodes-start.encodes!=1||end.decodes-start.decodes!=phases||hits!=12-phases||materializations!=1)return 4;
        std::printf("DAC_FREEZE_CACHE length=%u encodes=%llu decodes=%llu hits=%u hit_mean_ms=%.6f equal=1\n",length,
           (unsigned long long)(end.encodes-start.encodes),(unsigned long long)(end.decodes-start.decodes),hits,hit_ms/hits);
        auto a=cache.process(input,2,{},88),b=reference.process(input,2,{},88);
        if(a!=b)return 5;
    }
    // Changing codebook count or jumping origin must capture new tokens.
    cache.process(input,2,{3,5,42},0);auto s=cache.stats();
    cache.process(input,1,{3,5,42},8);
    cache.process(input,1,{3,5,42},100);
    if(cache.stats().encodes!=s.encodes+2)return 6;
    std::puts("DAC_FREEZE_CACHE_PASS=1");
}
