#include "framework/neural_resonator.hpp"
#include <cstdio>
#include <cmath>
int main(){
 using namespace sound_resonator;
 auto shape=rasterize("-.7,-.7;.7,-.7;.7,.7;-.7,.7");
 if(shape[32*64+32]!=1||shape[0]!=0)return 1;
 try{rasterize("0,0;0,0;0,0");return 2;}catch(const std::exception&){}
 Coeffs c{};for(auto& x:c)x={.01f,0,0,1,-1.8f,.81f};
 Bank b(c);double sum=0;
 for(int i=0;i<10000;++i){double l=b.process(0,i==0?1:0),r=b.process(1,0);if(!std::isfinite(l)||r!=0)return 3;sum+=std::abs(l);}
 if(sum<=0)return 4;
 c[0].a2=1.1f;
 try{Bank bad(c);return 5;}catch(const std::exception&){}
 printf("RESONATOR_CORE_PASS sum=%g\n",sum);
}
