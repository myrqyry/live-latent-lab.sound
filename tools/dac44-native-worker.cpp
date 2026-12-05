// Isolated native CUDA inference. Private inherited Unix socket only.
#include "engines/dac44_onnx.hpp"
#include "framework/dac44_live_protocol.hpp"
#include "framework/dac44-child-trace.hpp"
#include "dac44-live-crop-package.hpp"
#include "dac44-live-encoder-package.hpp"
#include <cstdlib>
#include <sys/socket.h>
#include <sys/prctl.h>
#include <unistd.h>
#include <signal.h>
#include <cerrno>
#include <cstdio>
namespace {
bool transfer(void* ptr,size_t size,bool write){
    auto*p=static_cast<char*>(ptr);
    while(size){auto n=write?send(0,p,size,MSG_NOSIGNAL):recv(0,p,size,0);
        if(n<0&&errno==EINTR)continue;if(n<=0)return false;p+=n;size-=size_t(n);}
    return true;
}
}
int main(int argc,char**argv){
    using namespace sound_dac44;
    if(argc!=3||std::string(argv[2])!="cuda")return 2;
    const auto parent=getppid();
    if(parent<=1||prctl(PR_SET_PDEATHSIG,SIGKILL)||getppid()!=parent)return 3;
    try{
        const bool crop=live_crop_requested(std::getenv("SOUND_DAC44_LIVE_CROP"));
        auto model=crop?verified_live_crop(argv[1]):std::vector<char>{};
        const bool partial=live_crop_requested(std::getenv("SOUND_DAC44_LIVE_ENCODER"));
        auto encoder=partial?verified_live_encoder(argv[1]):EncoderModels{};
        const bool compact=live_crop_requested(std::getenv("SOUND_DAC44_COMPACT_ARENA"));
        const bool shared=live_crop_requested(std::getenv("SOUND_DAC44_SHARED_ARENA"));
        Codec codec(argv[1],4,Provider::Cuda,{},model,encoder.seed,encoder.partial,compact,shared);
        std::fprintf(stderr,"DAC44_ARENA_MODE=%s\n",shared?"shared":compact?"compact":"default");
        std::vector<char>().swap(encoder.seed);std::vector<char>().swap(encoder.partial);
        std::vector<char>().swap(model);
        ChildTrace trace(std::getenv("SOUND_DAC44_CHILD_TRACE_DIR"),crop?ChildTrace::Decoder::Crop:ChildTrace::Decoder::Full,partial,compact,shared);
        std::fprintf(stderr,"DAC44_DECODER_MODE=%s\n",crop?"live-crop-v1":"full");
        std::fprintf(stderr,"DAC44_ENCODER_MODE=%s\n",partial?"partial-v1":"full");
        LiveEdit edit;Vec pcm(live_window);uint32_t last=0;
        for(;;){
            Request r{};if(!transfer(&r,sizeof r,false))return 0;
            if(!valid(r)||last==UINT32_MAX||r.sequence!=last+1)return 4;
            auto* row=trace.enabled()?trace.begin(r.sequence,ChildTrace::now()):nullptr;
            auto mark=[&](ChildTrace::Stage stage){if(row)trace.mark(row,stage,ChildTrace::now());};
            if(!transfer(pcm.data(),pcm.size()*sizeof(float),false))return 4;
            mark(ChildTrace::Pcm);last=r.sequence;
            const auto reused=codec.live_encoder_reuses();
            auto codes=codec.encode_live(pcm,last);
            mark(ChildTrace::Encoded);
            trace.encoder(row,partial&&codec.live_encoder_reuses()>reused);
            auto z=codec.latent(codes,float(r.quality)/100.f);
            edit.apply(z,{r.quality,r.mode,r.length,r.amount},int64_t(last-1)*8-12);
            mark(ChildTrace::Latent);
            auto out=codec.decode_live(z);for(auto& v:out)v=std::clamp(v,-1.f,1.f);
            mark(ChildTrace::Decoded);
            Reply reply{magic,last,0,uint32_t(out.size())};
            if(!transfer(&reply,sizeof reply,true))return 0;
            mark(ChildTrace::Header);
            if(!transfer(out.data(),out.size()*sizeof(float),true))return 0;
            mark(ChildTrace::Reply);
        }
    }catch(const std::exception&e){std::fprintf(stderr,"DAC44 native: %s\n",e.what());return 1;}
}
