#include "engines/rvc_session_shapes.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
using namespace rvc_stream;
int main(int argc,char**argv){
 if(argc!=3)return 2;
 const auto rate=std::stoul(argv[2]);std::filesystem::path root=argv[1];
 Ort::Env env(ORT_LOGGING_LEVEL_WARNING,"rvc-shapes-test");
 for(const char* name:{"hubert","rmvpe","voice.dec"}){
  Ort::SessionOptions o;o.SetIntraOpNumThreads(2);o.SetInterOpNumThreads(1);o.SetGraphOptimizationLevel(ORT_ENABLE_ALL);
  fixed_session_shapes(o,name,rate);
  Ort::Session s(env,(root/(std::string(name)+".onnx")).c_str(),o);
  auto shape=[&](size_t i,bool out=false){return (out?s.GetOutputTypeInfo(i):s.GetInputTypeInfo(i)).GetTensorTypeAndShapeInfo().GetShape();};
  if(std::string(name)=="hubert"){
   assert(shape(0)==std::vector<int64_t>({1,19200}));
   assert(shape(0,true)==std::vector<int64_t>({1,59,768}));
  }else if(std::string(name)=="voice.dec"){
   assert(shape(0)==std::vector<int64_t>({1,192,29}));
   assert(shape(1)==std::vector<int64_t>({1,29}));
   assert(shape(2)==std::vector<int64_t>({1}));
   assert(shape(0,true)==std::vector<int64_t>({1,int64_t(29*rate/100)}));
  }else{
   assert(shape(0)==std::vector<int64_t>({1,128,-1}));
  }
  std::cout<<"RVC_SESSION_SHAPES "<<name<<" rate="<<rate<<" PASS\n";
 }
}
