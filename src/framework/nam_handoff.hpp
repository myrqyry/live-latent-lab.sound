#pragma once
#include <atomic>
#include <memory>
#include <cstdint>
namespace sound_nam {
// One serialized producer (loader), one audio callback. Pending objects or
// retired instances are destroyed only on the loader/control side.
template<class T> class Handoff {
    static_assert(alignof(T)>=2);
    static_assert(std::atomic<uintptr_t>::is_always_lock_free);
    std::atomic<uintptr_t> mailbox_{0};
    T* audio_=nullptr;
    static T* ptr(uintptr_t v){return reinterpret_cast<T*>(v&~uintptr_t(1));}
public:
    ~Handoff(){delete audio_;delete ptr(mailbox_.load());}
    void publish(std::unique_ptr<T> next){
        delete ptr(mailbox_.exchange(reinterpret_cast<uintptr_t>(next.release())|1,std::memory_order_acq_rel));
    }
    T* consume()noexcept{
        if(mailbox_.load(std::memory_order_acquire)&1)
            audio_=ptr(mailbox_.exchange(reinterpret_cast<uintptr_t>(audio_),std::memory_order_acq_rel));
        return audio_;
    }
};
}
