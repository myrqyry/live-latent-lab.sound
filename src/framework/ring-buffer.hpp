#pragma once
#include "../runtime/spsc-ring.hpp"

namespace stts {
// Keep Sound's runtime-sized capacity, drop-newest and stopped-reset API.
// Epoch coordination and wet/dry delay remain with the pipeline owners.
class RingBuffer : public starter::runtime::DynamicSpscRing<float> {
public:
    explicit RingBuffer(size_t requested_samples)
        : starter::runtime::DynamicSpscRing<float>(requested_samples) {}
    void reset() noexcept { reset_stopped(); }
};
}
