// SPDX-License-Identifier: Apache-2.0
// Derived from Meristem qualified native stream (1ea75e7b7).
#pragma once
#include <array>
#include <optional>
#include <memory>
#include <new>
#include <cstring>
#include "micro_vad_frontend.hpp"
#include "micro_vad_model.hpp"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/micro_resource_variable.h"

namespace stts::micro {
struct VadStream {
    alignas(16) std::array<uint8_t,65536> arena{};
    tflite::MicroMutableOpResolver<12> ops;
    std::optional<tflite::MicroInterpreter> interpreter;
    micro_audio::FeaturePackets frontend;
    TfLiteTensor *input=nullptr,*output=nullptr;
    bool ready=false;
    bool init() {
        flatbuffers::Verifier v(vad_model,sizeof(vad_model));
        if(!tflite::VerifyModelBuffer(v))return false;
        auto* m=tflite::GetModel(vad_model);
        if(m->version()!=TFLITE_SCHEMA_VERSION)return false;
        if(ops.AddCallOnce()!=kTfLiteOk||ops.AddVarHandle()!=kTfLiteOk||
           ops.AddReshape()!=kTfLiteOk||ops.AddReadVariable()!=kTfLiteOk||
           ops.AddConcatenation()!=kTfLiteOk||ops.AddStridedSlice()!=kTfLiteOk||
           ops.AddAssignVariable()!=kTfLiteOk||ops.AddConv2D()!=kTfLiteOk||
           ops.AddDepthwiseConv2D()!=kTfLiteOk||ops.AddFullyConnected()!=kTfLiteOk||
           ops.AddLogistic()!=kTfLiteOk||ops.AddQuantize()!=kTfLiteOk)return false;
        auto* alloc=tflite::MicroAllocator::Create(arena.data(),arena.size());
        if(!alloc)return false;
        auto* vars=tflite::MicroResourceVariables::Create(alloc,32);
        if(!vars)return false;
        interpreter.emplace(m,ops,alloc,vars);
        if(interpreter->AllocateTensors()!=kTfLiteOk||interpreter->inputs_size()!=1||
           interpreter->outputs_size()!=1)return false;
        input=interpreter->input(0);output=interpreter->output(0);
        ready=input&&output&&input->type==kTfLiteInt8&&input->bytes==120&&
            input->dims->size==3&&input->dims->data[0]==1&&input->dims->data[1]==3&&
            input->dims->data[2]==40&&output->type==kTfLiteUInt8&&output->bytes==1&&
            output->params.zero_point==0&&output->params.scale==1.f/256&&frontend.initialize();
        return ready;
    }
    template<class Sink> bool feed(const int16_t* samples,size_t n,Sink&& sink) {
        if(!ready)return false;
        ready=frontend.feed(samples,n,[&](const auto& packet){
            std::memcpy(input->data.int8,packet.data(),packet.size());
            if(interpreter->Invoke()!=kTfLiteOk)return false;
            sink(output->data.uint8[0]);
            return true;
        });
        return ready;
    }
};
}
