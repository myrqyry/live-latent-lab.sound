#include "framework/rvc_streaming_voice_manifest.hpp"
#include <cassert>
#include <iostream>
int main(){using namespace rvc_stream;
 const std::string a(64,'a'),b(64,'b');const std::string good="RVS1-VOICE-V1 40000 192 768 0\n"+a+"  voice.enc.onnx\n"+b+"  voice.dec.onnx\n";
 auto p=parse_voice_manifest(good);assert(p.encoder==a&&p.decoder==b);
 for(const auto&bad:{good+"extra\n",std::string("RVS1-VOICE-V1 48000 192 768 0\n")+a+"  voice.enc.onnx\n"+b+"  voice.dec.onnx\n",std::string("RVS1-VOICE-V1 40000 192 768 0\n")+a+"  ../voice.enc.onnx\n"+b+"  voice.dec.onnx\n",std::string("RVS1-VOICE-V1 40000 192 768 0\n")+std::string(64,'z')+"  voice.enc.onnx\n"+b+"  voice.dec.onnx\n",good.substr(0,good.size()-4)}){
  bool rejected=false;try{parse_voice_manifest(bad);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
 }
 std::cout<<"RVC_VOICE_MANIFEST PASS\n";
}
