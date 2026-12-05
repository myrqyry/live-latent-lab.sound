#include "framework/dac44-encoder-history.hpp"
#include <cstdio>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL %d %s\n",__LINE__,#x);return 1;}}while(false)
using namespace sound_dac44;
int main(){
 LiveEncoderHistory h; Vec a(live_window),b(live_window);
 for(size_t i=0;i<a.size();++i)a[i]=float(i%997)/997.f;
 std::copy(a.begin()+live_hop,a.end(),b.begin());
 CHECK(!h.eligible(a,1));h.commit(a,1);CHECK(h.eligible(b,2));
 CHECK(!h.eligible(b,3));CHECK(!h.eligible(b,1));
 b[100]=-b[100];CHECK(!h.eligible(b,2));b[100]=-b[100];
 h.invalidate();CHECK(!h.eligible(b,2));h.commit(a,UINT32_MAX);CHECK(!h.eligible(b,0));
 h.commit(a,1);CHECK(!h.eligible(Vec(1),2));CHECK(h.eligible(b,2));
 std::puts("DAC44_ENCODER_HISTORY_PASS");
}
