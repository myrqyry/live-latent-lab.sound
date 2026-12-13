#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
namespace sound_anira {
constexpr unsigned rate=48000,frames=256,delay=4096;
constexpr uint32_t magic=0x31414e53;
using Audio=std::array<std::array<float,frames>,2>;
struct Request {uint32_t tag=magic,sequence=0;Audio audio{};};
struct Reply {uint32_t tag=magic,sequence=0,latency=frames;Audio audio{};};
static_assert(sizeof(Request)==8+2*frames*sizeof(float));
static_assert(sizeof(Reply)==12+2*frames*sizeof(float));
static_assert(std::numeric_limits<float>::is_iec559);
inline bool finite(const Audio& a){for(auto& c:a)for(float v:c)if(!std::isfinite(v))return false;return true;}
inline bool valid(const Reply& r,uint32_t sequence){return r.tag==magic&&r.sequence==sequence&&r.latency==frames&&finite(r.audio);}
}
