#include "framework/dac44-child-trace.hpp"
#include <filesystem>
#include <fstream>
#include <sys/wait.h>
#include <signal.h>
#include <cstdio>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);return 1;}}while(false)
using namespace sound_dac44;
int main(){
    char temp[]="/tmp/dac44-child-trace-test-XXXXXX";
    CHECK(mkdtemp(temp));
    const auto child=fork();CHECK(child>=0);
    if(child==0){
        ChildTrace trace(temp);
        if(!trace.enabled())_exit(2);
        auto* first=trace.begin(1,100);if(!first)_exit(3);
        trace.mark(first,ChildTrace::Pcm,200);
        trace.mark(first,ChildTrace::Encoded,300);
        trace.mark(first,ChildTrace::Latent,400);
        trace.mark(first,ChildTrace::Decoded,500);
        trace.mark(first,ChildTrace::Header,600);
        trace.mark(first,ChildTrace::Reply,700);
        auto* partial=trace.begin(2,800);if(!partial)_exit(4);
        trace.mark(partial,ChildTrace::Pcm,900);
        kill(getpid(),SIGKILL);_exit(5);
    }
    int status=0;CHECK(waitpid(child,&status,0)==child&&WIFSIGNALED(status)&&WTERMSIG(status)==SIGKILL);
    const auto path=std::filesystem::path(temp)/("dac44-child-"+std::to_string(child)+".bin");
    std::ifstream f(path,std::ios::binary);ChildTrace::Data data{};
    CHECK(f.read(reinterpret_cast<char*>(&data),sizeof data));
    CHECK(data.magic==ChildTrace::magic&&data.count==2&&data.dropped==0);
    CHECK(data.rows[0].sequence==1&&data.rows[0].ns[ChildTrace::Reply]==700);
    CHECK(data.rows[1].sequence==2&&data.rows[1].ns[ChildTrace::Pcm]==900&&data.rows[1].ns[ChildTrace::Encoded]==0);
    {ChildTrace trace(temp);CHECK(trace.enabled());ChildTrace again(temp);CHECK(!again.enabled());
     for(unsigned i=1;i<=ChildTrace::capacity;++i)CHECK(trace.begin(i,i));
     CHECK(!trace.begin(ChildTrace::capacity+1,123));}
    std::ifstream overflow(std::filesystem::path(temp)/("dac44-child-"+std::to_string(getpid())+".bin"),std::ios::binary);
    CHECK(overflow.read(reinterpret_cast<char*>(&data),sizeof data));
    CHECK(data.count==ChildTrace::capacity&&data.dropped==1);
    {ChildTrace trace(temp,ChildTrace::Decoder::Crop);CHECK(trace.enabled());}
    CHECK(std::filesystem::is_regular_file(std::filesystem::path(temp)/("dac44-child-"+std::to_string(getpid())+"-crop.bin")));
    {ChildTrace trace(temp,ChildTrace::Decoder::Crop,true);CHECK(trace.enabled());
     auto* r=trace.begin(1,100);CHECK(r);trace.mark(r,ChildTrace::Pcm,200);
     trace.mark(r,ChildTrace::Encoded,300);trace.encoder(r,true);}
    std::ifstream partial(std::filesystem::path(temp)/("dac44-child-"+std::to_string(getpid())+"-partial-crop.bin"),std::ios::binary);
    ChildTrace::Extended ext{};CHECK(partial.read(reinterpret_cast<char*>(&ext),sizeof ext));
    CHECK(ext.base.magic==ChildTrace::magic+1&&ext.base.count==1&&ext.reused[0]==1);
    {ChildTrace trace(temp,ChildTrace::Decoder::Crop,true,true);CHECK(trace.enabled());}
    CHECK(std::filesystem::is_regular_file(std::filesystem::path(temp)/("dac44-child-"+std::to_string(getpid())+"-compact-partial-crop.bin")));
    {ChildTrace trace(temp,ChildTrace::Decoder::Crop,true,true,true);CHECK(trace.enabled());}
    CHECK(std::filesystem::is_regular_file(std::filesystem::path(temp)/("dac44-child-"+std::to_string(getpid())+"-compact-shared-partial-crop.bin")));
    std::filesystem::remove_all(temp);
    std::puts("DAC_CHILD_TRACE_CONTRACT_PASS");
}
