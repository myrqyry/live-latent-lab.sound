#include "framework/tts-barge-in.hpp"
#include <cassert>
#include <cstdio>
int main(){
    stts::BargeIn gate;
    // Attach to an existing partial: baseline, never interrupt.
    assert(!gate.observe(true,3,9,true));
    assert(!gate.observe(true,3,10,true));
    assert(!gate.observe(true,4,11,false));
    assert(gate.observe(true,4,12,true));
    assert(!gate.observe(true,4,13,true));
    assert(!gate.observe(true,5,14,false));
    assert(gate.observe(true,5,15,true));
    assert(!gate.observe(false,5,15,false));
    assert(!gate.observe(true,5,16,true));
    assert(!gate.observe(true,5,17,true));
    assert(!gate.observe(true,6,18,false));
    assert(gate.observe(true,6,19,true));
    // Discarded phrase: no partial, then a genuinely new revision.
    assert(!gate.observe(true,6,19,false));
    assert(!gate.observe(true,6,19,true));
    assert(gate.observe(true,6,20,true));
    assert(!gate.observe(true,0,1,true)); // producer sequence rollback
    gate.reset();
    assert(!gate.observe(true,0,0,false));
    assert(gate.observe(true,0,1,true));
    puts("SOUND_TTS_BARGE_POLICY_PASS=1");
}
