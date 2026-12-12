// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
namespace stts {
// Estimate deficit over a 10-second planning horizon. Not a guarantee
// of continuous generation; starvation still fails rather than hiding gaps.
inline unsigned moshi_pair_prebuffer_ms(uint64_t audio_ms,uint64_t elapsed_ms){
    if(audio_ms<800||elapsed_ms<500||audio_ms>=elapsed_ms)return 2600;
    const auto deficit=10000*(elapsed_ms-audio_ms)/elapsed_ms;
    return unsigned(std::clamp<uint64_t>(1000+deficit,2600,4000));
}
}
