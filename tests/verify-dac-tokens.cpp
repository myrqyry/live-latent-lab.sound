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
    // Freeze captures a bounded phrase from the emitted center and persists
    // across different inputs until the mode, length or codebooks change.
    TokenEditor editor;
    auto f=tokens(-8,28,2),g=tokens(0,28,2);
    assert(editor.apply(f.data(),f.size(),28,2,1024,-8,{3,4,42}));
    assert(editor.apply(g.data(),g.size(),28,2,1024,0,{3,4,42}));
    assert(f==g);
    for(int i=0;i<28;++i)for(int k=0;k<2;++k)
        assert(f[i*2+k]==x[(8+i%4)*2+k]);
    auto ordinary=tokens(8,28,2),unchanged=ordinary;
    assert(editor.apply(ordinary.data(),ordinary.size(),28,2,1024,8,{0,0,42}));
    assert(ordinary==unchanged);
    assert(editor.apply(ordinary.data(),ordinary.size(),28,2,1024,8,{3,4,42}));
    assert(ordinary!=f);
    auto rev=tokens(-8,28,2),rev2=tokens(0,28,2);
    assert(editor.apply(rev.data(),rev.size(),28,2,1024,-8,{4,4,42}));
    assert(editor.apply(rev2.data(),rev2.size(),28,2,1024,0,{4,4,42}));
    for(int i=0;i<28;++i)for(int k=0;k<2;++k)
        assert(rev[i*2+k]==x[((i/4)*4+3-i%4)*2+k]);
    for(int i=0;i<40;++i)assert(rev[i+16]==rev2[i]);
    // Non-divisor phrase lengths keep phase at the advancing window origin.
    auto a=tokens(-8,28,2),b=tokens(0,28,2);
    assert(editor.apply(a.data(),a.size(),28,2,1024,-8,{3,5,42}));
    assert(editor.apply(b.data(),b.size(),28,2,1024,0,{3,5,42}));
    for(int i=0;i<40;++i)assert(a[i+16]==b[i]);
    auto single=tokens(8,28,1),single_orig=single;
    assert(editor.apply(single.data(),single.size(),28,1,1024,8,{3,5,42}));
    for(int i=0;i<5;++i)assert(single[8+i]==single_orig[8+i]);
    auto jumped=tokens(128,28,1),jumped_orig=jumped;
    assert(editor.apply(jumped.data(),jumped.size(),28,1,1024,128,{3,5,42}));
    for(int i=0;i<5;++i)assert(jumped[8+i]==jumped_orig[8+i]);
    auto r5=tokens(-8,28,2),r5b=tokens(0,28,2);
    assert(editor.apply(r5.data(),r5.size(),28,2,1024,-8,{4,5,42}));
    assert(editor.apply(r5b.data(),r5b.size(),28,2,1024,0,{4,5,42}));
    // Retained overlap (absolute frames 8..11) has all group dependencies.
    for(int i=8;i<12;++i)for(int k=0;k<2;++k)
        assert(r5[(i+8)*2+k]==r5b[i*2+k]);
    auto invalid=tokens(0,28,2);
    assert(!editor.apply(invalid.data(),invalid.size(),28,2,1024,0,{3,9,42}));
    std::cout<<"DAC_TOKENS_PASS=1\n";
}
