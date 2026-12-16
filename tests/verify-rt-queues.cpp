#include "framework/ring-buffer.hpp"
#include "framework/live-stem-pipeline.hpp"
#include <cassert>
#include <cstdlib>
#include <new>
#include <cstdio>
#include <array>
#include <limits>
#include <stdexcept>

// Fail on C++ heap activity inside the isolated queue operation window.
static bool realtime = false;
void* operator new(std::size_t n) {
    if (realtime) std::abort();
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { if (realtime) std::abort(); std::free(p); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }

int main() {
    for (size_t stems : {2u,4u}) {
        bool rejected=false;
        try { stts::StemBatchQueue impossible(std::numeric_limits<size_t>::max()/(2*stems)+1,stems); }
        catch(const std::length_error&) { rejected=true; }
        assert(rejected);
    }
    // A zero-frame planar queue has no valid modulo/indexing geometry.
    // Reject it on construction rather than exposing unusable storage.
    for (size_t channels : {2u, 8u}) {
        bool rejected = false;
        try { starter::runtime::PlanarSpsc<float> invalid(0, channels); }
        catch (const std::invalid_argument&) { rejected = true; }
        assert(rejected);
    }
    stts::RingBuffer mono(7);
    stts::StereoSpscQueue stereo(7);
    const float left[] = {1,2,3,4,5,6,7};
    const float right[] = {-1,-2,-3,-4,-5,-6,-7};
    float a[7]{}, b[7]{};
    realtime = true;
    for (int round=0; round<500; ++round) {
        assert(mono.write(left,7)==7);
        assert(stereo.push(left,right,7));
        assert(mono.read(a,3)==3);
        for(int i=0;i<3;++i) assert(a[i]==left[i]);
        assert(stereo.pop(a,b,3));
        for(int i=0;i<3;++i) assert(a[i]==left[i] && b[i]==right[i]);
        assert(mono.write(left,4)==3);
        assert(!stereo.push(left,right,4));
        assert(stereo.push(left,right,3));
        assert(mono.read(a,7)==7);
        for(int i=0;i<7;++i) assert(a[i]==left[(i+3)%7]);
        assert(stereo.pop(a,b,7));
        for(int i=0;i<7;++i) assert(a[i]==left[(i+3)%7] && b[i]==right[(i+3)%7]);
        assert(mono.read(a,1)==0 && !stereo.pop(a,b,1));
    }
    realtime = false;
    for (size_t stems : {2u,4u}) {
        stts::StemBatchQueue batch(7,stems);
        float packed[8*7]{}, prefix[8*3]{}, raw[8][7]{};
        float* planes[8]{};
        for(size_t ch=0;ch<stems*2;++ch){
            planes[ch]=raw[ch];
            for(size_t i=0;i<7;++i)packed[ch*7+i]=float(ch*100+i);
            for(size_t i=0;i<3;++i)prefix[ch*3+i]=packed[ch*7+i];
        }
        const stts::StemGains gains{1.f,0.f,0.f,0.f};
        realtime=true;
        for(int round=0;round<500;++round){
            assert(batch.push_batch(packed,stems*2*7,7));
            assert(!batch.push_batch(prefix,stems*2*3,3));
            assert(batch.pop_mix(a,b,3,gains,planes));
            assert(!batch.pop_mix(a,b,5,gains,planes));
            assert(batch.push_batch(prefix,stems*2*3,3));
            auto* saved=planes[0];planes[0]=nullptr;
            assert(!batch.pop_mix(a,b,7,gains,planes));
            planes[0]=saved;
            assert(batch.pop_mix(a,b,7,gains,planes));
            for(size_t ch=0;ch<stems*2;++ch)
                for(size_t i=0;i<7;++i)assert(raw[ch][i]==packed[ch*7+(i+3)%7]);
            for(size_t i=0;i<7;++i)assert(a[i]==raw[0][i]&&b[i]==raw[1][i]);
        }
        realtime=false;
    }
    std::puts("RT_QUEUE_WRAP_AND_CPP_HEAP_PASS=1");
}
