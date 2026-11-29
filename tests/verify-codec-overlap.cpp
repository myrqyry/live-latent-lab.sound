#include "framework/codec_overlap.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){
    using stts::CodecOverlap;
    CodecOverlap p(16,8,4);
    assert(p.window()==36&&p.hop()==16&&p.lookahead()==12);
    std::vector<float> a(36),b(36),out(16);
    for(size_t i=0;i<a.size();++i){a[i]=float(i)-8;b[i]=float(i)+8;}
    assert(p.push(a.data(),a.size(),out.data()));
    for(size_t i=0;i<16;++i)assert(out[i]==float(i));
    assert(p.push(b.data(),b.size(),out.data()));
    for(size_t i=0;i<16;++i)assert(std::abs(out[i]-float(i+16))<1e-5f);
    p.reset();
    std::fill(a.begin(),a.end(),1.f);
    std::fill(b.begin(),b.end(),-1.f);
    assert(p.push(a.data(),a.size(),out.data()));
    assert(p.push(b.data(),b.size(),out.data()));
    assert(out[0]==1.f&&out[3]==-1.f&&out[4]==-1.f);
    assert(out[0]>out[1]&&out[1]>out[2]&&out[2]>out[3]);
    assert(!p.push(b.data(),b.size()-1,out.data()));
    b[8]=NAN;assert(!p.push(b.data(),b.size(),out.data()));
    std::cout<<"CODEC_OVERLAP_PASS=1\n";
}
