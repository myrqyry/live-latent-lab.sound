#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace sound_dac44 {
// Worker-owned, bounded append-only trace. No I/O or allocation in record().
template<std::size_t Capacity> class HopTrace {
public:
    struct Transport {std::uint64_t sequence=0,begin_ns=0,sent_ns=0,header_ns=0,end_ns=0;};
    struct Sample {std::uint64_t hop,finished_ns;double ms;Transport transport;};
    void record(std::uint64_t hop,std::uint64_t finished_ns,double ms,Transport transport={}) noexcept {
        if(size_==Capacity){++dropped_;return;}
        samples_[size_++]={hop,finished_ns,ms,transport};
    }
    std::size_t size()const noexcept{return size_;}
    std::size_t dropped()const noexcept{return dropped_;}
    const Sample&operator[](std::size_t i)const noexcept{return samples_[i];}
private:
    std::array<Sample,Capacity> samples_{};
    std::size_t size_=0,dropped_=0;
};
}
