#include "framework/dac_tokens.hpp"
#include <cassert>
#include <vector>
#include <iostream>
using namespace sound_dac;
static std::vector<int32_t> tokens(int first,int frames,int q){
    std::vector<int32_t> out;
    for(int i=0;i<frames;++i)for(int k=0;k<q;++k)out.push_back((first+i+64)*2+k);
    return out;
}
int main(){
    auto x=tokens(-8,28,2),y=x;
    assert(edit_tokens(y.data(),y.size(),28,2,1024,-8,{0,100,42}));
    assert(x==y);
    assert(edit_tokens(y.data(),y.size(),28,2,1024,-8,{1,100,42}));
    assert(x!=y);
    for(size_t i=0;i<x.size();i+=2)assert(x[i]==y[i]&&x[i+1]!=y[i+1]);
    auto z=tokens(0,28,2);
    assert(edit_tokens(z.data(),z.size(),28,2,1024,0,{1,100,42}));
    for(size_t i=0;i<40;++i)assert(y[i+16]==z[i]);
    auto h=tokens(-8,28,2);
    assert(edit_tokens(h.data(),h.size(),28,2,1024,-8,{2,4,0}));
    for(int i=8;i<28;++i)for(int k=0;k<2;++k)
        assert(h[2*i+k]==x[2*(i/4*4)+k]);
    auto h2=tokens(0,28,2);
    assert(edit_tokens(h2.data(),h2.size(),28,2,1024,0,{2,4,0}));
    for(size_t i=0;i<40;++i)assert(h[i+16]==h2[i]);
    auto mono=tokens(0,28,1),m=mono;
    assert(edit_tokens(m.data(),m.size(),28,1,1024,0,{1,100,42})&&m!=mono);
    auto bad=x;bad[5]=1024;
    assert(!edit_tokens(bad.data(),bad.size(),28,2,1024,-8,{1,100,42}));
    assert(!edit_tokens(x.data(),x.size()-1,28,2,1024,-8,{1,100,42}));
    assert(!edit_tokens(x.data(),x.size(),28,2,1024,-8,{2,9,42}));
    std::cout<<"DAC_TOKENS_PASS=1\n";
}
