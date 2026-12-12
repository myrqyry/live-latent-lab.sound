#include "framework/moshi-prebuffer.hpp"
#include <cassert>
#include <cstdio>
int main(){
    using stts::moshi_pair_prebuffer_ms;
    assert(moshi_pair_prebuffer_ms(0,0)==2600);
    assert(moshi_pair_prebuffer_ms(1000,400)==2600);
    assert(moshi_pair_prebuffer_ms(2000,2000)==2600);
    assert(moshi_pair_prebuffer_ms(2000,2500)==3000);
    assert(moshi_pair_prebuffer_ms(2000,4000)==4000);
    assert(moshi_pair_prebuffer_ms(40000,1)==2600);
    puts("MOSHI_PREBUFFER_PASS=1");
}
