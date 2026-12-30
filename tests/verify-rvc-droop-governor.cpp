#include "framework/rvc_droop_governor.hpp"
#include <cmath>
#include <iostream>
using namespace rvc_stream;
#define CHECK(c) do{if(!(c)){std::cerr<<__LINE__<<": "<<#c<<"\n";return 1;}}while(0)
int main(){
    TierGovernor g;
    CHECK(g.update(0,1.0)==2);
    CHECK(g.update(1.0,1.0)==0);
    g.reset();CHECK(g.tier==2);
    CHECK(g.update(0.5,1.0)==1);          // beta .55
    CHECK(g.update(1.0,0.0)==0);          // fast attack to 0
    for(int i=0;i<5;++i)CHECK(g.update(0,1.0)==0);
    CHECK(g.update(0,1.0)==1);            // slow release one tier
    for(int i=0;i<5;++i)CHECK(g.update(0,1.0)==1);
    CHECK(g.update(0,1.0)==2);
    CHECK(TierGovernor::allowed_tier(1.0)==2);
    CHECK(TierGovernor::allowed_tier(0.5)==1);
    CHECK(TierGovernor::allowed_tier(0.0)==0);
    // Pitch hold: shift + bounded extrapolation, unvoiced stays 0.
    std::vector<float> f0(120,0);for(size_t i=90;i<120;++i)f0[i]=100.f+float(i-90);
    hold_pitch(f0,15);
    CHECK(f0[104]==129.f);                // shifted
    CHECK(f0[105]>129.f&&f0[105]<145.f);  // extrapolated, clamped slope
    CHECK(f0[119]<=1200.f);
    std::vector<float> quiet(120,0);hold_pitch(quiet,15);
    for(float v:quiet)CHECK(v==0);
    std::vector<float> flat(120,220.f);hold_pitch(flat,15);
    for(float v:flat)CHECK(std::abs(v-220.f)<0.01f);
    std::cout<<"RVC_DROOP_GOVERNOR_PASS tiers pitch-hold\n";
}
