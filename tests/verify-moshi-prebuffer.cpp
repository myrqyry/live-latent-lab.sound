#include "framework/moshi-prebuffer.hpp"
#include <cassert>
#include <cstdio>
int main(){
    using stts::moshi_pair_prebuffer_ms;
    assert(moshi_pair_prebuffer_ms(0,0)==2600);
    assert(moshi_pair_prebuffer_ms(1000,400)==2600);
    assert(moshi_pair_prebuffer_ms(2000,2000)==2600);
    assert(moshi_pair_prebuffer_ms(2000,2500)==3000);
    assert(moshi_pair_prebuffer_ms(2000,4000)==4000);
    assert(moshi_pair_prebuffer_ms(40000,1)==2600);
    assert(stts::speech_boundary_wait_ms(false)==2000);
    // Measured paired reload was ~9 s, then up to 4 s of PCM.
    assert(stts::speech_boundary_wait_ms(true)==15000);
    puts("MOSHI_PREBUFFER_PASS=1");
}
