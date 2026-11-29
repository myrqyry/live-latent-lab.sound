// Isolated codec.cpp process, inherited AF_UNIX socket, no network listener.
#include "engines/dac_codec.hpp"
#include "framework/dac_native_protocol.hpp"
#include <samplerate.h>
#include <sys/socket.h>
#include <sys/prctl.h>
#include <unistd.h>
#include <signal.h>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <array>
namespace {
bool transfer(void* ptr,size_t size,bool write){
    auto*p=static_cast<char*>(ptr);
    while(size){
        auto n=write?send(0,p,size,MSG_NOSIGNAL):recv(0,p,size,0);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return false;p+=n;size-=size_t(n);
    }
    return true;
}
sound_dac::Vec resample(const sound_dac::Vec& in,size_t n,double ratio){
    sound_dac::Vec out(n);
    SRC_DATA d{};d.data_in=in.data();d.input_frames=long(in.size());d.data_out=out.data();
    d.output_frames=long(n);d.src_ratio=ratio;d.end_of_input=1;
    if(src_simple(&d,SRC_SINC_FASTEST,1)||d.input_frames_used!=long(in.size())||d.output_frames_gen!=long(n))
        throw std::runtime_error("DAC resample geometry");
    return out;
}
}
int main(int argc,char**argv){
    using namespace sound_dac;
    if(argc!=3||std::strcmp(argv[2],"vulkan"))return 2;
    const auto parent=getppid();
    if(parent<=1||prctl(PR_SET_PDEATHSIG,SIGKILL)||getppid()!=parent)return 3;
    try{
        // This candidate is restricted to the qualified speech-model geometry.
        Codec codec(argv[1],true);
        Vec input(window),output;
        std::array<Vec,8> host_cache;
        uint64_t generation=0;

        uint32_t last=0;
        for(;;){
            Request r{};
            if(!transfer(&r,sizeof r,false))return 0;
            if(!valid(r)||r.sequence!=last+1||!transfer(input.data(),input.size()*sizeof(float),false))return 4;
            last=r.sequence;
            if(!std::all_of(input.begin(),input.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1.f;}))return 5;
            auto decoded=codec.process_lazy(window/2,[&]{return resample(input,window/2,.5);},
                int(r.codebooks),{r.mode,r.amount,r.seed},int64_t(r.sequence-1)*8-8);
            const auto phase=codec.last_phase();
            const auto current=codec.stats().encodes;
            if(current!=generation){
                for(auto&v:host_cache)v.clear();
                generation=current;
            }
            if(phase<0||host_cache[phase].empty()){
                output=resample(decoded,window,2.);
                for(float&v:output)v=std::clamp(v,-1.f,1.f);
                if(phase>=0)host_cache[phase]=std::move(output);
            }
            auto&out=phase>=0?host_cache[phase]:output;
            Reply reply{magic,r.sequence,0,uint32_t(out.size())};
            if(!transfer(&reply,sizeof reply,true)||!transfer(out.data(),out.size()*sizeof(float),true))return 0;
        }
    }catch(const std::exception&e){std::fprintf(stderr,"DAC native: %s\n",e.what());return 1;}
}
