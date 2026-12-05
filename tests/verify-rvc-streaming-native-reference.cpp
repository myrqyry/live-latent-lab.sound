// Explicit offline native CPU reference, never an OBS helper or a fallback.
#include "engines/rvc_streaming_onnx.hpp"
#include <fstream>
#include <iostream>
#include <numeric>
int main(int argc,char**argv){using namespace rvc_stream;if(argc!=5)return 2;
 try{const auto rate=std::stoul(argv[2]);std::ifstream file(argv[3],std::ios::binary);std::vector<float> input;float v;while(file.read(reinterpret_cast<char*>(&v),sizeof(v)))input.push_back(v);require(input.size()>=pcm_in,"fixture missing");
 Engine engine(argv[1],{},rate,true);std::ofstream result(argv[4],std::ios::binary);require(bool(result),"output missing");double sum=0,peak=0;size_t count=0;
 for(size_t i=0;i<30;++i){std::array<float,pcm_in>x{};for(size_t j=0;j<x.size();++j)x[j]=input[(i*x.size()+j)%input.size()];auto y=engine.run(x.data(),0);require(y.size()==pcm_out,"wrong wire block");finite(y.data(),y.size());if(i>=8){for(float f:y){sum+=double(f)*f;peak=std::max(peak,double(std::abs(f)));}count+=y.size();result.write(reinterpret_cast<const char*>(y.data()),y.size()*sizeof(float));}}
 require(bool(result)&&count==22*pcm_out&&std::sqrt(sum/count)>.001&&peak<=1,"invalid reference output");engine.reset();std::array<float,pcm_in> silence{};auto fresh=engine.run(silence.data(),0);require(fresh.size()==pcm_out,"reset output shape");finite(fresh.data(),fresh.size());std::cout<<"RVC_NATIVE_CPU_REFERENCE rate="<<rate<<" blocks=22 frames="<<count<<" rms="<<std::sqrt(sum/count)<<" peak="<<peak<<" PASS\n";return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
