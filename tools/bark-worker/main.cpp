#include "bark.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <csignal>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <sstream>
#include <vector>
#include <unistd.h>
#include <sys/prctl.h>

namespace {
void u16(FILE* f,uint16_t x){fputc(x&255,f);fputc(x>>8,f);}
void u32(FILE* f,uint32_t x){u16(f,x&65535);u16(f,x>>16);}
bool write_wav(FILE* f,const std::vector<int16_t>& pcm){
    const auto bytes=uint32_t(pcm.size()*2);
    fwrite("RIFF",1,4,f);u32(f,36+bytes);fwrite("WAVEfmt ",1,8,f);u32(f,16);
    u16(f,1);u16(f,1);u32(f,24000);u32(f,48000);u16(f,2);u16(f,16);
    fwrite("data",1,4,f);u32(f,bytes);
    for(auto v:pcm)u16(f,uint16_t(v));
    return fflush(f)==0&&!ferror(f);
}
bool number(const char* s,double& x){char* end=nullptr;errno=0;x=strtod(s,&end);return !errno&&end!=s&&!*end&&std::isfinite(x);}
int fail(const char* msg){std::cerr<<"BARK_ERROR "<<msg<<std::endl;return 1;}
}
bool valid_text(const std::string& text){
    return !text.empty()&&text.size()<=160&&text.find_first_not_of(' ')!=std::string::npos&&
        std::all_of(text.begin(),text.end(),[](unsigned char c){return c>=32&&c<=126;});
}
bool valid_options(double seed,double temp,double fine){
    return seed>=0&&seed<=2147483647&&std::floor(seed)==seed&&temp>=.1&&temp<=1&&fine>=.1&&fine<=1;
}
bool render(bark_context* ctx,const std::string& text,double seed,double temp,double fine,std::vector<int16_t>& samples){
    if(!valid_text(text)||!valid_options(seed,temp,fine)||!bark_set_sampling(ctx,uint32_t(seed),float(temp),float(fine)))return false;
    if(!bark_generate_audio(ctx,text.c_str(),8))return false;
    int frames=bark_get_audio_data_size(ctx);const float* pcm=bark_get_audio_data(ctx);
    if(!pcm||frames<2400||frames>16*24000)return false;
    samples.resize(frames);
    double power=0;
    for(int i=0;i<frames;++i){float v=pcm[i];if(!std::isfinite(v))return false;v=std::clamp(v,-1.f,1.f);power+=v*v;samples[i]=int16_t(std::lround(v*32767));}
    return power/frames>=1e-6;
}
int main(int argc,char**argv){
    const bool resident=argc==4&&std::string(argv[3])=="--resident";
    if(!resident&&argc!=6)return fail("expected model, device, and --resident or seed, temperature, fine_temperature");
    auto parent=getppid();
    if(parent<=1||prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=parent)return fail("parent gone");
    std::string device=argv[2];
    if(device!="cuda-hybrid"&&device!="cpu")return fail("explicit cpu or cuda-hybrid required");
    double seed=42,temp=.7,fine=.5;
    std::string text;
    if(!resident){
        if(!number(argv[3],seed)||!number(argv[4],temp)||!number(argv[5],fine)||!valid_options(seed,temp,fine))return fail("invalid sampling parameters");
        std::array<char,161> buf{};
        std::cin.read(buf.data(),buf.size());
        text.assign(buf.data(),size_t(std::cin.gcount()));
        if(!valid_text(text))return fail("1–160 printable ASCII bytes required");
    }
    int fd=dup(STDOUT_FILENO);if(fd<0||dup2(STDERR_FILENO,STDOUT_FILENO)<0)return fail("output isolation failed");
    std::unique_ptr<FILE,decltype(&fclose)> output(fdopen(fd,"wb"),fclose);
    if(!output)return fail("output stream failed");
    auto p=bark_context_default_params();
    p.use_cuda=device=="cuda-hybrid";p.verbosity=bark_verbosity_level::LOW;
    auto ctx=std::unique_ptr<bark_context,decltype(&bark_free)>(bark_load_model(argv[1],p,uint32_t(seed)),bark_free);
    if(!ctx)return fail("model load failed; no alternate backend");
    if(resident){
        u32(output.get(),0x314b5242);if(fflush(output.get()))return fail("handshake failed");
    }
    do {
        if(resident){
            // Bounded ASCII header followed by exactly n text bytes.
            std::array<char,128> header{};
            if(!std::cin.getline(header.data(),header.size()))return std::cin.eof()?0:fail("bad header");
            std::istringstream in(header.data());size_t n;std::string extra;
            if(!(in>>seed>>temp>>fine>>n)||(in>>extra)||n<1||n>160||!valid_options(seed,temp,fine))return fail("bad request");
            text.resize(n);
            if(!std::cin.read(text.data(),n)||!valid_text(text))return fail("bad text");
        }
        std::vector<int16_t> samples;
        if(!render(ctx.get(),text,seed,temp,fine,samples))return fail("generation failed or invalid audio");
        std::cerr<<"BARK_OK device="<<device<<" frames="<<samples.size()<<" load_us="<<bark_get_load_time(ctx.get())<<" eval_us="<<bark_get_eval_time(ctx.get())<<std::endl;
        if(resident)u32(output.get(),uint32_t(samples.size()*2+44));
        if(!write_wav(output.get(),samples))return fail("output failed");
    }while(resident);
    return 0;
}
