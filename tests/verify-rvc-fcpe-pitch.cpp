#include "framework/rvc_fcpe_pitch.hpp"
#include <cassert>
#include <limits>
#include <iostream>
int main(){
 using namespace rvc_stream;
 std::vector<float> x(49,220.f);
 x[0]=std::numeric_limits<float>::quiet_NaN();x[47]=0;x[48]=110;
 auto y=fcpe_frames(x.data(),x.size(),48);
 assert(y.size()==48&&y[0]==0&&y[1]==220&&y[47]==0);
 auto reject=[&](size_t count){try{(void)fcpe_frames(x.data(),count,48);return false;}catch(const std::runtime_error&){return true;}};
 assert(reject(48));
 x[48]=std::numeric_limits<float>::infinity();assert(reject(49));
 x[48]=-1;assert(reject(49));
 x[48]=4001;assert(reject(49));
 x.assign(121,0);y=fcpe_frames(x.data(),121,120);assert(y.size()==120&&y.back()==0);
 std::cout<<"RVC_FCPE_PITCH PASS\n";
}
