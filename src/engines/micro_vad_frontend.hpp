// SPDX-License-Identifier: Apache-2.0
// Configuration follows rhasspy/pymicro-features (Apache-2.0).
#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include "tensorflow/lite/experimental/microfrontend/lib/frontend.h"
#include "tensorflow/lite/experimental/microfrontend/lib/frontend_util.h"

namespace micro_audio {
class FeaturePackets {
    FrontendState state_{};
    bool ready_=false, attempted_=false;
    std::array<int16_t,160> pcm_{};
    std::array<int8_t,120> packet_{};
    size_t samples_=0, features_=0;
public:
    FeaturePackets()=default;
    FeaturePackets(const FeaturePackets&)=delete;
    FeaturePackets& operator=(const FeaturePackets&)=delete;
    ~FeaturePackets(){if(attempted_)FrontendFreeStateContents(&state_);}
    bool initialize(){
        if(attempted_)return ready_;
        attempted_=true;
        FrontendConfig c{};
        FrontendFillConfigWithDefaults(&c);
        c.window.size_ms=30;c.window.step_size_ms=10;
        c.filterbank.num_channels=40;c.filterbank.lower_band_limit=125;
        c.filterbank.upper_band_limit=7500;
        c.noise_reduction.smoothing_bits=10;c.noise_reduction.even_smoothing=.025f;
        c.noise_reduction.odd_smoothing=.06f;c.noise_reduction.min_signal_remaining=.05f;
        c.pcan_gain_control.enable_pcan=1;c.pcan_gain_control.strength=.95f;
        c.pcan_gain_control.offset=80;c.pcan_gain_control.gain_bits=21;
        c.log_scale.enable_log=1;c.log_scale.scale_shift=6;
        ready_=FrontendPopulateState(&c,&state_,16000)!=0;
        return ready_;
    }
    // Single stream owner; callback consumes packet synchronously.
    // Failure invalidates the stream. Reset requires a new inference session.
    template<class Sink> bool feed(const int16_t* data,size_t n,Sink&& sink){
        if(!ready_||(!data&&n)||n>16000)return false;
        while(n){
            const size_t k=std::min(n,pcm_.size()-samples_);
            std::copy_n(data,k,pcm_.data()+samples_);
            data+=k;n-=k;samples_+=k;
            if(samples_!=pcm_.size())continue;
            size_t consumed=0;
            const auto out=FrontendProcessSamples(&state_,pcm_.data(),pcm_.size(),&consumed);
            samples_=0;
            if(consumed!=pcm_.size()||(out.size!=0&&out.size!=40)){
                ready_=false;return false;
            }
            for(size_t i=0;i<out.size;++i){
                const int v=(int(out.values[i])*256+333)/666-128;
                packet_[features_++]=static_cast<int8_t>(std::clamp(v,-128,127));
            }
            if(features_==packet_.size()){
                features_=0;
                if(!sink(packet_)){ready_=false;return false;}
            }
        }
        return true;
    }
};
}
