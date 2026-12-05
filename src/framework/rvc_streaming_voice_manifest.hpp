#pragma once
#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>
namespace rvc_stream {
// A local integrity/geometry contract, not an authenticity or trust signature.
struct VoiceManifest {std::string encoder,decoder;size_t sample_rate=40000;};
inline VoiceManifest parse_voice_manifest(std::string_view bytes){
    size_t rate=0;
    for(size_t candidate:{32000,40000,48000}){
        const auto prefix="RVS1-VOICE-V1 "+std::to_string(candidate)+" 192 768 0\n";
        if(bytes.substr(0,prefix.size())==prefix){rate=candidate;bytes.remove_prefix(prefix.size());break;}
    }
    if(!rate)throw std::runtime_error("Unsupported streaming voice profile");
    auto hash=[&](std::string_view suffix){
        if(bytes.size()<64+suffix.size()||bytes.substr(64,suffix.size())!=suffix)throw std::runtime_error("Invalid voice manifest entry");
        const auto value=bytes.substr(0,64);
        if(!std::all_of(value.begin(),value.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}))throw std::runtime_error("Invalid voice digest");
        bytes.remove_prefix(64+suffix.size());return std::string(value);
    };
    auto enc=hash("  voice.enc.onnx\n"),dec=hash("  voice.dec.onnx\n");
    if(!bytes.empty())throw std::runtime_error("Unexpected voice manifest data");
    return {enc,dec,rate};
}
}
