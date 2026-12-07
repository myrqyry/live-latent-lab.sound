#pragma once
#include "gpu-init-admission.hpp"
#include <string_view>
namespace lll_gpu_init {
// Match the default Sight consumer; preserve explicit disabled/invalid values.
inline bool adaptive_cadence_enabled(const char *value) {
    return !value || std::string_view(value)=="1";
}

// Worker-owned hysteresis, not a deadline guarantee. Default DAC44 thresholds.
class AudioPressure {
    Lease lease_;
    const double high_,low_;
    bool pressured_=false;
    unsigned recovery_=0;
public:
    explicit AudioPressure(double high=65,double low=55):high_(high),low_(low){}
    bool observe(double ms){
        if(ms>=high_){pressured_=true;recovery_=0;}
        else if(pressured_){
            if(ms<=low_){if(++recovery_>=8)reset();}
            else recovery_=0;
        }
        return pressured_&&lease_.try_pressure()==Admission::acquired;
    }
    void reset(){lease_.release();pressured_=false;recovery_=0;}
};
}
