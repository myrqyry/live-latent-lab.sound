#pragma once
#include "gpu-init-admission.hpp"
namespace lll_gpu_init {
// Worker-owned hysteresis on completed DAC44 hops, not a deadline guarantee.
class AudioPressure {
    Lease lease_;
    bool pressured_=false;
    unsigned recovery_=0;
public:
    bool observe(double ms){
        if(ms>=65){pressured_=true;recovery_=0;}
        else if(pressured_){
            if(ms<=55){if(++recovery_>=8)reset();}
            else recovery_=0;
        }
        return pressured_&&lease_.try_pressure()==Admission::acquired;
    }
    void reset(){lease_.release();pressured_=false;recovery_=0;}
};
}
