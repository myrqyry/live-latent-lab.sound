#include "engines/stt_zipformer.hpp"
#include <vector>
#include <iostream>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <onnxruntime_c_api.h>
// Generated two-float Identity model (ONNX opset 13).
static const unsigned char identity_model[]={8,9,58,62,10,16,10,1,120,18,1,121,34,8,73,100,101,110,116,105,116,121,18,8,105,100,101,110,116,105,116,121,90,15,10,1,120,18,10,10,8,8,1,18,4,10,2,8,2,98,15,10,1,121,18,10,10,8,8,1,18,4,10,2,8,2,66,4,10,0,16,13};
static bool check_ort(const OrtApiBase* base){
 const auto* api=base->GetApi(ORT_API_VERSION);
 if(!api)return false;
 OrtEnv* env=nullptr;OrtSessionOptions* opts=nullptr;OrtSession* session=nullptr;
 OrtMemoryInfo* mem=nullptr;OrtValue* input=nullptr;OrtValue* output=nullptr;
 float values[]={1.f,2.f};int64_t shape[]={2};float* result=nullptr;
 const char* ins[]={"x"},*outs[]={"y"};bool ok=false;
 auto pass=[&](OrtStatus* status){if(!status)return true;std::cerr<<api->GetErrorMessage(status)<<std::endl;api->ReleaseStatus(status);return false;};
 if(pass(api->CreateEnv(ORT_LOGGING_LEVEL_WARNING,"coexist",&env))&&
    pass(api->CreateSessionOptions(&opts))&&pass(api->SetIntraOpNumThreads(opts,1))&&
    pass(api->CreateSessionFromArray(env,identity_model,sizeof(identity_model),opts,&session))&&
    pass(api->CreateCpuMemoryInfo(OrtArenaAllocator,OrtMemTypeDefault,&mem))&&
    pass(api->CreateTensorWithDataAsOrtValue(mem,values,sizeof(values),shape,1,ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,&input))){
   const OrtValue* inputs[]={input};
   ok=pass(api->Run(session,nullptr,ins,inputs,1,outs,1,&output))&&
      pass(api->GetTensorMutableData(output,reinterpret_cast<void**>(&result)))&&result&&result[0]==1.f&&result[1]==2.f;
 }
 if(output)api->ReleaseValue(output);if(input)api->ReleaseValue(input);
 if(mem)api->ReleaseMemoryInfo(mem);if(session)api->ReleaseSession(session);
 if(opts)api->ReleaseSessionOptions(opts);if(env)api->ReleaseEnv(env);
 return ok;
}
static bool cancel(void* p){return *static_cast<bool*>(p);}
int main(int argc,char** argv){
 if(argc!=5)return 2;
 void* other=dlopen(argv[4],RTLD_NOW|RTLD_GLOBAL|RTLD_NODELETE);
 if(!other)return 3;
 auto base=reinterpret_cast<const OrtApiBase*(*)()>(dlsym(other,"OrtGetApiBase"));
 if(!base||!base()->GetVersionString())return 4;
 const std::string original=base()->GetVersionString();
 if(original!="1.24.4"||!check_ort(base()))return 5;
 std::ifstream f(argv[3],std::ios::binary|std::ios::ate);
 if(!f||f.tellg()<=0)return 6;
 std::vector<float> pcm(size_t(f.tellg())/sizeof(float));f.seekg(0);f.read(reinterpret_cast<char*>(pcm.data()),pcm.size()*sizeof(float));
 stts::SttZipformer recognizer;
 bool stopped=false;
 if(!recognizer.open(argv[1],argv[2],2))return 7;
 auto version_lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL|RTLD_NOLOAD);
 if(!version_lib)return 8;
 auto version=reinterpret_cast<decltype(&SherpaOnnxGetVersionStr)>(dlsym(version_lib,"SherpaOnnxGetVersionStr"));
 if(!version||std::string(version())!="2.0.4")return 9;
 auto ort=reinterpret_cast<const OrtApiBase*(*)()>(dlsym(version_lib,"OrtGetApiBase"));
 if(!ort||std::string(ort()->GetVersionString())!="1.28.2"||ort()==base()||!check_ort(base())||!check_ort(ort()))return 10;
 for(int pass=0;pass<2;++pass){
  if(pass){recognizer.close();stts::ZipformerDecode opts;opts.beam=true;opts.paths=4;opts.blank_penalty=.1f;if(!recognizer.open(argv[1],argv[2],2,opts))return 11;}
  if(!recognizer.begin())return 12;
  std::string last,out;int partials=0;
  auto start=std::chrono::steady_clock::now();
  for(size_t i=0;i<pcm.size();i+=1600){
   if(!recognizer.feed(pcm.data()+i,std::min<size_t>(1600,pcm.size()-i),out,cancel,&stopped))return 13;
   if(last!=out){++partials;last=out;}
  }
  if(!recognizer.finish(out,cancel,&stopped))return 14;
  std::transform(out.begin(),out.end(),out.begin(),[](unsigned char c){return std::tolower(c);});
  std::cout<<"ZIPFORMER_REAL mode="<<pass<<" partials="<<partials<<" decode_ms="<<std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count()<<" text="<<out<<std::endl;
  if(partials<2||out.find("country")==std::string::npos||out.find("ask")==std::string::npos)return 15;
  if(!recognizer.begin())return 16;
  stopped=true;if(recognizer.feed(pcm.data(),1600,out,cancel,&stopped))return 17;stopped=false;
 }
 recognizer.close();if(std::string(base()->GetVersionString())!=original||!check_ort(base()))return 18;
 dlclose(version_lib);dlclose(other);
 std::cout<<"ZIPFORMER_ABI_COEXIST_PASS old=1.24.4 new=1.28.2"<<std::endl;
}
