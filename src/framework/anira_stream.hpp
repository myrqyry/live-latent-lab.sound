#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
namespace sound_anira {
constexpr unsigned rate=48000,frames=256,delay=4096;
constexpr uint32_t magic=0x31414e53;
// Audio-thread-owned timestamp tracking. An explicit config revision can
// revoke the old worker without faulting the newly prepared one. Dry history
// still clears on a real discontinuity, even during a config change.
class StreamClock {
    uint64_t expected_=0,revision_=0;
    bool gap_=false;
public:
    bool observe(uint64_t stamp,unsigned count,uint64_t revision) noexcept {
        gap_=expected_&&stamp&&(stamp>expected_?stamp-expected_:expected_-stamp)>80000000ULL;
        const bool fault=gap_&&revision==revision_;
        const uint64_t duration=uint64_t(count)*1000000000ULL/rate;
        expected_=stamp&&stamp<=std::numeric_limits<uint64_t>::max()-duration?stamp+duration:0;
        revision_=revision;
        return fault;
    }
    bool gap()const noexcept{return gap_;}
    void reset()noexcept{expected_=revision_=0;gap_=false;}
};
using Audio=std::array<std::array<float,frames>,2>;
struct Request {uint32_t tag=magic,sequence=0;Audio audio{};};
struct Reply {uint32_t tag=magic,sequence=0,latency=frames;Audio audio{};};
static_assert(sizeof(Request)==8+2*frames*sizeof(float));
static_assert(sizeof(Reply)==12+2*frames*sizeof(float));
static_assert(std::numeric_limits<float>::is_iec559);
inline bool finite(const Audio& a){for(auto& c:a)for(float v:c)if(!std::isfinite(v))return false;return true;}
inline bool valid(const Reply& r,uint32_t sequence){return r.tag==magic&&r.sequence==sequence&&r.latency==frames&&finite(r.audio);}
}
