#pragma once
#include <cstdint>
#include <cstddef>
#include "dac_tokens.hpp"
namespace sound_dac {
// Versioned local protocol, little-endian IEEE float. Fixed 48 kHz
// host-rate mono windows, 24 kHz codec, 106.667 ms emission cadence.
inline constexpr uint32_t magic=0x44414333;
inline constexpr size_t hop=5120,context=5120,overlap=2560;
inline constexpr size_t window=hop+context*2+overlap;
inline constexpr size_t first=window-context,delay=19200;
struct Request {uint32_t magic,sequence,frames,codebooks,mode,amount,seed;};
struct Reply {uint32_t magic,sequence,status,frames;};
static_assert(sizeof(Request)==28&&sizeof(Reply)==16);
inline bool valid(const Request&r){return r.magic==magic&&r.sequence&&r.frames==window&&(r.codebooks==1||r.codebooks==2)&&valid_effect({r.mode,r.amount,r.seed});}
}
