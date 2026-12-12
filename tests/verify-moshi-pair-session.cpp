#include "framework/moshi-pair-session.hpp"
#include "framework/gpu-init-admission.hpp"
#include <cassert>
#include <cstdio>
int main(){
    char dir[]="/tmp/moshi-pair-session.XXXXXX";assert(mkdtemp(dir));
    assert(setenv("LLL_GPU_INIT_LOCK_DIR",dir,1)==0);
    using stts::MoshiPairRole;
    lll_gpu_init::Lease external;
    assert(external.try_pressure()==lll_gpu_init::Admission::acquired);
    assert(!stts::acquire_moshi_pair(MoshiPairRole::Listener));
    external.release();
    auto listener=stts::acquire_moshi_pair(MoshiPairRole::Listener);
    assert(listener&&!stts::acquire_moshi_pair(MoshiPairRole::Listener));
    auto speaker=stts::acquire_moshi_pair(MoshiPairRole::Speaker);
    assert(speaker&&speaker->fd()==listener->fd());
    assert(!stts::acquire_moshi_pair(MoshiPairRole::Speaker));
    assert(external.try_pressure(true)==lll_gpu_init::Admission::busy);
    listener.reset();
    assert(external.try_pressure()==lll_gpu_init::Admission::busy);
    listener=stts::acquire_moshi_pair(MoshiPairRole::Listener);
    assert(listener&&listener->fd()==speaker->fd());
    speaker.reset();listener.reset();
    assert(external.try_pressure()==lll_gpu_init::Admission::acquired);
    external.release();
    unlink((std::string(dir)+"/lll-gpu-audio-pressure-v1.lock").c_str());rmdir(dir);
    puts("MOSHI_PAIR_SESSION_PASS=1");
}
