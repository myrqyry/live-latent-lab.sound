#include <brosoundml/rave.h>
#include <brotensor/runtime.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>
using namespace brosoundml;
struct Error { double ss=0,ref=0,peak=0;void add(double a,double b){double d=a-b;ss+=d*d;ref+=b*b;peak=std::max(peak,std::abs(d));}void print(const char* label){std::cout<<label<<" relative="<<std::sqrt(ss/ref)<<" peak="<<peak<<std::endl;}};
int main(int argc,char**argv){
 if(argc!=3)return 2;
 std::ifstream f(argv[2],std::ios::binary|std::ios::ate);if(!f||f.tellg()<2048*4||f.tellg()%4)return 4;std::vector<float> pcm(size_t(f.tellg())/4);f.seekg(0);if(!f.read(reinterpret_cast<char*>(pcm.data()),pcm.size()*4))return 4;
 for(auto& x:pcm)x*=.75f;
 constexpr int hop=2048;int n=pcm.size()/hop;pcm.resize(n*hop);
 brotensor::init();if(!brotensor::is_available(brotensor::Device::CUDA))return 3;Rave m;m.load(argv[1],brotensor::Device::CUDA);
 auto z=m.encode(pcm);auto y=m.decode(z);RaveLatent reconstructed=z;
 Error enc,prefix,exact,approx,enc_only;
 for(int i=0;i<n;++i){
  int first=std::max(0,i-16),len=i-first+1;auto ez=m.encode(pcm.data()+first*hop,len*hop);
  for(int c=0;c<8;++c){float v=ez.at(c,len-1);enc.add(v,z.at(c,i));reconstructed.at(c,i)=v;}
  int start=std::max(0,i-40),width=i-start+1;
  RaveLatent a,b,p;a.n_latent=b.n_latent=p.n_latent=8;a.frames=b.frames=width;p.frames=i+1;
  for(int c=0;c<8;++c){for(int j=start;j<=i;++j){a.data.push_back(z.at(c,j));b.data.push_back(reconstructed.at(c,j));}for(int j=0;j<=i;++j)p.data.push_back(z.at(c,j));}
  auto ya=m.decode(a),yb=m.decode(b),yp=m.decode(p);
  for(int j=0;j<hop;++j){auto ref=y.samples[i*hop+j];exact.add(ya.samples[(width-1)*hop+j],ref);approx.add(yb.samples[(width-1)*hop+j],ref);prefix.add(yp.samples[i*hop+j],ref);}
 }
 auto ye=m.decode(reconstructed);for(size_t i=0;i<y.samples.size();++i)enc_only.add(ye.samples[i],y.samples[i]);
 enc.print("ENCODER_LATENT");enc_only.print("ENCODER_ONLY_WAVE");exact.print("DECODER_ONLY_WAVE");prefix.print("DECODER_PREFIX_WITHOUT_TRUNCATION");approx.print("COMBINED_WAVE");
 return std::isfinite(approx.peak)&&approx.peak<1e-5?0:1;
}
