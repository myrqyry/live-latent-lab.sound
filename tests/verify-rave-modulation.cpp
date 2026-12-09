#include "framework/rave_modulation.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace sound_rave;
int main(){
 Lfo lfo;
 assert(lfo.offset(0,0,1,48000,12000)==0);
 assert(std::abs(lfo.offset(1,1,1,48000,12000))<1e-6);
 assert(std::abs(lfo.offset(1,1,1,48000,12000)-1)<1e-6);
 assert(std::abs(lfo.offset(1,1,1,48000,12000))<1e-6);
 assert(std::abs(lfo.offset(1,1,1,48000,12000)+1)<1e-6);
 lfo.reset();
 assert(std::abs(lfo.offset(2,1,1,44100,11025)+1)<1e-6);
 assert(std::abs(lfo.offset(2,1,1,44100,11025))<1e-6);
 assert(std::abs(lfo.offset(2,1,1,44100,11025)-1)<1e-6);
 assert(modulated_latent(2.9f,1)==3.f);
 assert(modulated_latent(-2.9f,-1)==-3.f);
 std::puts("RAVE_LFO_PASS");
}
