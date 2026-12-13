#include "framework/anira_stream.hpp"
#include "framework/fixed_delay_mono_pipeline.hpp"
#include <cstdio>
using namespace sound_anira;
int main(){
    StreamClock clock;
    if(clock.observe(1000000000,480,1))return 1;
    if(clock.observe(1010000000,480,1))return 2;
    if(!clock.observe(1250000000,480,1))return 3;
    if(!clock.observe(1100000000,480,1))return 4; // backward jump
    if(clock.observe(5000000000,480,2)||!clock.gap())return 5; // deliberate model change
    if(clock.observe(5010000000,480,2)||clock.gap())return 6;
    clock.reset();
    if(clock.observe(9000000000,480,2))return 7;
    stts::FixedDelayMonoPipeline p(frames,delay,frames,delay*4,delay*4,1.f/480,true);
    std::array<float,delay> l{},r{};l.fill(.5f);r.fill(-.25f);
    p.fail();p.process(l.data(),r.data(),delay,0);
    p.clear_dry_history();l.fill(0);r.fill(0);p.process(l.data(),r.data(),delay,0);
    for(unsigned i=0;i<delay;++i)if(l[i]||r[i])return 8;
    std::puts("ANIRA_CLOCK_PASS");
}
