#include "engines/rvc_streaming_onnx.hpp"
#include <cstdio>
int main(int argc,char**argv){if(argc!=2)return 2;const size_t n=std::stoul(argv[1]);if(n!=7680&&n!=19200)return 2;std::vector<float>x(n);if(std::fread(x.data(),sizeof(float),n,stdin)!=n)return 3;rvc_stream::Mel mel;size_t padded=0;auto out=mel.run(x.data(),n,padded);return std::fwrite(out.data(),sizeof(float),out.size(),stdout)==out.size()?0:4;}
