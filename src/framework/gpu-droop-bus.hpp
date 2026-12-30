// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// LLL GPU droop bus v1 (prototype, opt-in). A decay-on-read shared
// contention field: one 64-bit atomic word in a private mmap'd file in
// the runtime directory, packing (monotonic_ms:32, pressure_q16:32).
// Workers publish normalized hop utilization above a warning threshold
// and read an exponentially decayed pressure, so a crashed publisher
// cannot wedge the bus and no broker daemon exists. Worker threads
// only; never the OBS audio/render callback.
//
// Measured caveat (2026-12-29, RTX 2070 SUPER, DAC44 live window):
// RVQ quality 9->1 saves ~2.3ms of a ~55ms hop (decoder ~35ms,
// encoder ~18ms, latent ~0.3ms). Quality shedding alone is not a
// deadline rescue for DAC44; the bus signal is the reusable part.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
namespace lll_gpu_droop {

inline uint32_t monotonic_ms() noexcept {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint32_t(uint64_t(ts.tv_sec) * 1000 + uint64_t(ts.tv_nsec) / 1000000);
}
// Unsigned subtraction makes the 32-bit ms wrap (~49.7 days) harmless
// for deltas well under 2^31 ms.
inline double decayed_pressure(uint64_t word, uint32_t now_ms, double tau_ms = 250.0) noexcept {
    const uint32_t stored_ms = uint32_t(word >> 32);
    const double pressure = double(uint32_t(word & 0xffff)) / 65535.0;
    if (pressure <= 0) return 0;
    const double dt = double(uint32_t(now_ms - stored_ms));
    if (dt > 8 * tau_ms) return 0;
    return pressure * std::exp(-dt / tau_ms);
}
inline uint64_t pack(uint32_t now_ms, double pressure) noexcept {
    const double p = std::clamp(pressure, 0.0, 1.0);
    return (uint64_t(now_ms) << 32) | uint64_t(std::lround(p * 65535.0));
}
// Utilization above warn maps linearly to pressure in [0,1].
inline double pressure_for_utilization(double utilization, double warn = 0.70) noexcept {
    if (!std::isfinite(utilization) || utilization <= warn) return 0;
    return std::clamp((utilization - warn) / (1.0 - warn), 0.0, 1.0);
}

class DroopBus {
    uint64_t *word_ = nullptr;
    void *map_ = nullptr;
    static constexpr size_t map_bytes = 64;
public:
    DroopBus() = default;
    DroopBus(const DroopBus &) = delete;
    DroopBus &operator=(const DroopBus &) = delete;
    ~DroopBus() { close(); }
    void close() noexcept {
        if (map_) munmap(map_, map_bytes);
        map_ = nullptr;
        word_ = nullptr;
    }
    bool open() noexcept {
        if (word_) return true;
        const char *dir = std::getenv("LLL_GPU_INIT_LOCK_DIR");
        if (!dir || !*dir) dir = std::getenv("XDG_RUNTIME_DIR");
        const std::string fallback = "/run/user/" + std::to_string(geteuid());
        if (!dir || !*dir) dir = fallback.c_str();
        if (*dir != '/') return false;
        const int root = ::open(dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (root < 0) return false;
        struct stat st {};
        if (fstat(root, &st) || st.st_uid != geteuid() || (st.st_mode & 0077)) {
            ::close(root);
            return false;
        }
        const int fd = openat(root, "lll-gpu-droop-v1.shm",
                              O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
        ::close(root);
        if (fd < 0) return false;
        bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == geteuid() &&
                  st.st_nlink == 1 && !(st.st_mode & 0077);
        // Two creators may race here; truncating to the same size is
        // idempotent. Any other pre-existing size is not our file.
        if (ok && st.st_size == 0) ok = ftruncate(fd, map_bytes) == 0;
        if (ok) ok = fstat(fd, &st) == 0 && st.st_size == off_t(map_bytes);
        void *map = ok ? mmap(nullptr, map_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)
                       : MAP_FAILED;
        ::close(fd);
        if (map == MAP_FAILED) return false;
        map_ = map;
        word_ = static_cast<uint64_t *>(map);
        return true;
    }
    bool ready() const noexcept { return word_ != nullptr; }
    double read(uint32_t now_ms = monotonic_ms()) const noexcept {
        if (!word_) return 0;
        return decayed_pressure(__atomic_load_n(word_, __ATOMIC_ACQUIRE), now_ms);
    }
    // Publish max(decayed stored, pressure); never lowers a fresher
    // peer's signal. Bounded CAS retries; dropping a publish is fine,
    // the next hop republishes.
    void publish(double pressure, uint32_t now_ms = monotonic_ms()) noexcept {
        if (!word_ || pressure <= 0) return;
        uint64_t current = __atomic_load_n(word_, __ATOMIC_ACQUIRE);
        for (int attempt = 0; attempt < 8; ++attempt) {
            // A stale-timestamp publish must not clobber a fresher peer.
            if (uint32_t(now_ms - uint32_t(current >> 32)) > 0x80000000u) return;
            const double merged = std::max(decayed_pressure(current, now_ms), pressure);
            const uint64_t next = pack(now_ms, merged);
            if (__atomic_compare_exchange_n(word_, &current, next, false,
                                            __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
                return;
        }
    }
};

// Pure progressive governor: bus pressure + local slack -> refinement
// budget beta in [0,1]; quality drops immediately (fast attack) and
// recovers one half-book per release_hops healthy hops (slow release,
// anti-pumping). Quality is in DAC44 units: 100..900 in 50 steps.
struct Governor {
    double kp = 0.9;          // bus pressure gain
    double ks = 1.2;          // slack deficit gain
    double slack_target = 0.55;
    unsigned release_hops = 6;
    uint32_t effective = 900;
    unsigned healthy = 0;
    static double beta(double bus, double slack, double kp, double ks, double target) noexcept {
        const double deficit = std::max(0.0, target - std::clamp(slack, 0.0, 1.0));
        return std::clamp(1.0 - kp * std::clamp(bus, 0.0, 1.0) - ks * deficit, 0.0, 1.0);
    }
    uint32_t update(uint32_t user_quality, double bus, double slack) noexcept {
        user_quality = std::clamp(user_quality, 100u, 900u);
        const double b = beta(bus, slack, kp, ks, slack_target);
        const uint32_t floor_q = 100;
        const uint32_t allowed = floor_q + uint32_t(std::lround(
            double(user_quality - floor_q) * b / 50.0)) * 50;
        if (allowed < effective) {
            effective = allowed;  // fast attack
            healthy = 0;
        } else if (effective < user_quality) {
            if (++healthy >= release_hops) {
                healthy = 0;
                effective = std::min(user_quality, effective + 50);
            }
        } else {
            healthy = 0;
        }
        if (effective > user_quality) effective = user_quality;
        return effective;
    }
    void reset(uint32_t user_quality) noexcept {
        effective = std::clamp(user_quality, 100u, 900u);
        healthy = 0;
    }
};
} // namespace lll_gpu_droop
