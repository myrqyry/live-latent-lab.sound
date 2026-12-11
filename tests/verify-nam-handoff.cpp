#include "framework/nam_handoff.hpp"
#include <atomic>
#include <cstdio>
#include <memory>
#include <thread>

struct Packet {
    unsigned value;
    std::atomic<unsigned>& destroyed;
    std::atomic<bool>& wrong_thread;
    std::thread::id owner;
    ~Packet() {
        if (std::this_thread::get_id() != owner) wrong_thread = true;
        ++destroyed;
    }
};
int main() {
    std::atomic<unsigned> destroyed{0};
    std::atomic<bool> wrong_thread{false}, ok{true};
    std::atomic<bool> ready{false}, proceed{false}, cleared{false};
    const auto owner = std::this_thread::get_id();
    {
        sound_nam::Handoff<Packet> handoff;
        auto make = [&](unsigned v) {
            return std::unique_ptr<Packet>(new Packet{v, destroyed, wrong_thread, owner});
        };
        handoff.publish(make(1));
        std::thread audio([&] {
            auto* borrowed = handoff.consume();
            if (!borrowed || borrowed->value != 1) ok = false;
            ready = true;
            while (!proceed.load()) std::this_thread::yield();
            if (!borrowed || borrowed->value != 1) ok = false;
            if (handoff.consume()) ok = false;
            cleared = true;
        });
        while (!ready.load()) std::this_thread::yield();
        handoff.publish(make(2));
        handoff.publish(nullptr);
        if (destroyed != 1) ok = false;
        proceed = true;
        while (!cleared.load()) std::this_thread::yield();
        if (destroyed != 1) ok = false;
        handoff.publish(make(3));
        if (destroyed != 2) ok = false;
        audio.join();
    }
    const bool pass = ok && !wrong_thread && destroyed == 3;
    std::printf("NAM_HANDOFF destroyed=%u wrong_thread=%d pass=%d\n",
                destroyed.load(), wrong_thread.load(), pass);
    return pass ? 0 : 1;
}
