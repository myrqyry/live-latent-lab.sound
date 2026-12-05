#include "framework/fixed_delay_mono_pipeline.hpp"
#include <cstdio>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %s\n",#x);return 1;}}while(false)
int main(){
 using P=stts::FixedDelayMonoPipeline;
 float l[16]{},r[16]{},wet[4]{};
 {
  P p(4,8,4,64,16,1.f);
  p.process(l,r,8,1.f);
  CHECK(!p.failed());
  p.process(l,r,4,1.f);
  CHECK(p.failed()&&p.wet_underruns()==1&&p.input_overflows()==0&&p.wet_overflows()==0);
 }
 {
  P p(4,64,4,4,16,1.f);
  p.process(l,r,16,1.f);
  CHECK(p.failed()&&p.input_overflows()==1&&p.wet_underruns()==0);
 }
 {
  P p(4,64,4,64,4,1.f);
  CHECK(p.write(wet));
  CHECK(!p.write(wet)&&p.failed()&&p.wet_overflows()==1);
 }
 puts("DAC44_PIPELINE_FAULTS_PASS");
}
