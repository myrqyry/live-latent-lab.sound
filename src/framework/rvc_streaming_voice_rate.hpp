#pragma once
#include "rvc_streaming_resampler.hpp"
#include <memory>
namespace rvc_stream {
// Decode and stitch at the checkpoint rate, then normalize the wire block.
// 40 kHz is an exact bypass, preserving the original qualified path.
class VoiceRate {
    size_t native_;
    std::unique_ptr<BlockResampler> convert_;
    static size_t block(size_t rate){
        if(rate!=32000&&rate!=40000&&rate!=48000)throw std::invalid_argument("Unsupported RVC voice rate");
        return rate*15/100;
    }
public:
    explicit VoiceRate(size_t rate):native_(block(rate)){
        if(native_!=pcm_out)convert_=std::make_unique<BlockResampler>(native_,pcm_out);
    }
    size_t native_hop()const{return native_;}
    const std::vector<float>& convert(const std::vector<float>& pcm){
        if(pcm.size()!=native_)throw std::invalid_argument("RVC native block length");
        return convert_?convert_->run(pcm.data(),pcm.size()):pcm;
    }
    void reset(){if(convert_)convert_->reset();}
};
}
