#pragma once
#include "ring-buffer.hpp"
#include "../runtime/audio-epoch.hpp"
#include <cstdint>

namespace stts {
// Single audio producer, single inference consumer. Even epochs are paused;
// odd epochs admit new capture only after both actors acknowledge them.
// A model/result belongs to exactly one epoch. Never reset both ring cursors.
class ClassifierCapture {
    RingBuffer input_;
    starter::runtime::AudioEpoch epoch_{2};
public:
    explicit ClassifierCapture(size_t capacity):input_(capacity){}
    bool current(uint64_t epoch)const noexcept {
        return epoch_.current(epoch);
    }
    uint64_t epoch()const noexcept{return epoch_.epoch();}
    // Worker/control: invalidate only the observed generation.
    void fault(uint64_t epoch)noexcept{
        epoch_.fault(epoch);
    }
    void pause()noexcept{fault(epoch());}
    // Worker: serialized with control revisions by the caller.
    uint64_t activate()noexcept{
        return epoch_.restart();
    }
    // Callback begins a packet once, so a concurrent restart cannot splice
    // its remaining samples into the next generation.
    uint64_t begin_packet()noexcept{
        auto e=epoch();
        if(!(e&1))return 0;
        epoch_.ack_audio(e);
        return epoch_.worker_acknowledged(e)&&current(e)?e:0;
    }
    bool worker_ready()const noexcept{
        auto e=epoch();
        return (e&1)&&epoch_.audio_acknowledged(e)&&
            (!epoch_.worker_acknowledged(e)||input_.available());
    }
    // Consumer only: the producer has finished all old writes before ack.
    bool prepare(uint64_t e)noexcept{
        if(!current(e)||!epoch_.audio_acknowledged(e))return false;
        if(!epoch_.worker_acknowledged(e)){
            input_.discard_available();
            epoch_.ack_worker(e);
        }
        return current(e);
    }
    size_t write(uint64_t e,const float* data,size_t n)noexcept{
        if(!current(e))return 0;
        auto written=input_.write(data,n);
        if(written!=n)fault(e);
        return written;
    }
    size_t read(uint64_t e,float* data,size_t n)noexcept{
        if(!current(e)||!epoch_.worker_acknowledged(e))return 0;
        auto count=input_.read(data,n);
        return current(e)?count:0;
    }
};
}
