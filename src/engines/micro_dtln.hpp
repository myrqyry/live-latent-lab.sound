// SPDX-License-Identifier: Apache-2.0
// Model/operator selection derived from TensorFlow Authors' DTLN example (2020).
#pragma once
#include <array>
#include <cstdint>
#include <algorithm>
#include <optional>
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/examples/dtln/dtln_noise_suppression_model_data.h"

namespace stts::micro {
class DtlnStage {
public:
    using Frame=std::array<int8_t,257>;
private:
    alignas(16) std::array<uint8_t,16*1024> arena_{};
    tflite::MicroMutableOpResolver<3> ops_;
    std::optional<tflite::MicroInterpreter> interpreter_;
    bool attempted_=false,ready_=false;
public:
    DtlnStage()=default;
    DtlnStage(const DtlnStage&)=delete;
    DtlnStage& operator=(const DtlnStage&)=delete;
    // Worker-owned recurrent stage; input/output are quantized spectral tensors, not PCM.
    bool initialize() {
        if(attempted_)return ready_;
        attempted_=true;
        const auto* model=tflite::GetModel(g_dtln_noise_suppression_model_data);
        if(model->version()!=TFLITE_SCHEMA_VERSION ||
            ops_.AddUnidirectionalSequenceLSTM()!=kTfLiteOk ||
            ops_.AddFullyConnected()!=kTfLiteOk ||
            ops_.AddLogistic()!=kTfLiteOk)return false;
        interpreter_.emplace(model,ops_,arena_.data(),arena_.size());
        if(interpreter_->AllocateTensors()!=kTfLiteOk)return false;
        auto* in=interpreter_->input(0);auto* out=interpreter_->output(0);
        ready_=in&&out&&in->type==kTfLiteInt8&&in->bytes==257&&
            out->type==kTfLiteInt8&&out->bytes==257;
        return ready_;
    }
    bool process(const int8_t* spectrum,size_t n,Frame& output) {
        if(!ready_||!spectrum||n!=output.size()){output={};return false;}
        std::copy_n(spectrum,n,interpreter_->input(0)->data.int8);
        if(interpreter_->Invoke()!=kTfLiteOk){ready_=false;output={};return false;}
        std::copy_n(interpreter_->output(0)->data.int8,n,output.begin());return true;
    }
    bool reset() {
        if(!ready_)return false;
        ready_=interpreter_->Reset()==kTfLiteOk;return ready_;
    }
    size_t arena_used_bytes()const {return ready_?interpreter_->arena_used_bytes():0;}
};
}
