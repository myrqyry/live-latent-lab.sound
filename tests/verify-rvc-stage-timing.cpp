#include "framework/rvc_stage_timing.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
using namespace rvc_stream;
int main(){
 char root[]="/tmp/rvc-stage-unit.XXXXXX";assert(mkdtemp(root));
 {
  StageTiming t(root);assert(t.enabled());
  auto*r=t.begin(7);assert(r);
  for(unsigned i=0;i<StageTiming::count;++i)t.mark(r,i);
  assert(r->sequence==7&&r->wall[0]>0);
  for(unsigned i=1;i<StageTiming::count;++i){
    assert(r->wall[i]>=r->wall[i-1]);assert(r->cpu[i]>=r->cpu[i-1]);
    assert(r->voluntary[i]>=r->voluntary[i-1]&&r->involuntary[i]>=r->involuntary[i-1]);
  }
  StageTiming duplicate(root);assert(!duplicate.enabled());
  for(unsigned i=1;i<StageTiming::capacity;++i)assert(t.begin(i+7));
  assert(!t.begin(9999));
 }
 StageTiming::Data data{};
 std::ifstream f(std::filesystem::path(root)/("rvc-stage-"+std::to_string(getpid())+".bin"),std::ios::binary);
 assert(f.read(reinterpret_cast<char*>(&data),sizeof data));
 assert(data.magic==StageTiming::magic&&data.used==StageTiming::capacity&&data.dropped==1);
 std::filesystem::remove_all(root);
 puts("RVC_STAGE_TIMING PASS");
}
