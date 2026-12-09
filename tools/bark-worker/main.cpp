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
int main(int argc,char**argv){
    // An isolated, single-utterance process; stdin carries private prompt,
    // stdout is WAV only. All upstream diagnostic output goes to stderr.
    if(argc!=6)return fail("expected model, device, seed, temperature, fine_temperature");
    auto parent=getppid();
    if(parent<=1||prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=parent)return fail("parent gone");
    std::string device=argv[2];
    if(device!="cuda-hybrid"&&device!="cpu")return fail("explicit cpu or cuda-hybrid required");
    double seed,temp,fine;
    if(!number(argv[3],seed)||seed<0||seed>2147483647||std::floor(seed)!=seed||
       !number(argv[4],temp)||temp<.1||temp>1||!number(argv[5],fine)||fine<.1||fine>1)return fail("invalid sampling parameters");
    std::array<char,161> buf{};
    std::cin.read(buf.data(),buf.size());auto n=std::cin.gcount();
    if(n<=0||n>160)return fail("1–160 ASCII bytes required");
    std::string text(buf.data(),size_t(n));
    bool printable=false;
    for(unsigned char c:text){if(c<32||c>126)return fail("only printable ASCII is qualified");if(c!=' ')printable=true;}
    if(!printable)return fail("empty prompt");
    int fd=dup(STDOUT_FILENO);if(fd<0||dup2(STDERR_FILENO,STDOUT_FILENO)<0)return fail("output isolation failed");
    std::unique_ptr<FILE,decltype(&fclose)> output(fdopen(fd,"wb"),fclose);
    if(!output)return fail("output stream failed");
    auto p=bark_context_default_params();
    p.use_cuda=device=="cuda-hybrid";p.temp=float(temp);p.fine_temp=float(fine);
    p.n_steps_text_encoder=768;p.verbosity=bark_verbosity_level::LOW;
    auto ctx=std::unique_ptr<bark_context,decltype(&bark_free)>(bark_load_model(argv[1],p,uint32_t(seed)),bark_free);
    if(!ctx)return fail("model load failed; no alternate backend");
    if(!bark_generate_audio(ctx.get(),text.c_str(),8))return fail("generation failed");
    int frames=bark_get_audio_data_size(ctx.get());const float* pcm=bark_get_audio_data(ctx.get());
    if(!pcm||frames<2400||frames>16*24000)return fail("invalid audio length");
    std::vector<int16_t> samples(frames);
    double power=0;
    for(int i=0;i<frames;++i){float v=pcm[i];if(!std::isfinite(v))return fail("nonfinite output");v=std::clamp(v,-1.f,1.f);power+=v*v;samples[i]=int16_t(std::lround(v*32767));}
    if(power/frames<1e-6)return fail("silent output");
    std::cerr<<"BARK_OK device="<<device<<" frames="<<frames<<" load_us="<<bark_get_load_time(ctx.get())<<" eval_us="<<bark_get_eval_time(ctx.get())<<std::endl;
    return write_wav(output.get(),samples)?0:1;
}
