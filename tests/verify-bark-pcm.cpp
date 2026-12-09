#include "bark-pcm.hpp"
#include <cassert>
#include <limits>
#include <vector>
#include <iostream>
int main(){
    std::vector<int16_t> out;
    const float clean[]={0,.25f,-.5f,.75f};
    assert(bark_pcm16(clean,4,out));
    assert((out==std::vector<int16_t>{0,8192,-16384,24575}));
    // Preserve the legacy float quantization exactly when no gain is needed.
    std::vector<float> sweep(65537);
    for(size_t i=0;i<sweep.size();++i)sweep[i]=float(i)/float(sweep.size()-1)*1.6f-.8f;
    assert(bark_pcm16(sweep.data(),int(sweep.size()),out));
    for(size_t i=0;i<sweep.size();++i)assert(out[i]==int16_t(std::lround(sweep[i]*32767)));
    const float hot[]={0,.75f,-1.5f,3.f};
    assert(bark_pcm16(hot,4,out));
    assert(out[3]<=29205 && out[3]>=29190);
    assert(std::abs(out[2]*2+out[3])<=2);
    assert(std::abs(out[1]*4-out[3])<=4);
    const float bad[]={.5f,std::numeric_limits<float>::infinity()};
    assert(!bark_pcm16(bad,2,out)&&out.empty());
    const float quiet[]={0,0,0};
    assert(!bark_pcm16(quiet,3,out)&&out.empty());
    assert(!bark_pcm16(nullptr,1,out));
    std::cout<<"BARK_PCM_CONTRACT_PASS\n";
}
