#include "framework/rave_midi.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace sound_rave;
int main(){
 MidiMapping m;
 assert(m.apply(0,20,127,0,20));
 assert(m.offset(0,3)==3.f);
 assert(!m.apply(1,20,0,0,20));
 assert(!m.apply(0,28,0,0,20));
 assert(m.apply(0,21,0,0,20));
 assert(m.offset(1,3)==-3.f);
 assert(m.apply(0,20,64,0,20));
 assert(m.offset(0,3)==0.f);
 assert(m.apply(0,22,127,0,20));
 assert(m.offset(2,1.25f)==1.25f);
 m.reset();
 assert(m.offset(2,3)==0.f);
 std::puts("RAVE_MIDI_MAPPING_PASS");
}
