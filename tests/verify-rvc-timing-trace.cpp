#include "framework/rvc_timing_trace.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <sys/wait.h>
#include <signal.h>
using namespace rvc_stream;
int main(){
 char temp[]="/tmp/rvc-timing-test.XXXXXX";assert(mkdtemp(temp));
 auto child=fork();assert(child>=0);
 if(!child){
    TimingTrace t(temp,TimingTrace::Role::child,getpid());assert(t.enabled());
    auto*r=t.begin(7,100);assert(r);t.mark(r,1,200);t.mark(r,2,300);t.mark(r,3,400);t.cpu(r,55);
    auto*p=t.begin(8,500);assert(p);t.mark(p,1,600);
    kill(getpid(),SIGKILL);_exit(1);
 }
 int status;assert(waitpid(child,&status,0)==child&&WIFSIGNALED(status));
 auto root=std::filesystem::path(temp);
 auto file=root/("rvc-timing-child-"+std::to_string(child)+".bin");
 TimingTrace::Data data{};
 std::ifstream f(file,std::ios::binary);assert(f.read(reinterpret_cast<char*>(&data),sizeof data));
 assert(data.magic==TimingTrace::magic&&data.count==2&&data.dropped==0);
 assert(data.rows[0].sequence==7&&data.rows[0].ns[3]==400&&data.rows[0].cpu_ns==55);
 assert(data.rows[1].sequence==8&&data.rows[1].ns[1]==600&&data.rows[1].ns[2]==0);
 {TimingTrace t(temp,TimingTrace::Role::host,child);assert(t.enabled());
  TimingTrace duplicate(temp,TimingTrace::Role::host,child);assert(!duplicate.enabled());
  for(unsigned i=0;i<TimingTrace::capacity;++i)assert(t.begin(i+1,i+1));
  assert(!t.begin(3000,3000));}
 std::ifstream g(root/("rvc-timing-host-"+std::to_string(child)+".bin"),std::ios::binary);
 assert(g.read(reinterpret_cast<char*>(&data),sizeof data)&&data.count==TimingTrace::capacity&&data.dropped==1);
 chmod(temp,0755);{TimingTrace bad(temp,TimingTrace::Role::child,getpid());assert(!bad.enabled());}
 std::filesystem::remove_all(root);
 puts("RVC_TIMING_TRACE PASS");
}
