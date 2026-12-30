// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// RVC stage-shedding tiers for Slack-Droop Progressive Hop Execution.
// Tier 2: full (retrieval blend + fresh pitch). Tier 1: retrieval
// bypassed. Tier 0: retrieval bypassed and pitch held/extrapolated
// for one hop (no RMVPE/FCPE pass). Every tier emits the exact same
// frame count and alignment; only refinement work is shed. Pure
// policy, worker thread only; never the OBS audio callback.
#include "framework/gpu-droop-bus.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>
namespace rvc_stream {

struct TierGovernor {
    double kp = 0.9;
    double ks = 1.2;
    double slack_target = 0.55;
    unsigned release_hops = 6;
    int tier = 2;
    unsigned healthy = 0;
    static int allowed_tier(double beta) noexcept {
        if (!std::isfinite(beta)) return 2;
        return beta >= 0.66 ? 2 : beta >= 0.33 ? 1 : 0;
    }
    int update(double bus, double slack) noexcept {
        const double beta = lll_gpu_droop::Governor::beta(bus, slack, kp, ks, slack_target);
        const int allowed = allowed_tier(beta);
        if (allowed < tier) {
            tier = allowed;  // fast attack
            healthy = 0;
        } else if (tier < allowed) {
            if (++healthy >= release_hops) {
                healthy = 0;
                ++tier;  // slow release, one tier at a time
            }
        } else {
            healthy = 0;
        }
        return tier;
    }
    void reset() noexcept { tier = 2; healthy = 0; }
};

// Shift the F0 contour by one hop and extrapolate the new tail from
// the last voiced slope, clamped to a sane ratio so a stale contour
// cannot run away. Unvoiced (0) frames stay unvoiced; if the tail
// was unvoiced the extrapolation is silence, not invented pitch.
inline void hold_pitch(std::vector<float>& f0, size_t step) {
    if (!step || step >= f0.size()) return;
    std::move(f0.begin() + step, f0.end(), f0.begin());
    const size_t n = f0.size();
    const float last = f0[n - step - 1];
    float slope = 0;
    if (last > 0) {
        for (size_t i = n - step - 1; i > 0; --i) {
            if (f0[i - 1] > 0) { slope = last / f0[i - 1]; break; }
        }
        slope = std::clamp(slope, 0.94f, 1.06f);
        if (!(slope > 0)) slope = 1;
    }
    float value = last;
    for (size_t i = n - step; i < n; ++i) {
        value = last > 0 ? std::clamp(value * slope, 40.f, 1200.f) : 0.f;
        f0[i] = value;
    }
}
} // namespace rvc_stream
