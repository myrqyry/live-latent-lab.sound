#include "gpu-droop-bus.hpp"
#include <cmath>
#include <filesystem>
#include <iostream>
#include <sys/wait.h>
using namespace lll_gpu_droop;
namespace fs = std::filesystem;
#define CHECK(c) do { if (!(c)) { std::cerr << __LINE__ << ": " << #c << "\n"; return 1; } } while (false)
int main() {
    // Pure decay/pack/wrap math.
    CHECK(decayed_pressure(pack(1000, 1.0), 1000) > 0.99);
    CHECK(decayed_pressure(pack(1000, 1.0), 1250) > 0.35 && decayed_pressure(pack(1000, 1.0), 1250) < 0.39);
    CHECK(decayed_pressure(pack(1000, 1.0), 1000 + 5000) == 0);
    CHECK(decayed_pressure(pack(0xfffff000u, 1.0), 0xfffff000u + 250u) > 0.35);
    CHECK(pressure_for_utilization(0.70) == 0);
    CHECK(pressure_for_utilization(1.0) == 1.0);
    CHECK(pressure_for_utilization(0.85) > 0.49 && pressure_for_utilization(0.85) < 0.51);
    // Governor: fast attack, slow release, user ceiling.
    Governor g;
    CHECK(g.update(900, 0, 1.0) == 900);
    CHECK(g.update(900, 1.0, 1.0) <= 200);
    uint32_t q = g.effective;
    for (int i = 0; i < 5; ++i) CHECK(g.update(900, 0, 1.0) == q);
    CHECK(g.update(900, 0, 1.0) == q + 50);
    CHECK(g.update(300, 0, 1.0) <= 300);
    Governor slack_g;
    CHECK(slack_g.update(900, 0, 0.0) < 900);
    // Shared file: secure creation, cross-process publish/read, decay.
    char path[] = "/tmp/lll-gpu-droop-test-XXXXXX";
    CHECK(mkdtemp(path));
    struct Temp { fs::path path; ~Temp() { std::error_code ec; fs::remove_all(path, ec); } } temp{path};
    CHECK(setenv("LLL_GPU_INIT_LOCK_DIR", path, 1) == 0);
    DroopBus bus;
    CHECK(bus.open() && bus.ready());
    CHECK(bus.read() == 0);
    auto child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        DroopBus peer;
        if (!peer.open()) _exit(2);
        peer.publish(0.8);
        _exit(0);
    }
    int status = 0;
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    const double seen = bus.read();
    CHECK(seen > 0.7 && seen <= 0.8);
    // A lower publish never lowers a fresher peer signal.
    bus.publish(0.1);
    CHECK(bus.read() > 0.7);
    // Crash recovery is decay: an old timestamp reads as no pressure.
    bus.publish(1.0, monotonic_ms() - 10000);
    CHECK(bus.read() > 0.7);  // merged with the still-fresh stored value
    const auto file = temp.path / "lll-gpu-droop-v1.shm";
    CHECK(fs::is_regular_file(file));
    CHECK((fs::status(file).permissions() & fs::perms::group_all) == fs::perms::none);
    CHECK(setenv("LLL_GPU_INIT_LOCK_DIR", "relative", 1) == 0);
    DroopBus refused;
    CHECK(!refused.open());
    std::cout << "GPU_DROOP_PASS decay wrap governor cross-process secure-file\n";
}
