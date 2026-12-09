#include "framework/rave_protocol.hpp"
#include <cassert>
#include <cstdio>
using namespace sound_rave;
int main(){
 Request r;
 assert(valid(r));
 r.sample_rate=44100;assert(valid(r));
 r.sample_rate=22050;assert(!valid(r));
 r.sample_rate=48000;r.revision=1;assert(!valid(r));
 r.revision=version;r.latent[2]=4;assert(!valid(r));
 r.latent[2]=0;r.mix=0.5f;assert(valid(r));
 Reply reply;reply.sequence=7;reply.sample_rate=44100;
 assert(valid(reply,7,44100));assert(!valid(reply,7,48000));assert(!valid(reply,8,44100));
 std::puts("RAVE_PROTOCOL_PASS");
}
