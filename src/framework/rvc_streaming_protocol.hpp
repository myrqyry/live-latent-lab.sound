#pragma once
#include "rvc_streaming_geometry.hpp"
#include "rvc_retrieval_controls.hpp"
namespace rvc_stream {
// Deliberately incompatible with the legacy RVC3 window protocol.
inline constexpr uint32_t magic=0x52565331;
enum class Command:uint32_t{convert=1,reset=2,retrieval_controls_v1=3};
struct Request{uint32_t magic,sequence,command,frames;int32_t semitones;};
struct Reply{uint32_t magic,sequence,status,frames;};
static_assert(sizeof(Request)==20&&sizeof(Reply)==16);
inline Request controls_request(uint32_t sequence,RetrievalControls c){
    return {magic,sequence,uint32_t(Command::retrieval_controls_v1),0,encode_controls(c)};
}
inline bool valid(const Request&r,uint32_t previous){
    if(r.magic!=magic||previous==UINT32_MAX||r.sequence!=previous+1)return false;
    if(r.command==uint32_t(Command::retrieval_controls_v1))return !r.frames&&valid_controls(r.semitones);
    if(r.semitones<-24||r.semitones>24)return false;
    return (r.command==uint32_t(Command::convert)&&r.frames==pcm_in)||(r.command==uint32_t(Command::reset)&&!r.frames&&!r.semitones);
}
}
