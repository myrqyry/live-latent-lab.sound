#pragma once
#include <cstdint>
#include <cstddef>
#include <cmath>
namespace rvc_native {
inline constexpr uint32_t magic=0x52564333;
inline constexpr size_t input_frames=16000;
// Process exit codes (not a wire-format change). Older helpers still work;
// their unclassified exit codes must not be interpreted as memory denial.
enum class WorkerExit:int {gpu_headroom=20,cuda_runtime=21,model_initialization=22,inference=23};
enum class Fault {none,spawn_failed,transport_failed,worker_exit,worker_signal,gpu_headroom,cuda_runtime,model_initialization,inference,startup_deadline,inference_deadline,worker_rejected,invalid_reply,pipeline_fault,input_overflow,wet_underrun,wet_overflow,timestamp_gap,gpu_admission_unavailable,configuration,unknown};
inline const char* fault_code(Fault f){
    switch(f){
#define RVC_FAULT_CASE(n) case Fault::n:return #n;
    RVC_FAULT_CASE(none) RVC_FAULT_CASE(spawn_failed) RVC_FAULT_CASE(transport_failed) RVC_FAULT_CASE(worker_exit) RVC_FAULT_CASE(worker_signal) RVC_FAULT_CASE(gpu_headroom) RVC_FAULT_CASE(cuda_runtime) RVC_FAULT_CASE(model_initialization) RVC_FAULT_CASE(inference) RVC_FAULT_CASE(startup_deadline) RVC_FAULT_CASE(inference_deadline) RVC_FAULT_CASE(worker_rejected) RVC_FAULT_CASE(invalid_reply) RVC_FAULT_CASE(pipeline_fault) RVC_FAULT_CASE(input_overflow) RVC_FAULT_CASE(wet_underrun) RVC_FAULT_CASE(wet_overflow) RVC_FAULT_CASE(timestamp_gap) RVC_FAULT_CASE(gpu_admission_unavailable) RVC_FAULT_CASE(configuration) RVC_FAULT_CASE(unknown)
#undef RVC_FAULT_CASE
    }
    return "unknown";
}
inline Fault exit_fault(int code){
    switch(static_cast<WorkerExit>(code)){
        case WorkerExit::gpu_headroom:return Fault::gpu_headroom;
        case WorkerExit::cuda_runtime:return Fault::cuda_runtime;
        case WorkerExit::model_initialization:return Fault::model_initialization;
        case WorkerExit::inference:return Fault::inference;
    }
    return Fault::worker_exit;
}
// Local little-endian IEEE float wire format, fixed 1s mono input.
struct Request {uint32_t magic,sequence,frames,rate;int32_t semitones;float retrieval,rms_mix,protection;uint32_t pitch_median;};
struct Reply {uint32_t magic,sequence,status,frames;};
static_assert(sizeof(Request)==36&&sizeof(Reply)==16);
inline bool valid(const Request& r){
    return r.magic==magic&&r.sequence&&r.frames==input_frames&&
        (r.rate==44100||r.rate==48000)&&r.semitones>=-24&&r.semitones<=24&&std::isfinite(r.retrieval)&&r.retrieval>=0&&r.retrieval<=1&&std::isfinite(r.rms_mix)&&r.rms_mix>=0&&r.rms_mix<=1&&
        std::isfinite(r.protection)&&r.protection>=0&&r.protection<=1&&r.pitch_median<=1;
}
}
