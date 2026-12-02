#include "engines/dac44_onnx.hpp"
#include "framework/dac44_token_file.hpp"
#include "framework/dac44_stream.hpp"
#include <chrono>
#include <fstream>
#include <cstdio>
#include <cstring>
#include <string>
#include <limits>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
namespace {
using namespace sound_dac44;
namespace fs=std::filesystem;
Bytes read(const fs::path& path,size_t limit){
    require(fs::is_regular_file(path),"Input must be a regular file");
    const auto n=fs::file_size(path);require(n&&n<=limit,"Input file exceeds size limit or is empty");
    Bytes b(static_cast<size_t>(n));std::ifstream f(path,std::ios::binary);
    require(bool(f.read(reinterpret_cast<char*>(b.data()),std::streamsize(n)))&&f.peek()==EOF,"Cannot read exact input file");return b;
}
Vec read_pcm(const fs::path& p){
    static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
    auto b=read(p,max_samples*4);require(b.size()%4==0,"PCM must be mono f32le at 44100 Hz");
    Vec out(b.size()/4);for(size_t i=0;i<out.size();++i){uint32_t v=read_u32(b,4*i);std::memcpy(&out[i],&v,4);}return out;
}
void write(const fs::path& p,const Bytes& b){
    // Linux standalone helper. Exclusive create also rejects dangling
    // symlinks and closes the exists()/open() race.
    int fd=::open(p.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
    if(fd<0)throw std::runtime_error("Cannot create output exclusively");
    size_t pos=0;bool ok=true;
    while(pos<b.size()){
        const auto n=::write(fd,b.data()+pos,b.size()-pos);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){ok=false;break;}pos+=size_t(n);
    }
    if(::close(fd))ok=false;
    require(ok,"Output write failed (partial file may remain)");
}
void write_pcm(const fs::path& p,const Vec& pcm){
    Bytes b;b.reserve(pcm.size()*4);
    for(float v:pcm){uint32_t bits;std::memcpy(&bits,&v,4);append_u32(b,bits);}write(p,b);
}
float number(const char* s){
    size_t pos=0;const std::string text(s);float v=std::stof(text,&pos);require(pos==text.size()&&std::isfinite(v),"Invalid number");return v;
}
size_t index(const char* s){
    size_t pos=0;const std::string text(s);require(!text.empty()&&std::all_of(text.begin(),text.end(),[](char c){return c>='0'&&c<='9';}),"Invalid index");
    auto v=std::stoull(text,&pos);require(pos==text.size()&&v<=max_frames,"Invalid index");return size_t(v);
}
void usage(){
    std::puts("sound-dac44-lab (offline; inputs/output mono 44100 Hz f32le; max 8 s)\n"
        "  reconstruct MODEL_DIR INPUT OUTPUT QUALITY\n"
        "  stream MODEL_DIR INPUT OUTPUT QUALITY (contextual offline windows)\n"
        "  morph MODEL_DIR INPUT_A INPUT_B OUTPUT START END QUALITY\n"
        "  freeze MODEL_DIR INPUT OUTPUT START_FRAME LOOP_FRAMES QUALITY\n"
        "  encode MODEL_DIR INPUT OUTPUT.sdac44\n"
        "  decode MODEL_DIR INPUT.sdac44 OUTPUT QUALITY\n"
        "Prefix commands with --cuda to request the CUDA provider (requires GPU runtime).\n"
        "QUALITY: 1..9 (fractional residual interpolation). START/END: 0..1.\n"
        "Existing outputs are not overwritten. No automatic resampling or cloud.");
}
}
int main(int argc,char**argv){
    using namespace sound_dac44;
    if(argc==2&&std::string(argv[1])=="--help"){usage();return 0;}
    bool cuda=argc>1&&std::string(argv[1])=="--cuda";
    if(cuda){--argc;++argv;}
    if(argc<5){usage();return 2;}
    try{
        std::string mode=argv[1];std::filesystem::path models=argv[2],output;
        const bool is_stream=mode=="stream",is_morph=mode=="morph",is_freeze=mode=="freeze",is_encode=mode=="encode",is_decode=mode=="decode";
        require(((mode=="reconstruct"||is_stream)&&argc==6)||(is_morph&&argc==9)||(is_freeze&&argc==8)||(is_encode&&argc==5)||(is_decode&&argc==6),"Invalid command arguments");
        output=argv[is_morph?5:4];require(!std::filesystem::exists(output),"Output already exists");
        Vec a,b;TokenFile tokens{};
        float quality=is_encode?9:number(argv[argc-1]);
        require(quality>=1&&quality<=9,"Quality outside [1,9]");
        float first=0,last=0;size_t anchor=0,loop=0;
        if(is_decode)tokens=unpack(read(argv[3],max_token_bytes));else a=read_pcm(argv[3]);
        if(is_morph){b=read_pcm(argv[4]);require(a.size()==b.size(),"Morph inputs must have identical sample lengths");first=number(argv[6]);last=number(argv[7]);amount(first);amount(last);}
        if(is_freeze){anchor=index(argv[5]);loop=index(argv[6]);auto frames=(a.size()+hop-1)/hop;require(anchor<frames&&loop&&loop<=frames-anchor,"Invalid freeze interval");}
        const auto start=std::chrono::steady_clock::now();Codec c(models,4,cuda?Provider::Cuda:Provider::Cpu);
        const auto ready=std::chrono::steady_clock::now();
        size_t n=is_decode?tokens.samples:a.size();
        if(is_stream){
            auto result=stream_reconstruct(a,{8,12,12,4},[&](const Vec& x){return c.decode(c.latent(c.encode(x),quality),x.size());});
            write_pcm(output,result.audio);
            auto times=result.times_ms;std::sort(times.begin(),times.end());
            std::printf("DAC44_STREAM_OK provider=%s samples=%zu blocks=%zu median_ms=%.2f max_ms=%.2f\n",cuda?"cuda":"cpu",n,times.size(),times[times.size()/2],times.back());
            return 0;
        }
        auto codes=is_decode?std::move(tokens.codes):c.encode(a);
        if(is_encode){write(output,pack(codes,n));}
        else{
            auto z=c.latent(codes,quality);
            if(is_morph)z=morph(z,c.latent(c.encode(b),quality),first,last);
            if(is_freeze)z=freeze(z,anchor,loop);
            auto out=c.decode(z,n);write_pcm(output,out);
        }
        auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};
        std::printf("DAC44_LAB_OK mode=%s provider=%s samples=%zu frames=%zu quality=%.2f init_ms=%.2f process_ms=%.2f\n",mode.c_str(),cuda?"cuda":"cpu",n,codes.frames,quality,ms(start,ready),ms(ready,std::chrono::steady_clock::now()));
        return 0;
    }catch(const std::exception&e){std::fprintf(stderr,"DAC44 Lab: %s\n",e.what());return 1;}
}
