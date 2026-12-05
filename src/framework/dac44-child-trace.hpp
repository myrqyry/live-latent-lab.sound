#pragma once
// Qualification-only, process-owned mapping. A reader inspects it only after
// the child exits; completed checkpoints survive even SIGKILL. No per-hop
// filesystem calls, no protocol changes and no PCM/latent data retained.
#include <cstdint>
#include <chrono>
#include <cstdio>
#include <new>
#include <sys/stat.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
namespace sound_dac44 {
class ChildTrace {
public:
    static constexpr uint64_t magic=0x4441435452433031ull;
    static constexpr unsigned capacity=2048;
    enum Stage{HeaderIn,Pcm,Encoded,Latent,Decoded,Header,Reply,Stages};
    struct Row{uint64_t sequence;uint64_t ns[Stages];};
    struct Data{uint64_t magic,count,dropped;Row rows[capacity];};
    struct Extended {Data base;uint64_t reused[capacity/64];};
    static_assert(sizeof(Row)==64&&sizeof(Data)==24+capacity*64);
    enum class Decoder{Unspecified,Full,Crop};
    explicit ChildTrace(const char* directory,Decoder decoder=Decoder::Unspecified,bool partial=false,bool compact=false,bool shared=false) noexcept {
        if(!directory||directory[0]!='/')return;
        int dir=open(directory,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(dir<0)return;
        struct stat st{};
        if(fstat(dir,&st)||st.st_uid!=geteuid()||(st.st_mode&077)){
            close(dir);return;
        }
        const char* suffix=decoder==Decoder::Crop?"-crop":decoder==Decoder::Full?"-full":"";
        char name[64];std::snprintf(name,sizeof name,"dac44-child-%ld%s%s%s%s.bin",(long)getpid(),compact?"-compact":"",shared?"-shared":"",partial?"-partial":"",suffix);
        int fd=openat(dir,name,O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
        if(fd>=0){
            bytes_=partial?sizeof(Extended):sizeof(Data);
            if(ftruncate(fd,bytes_)==0){
                void* p=mmap(nullptr,bytes_,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
                if(p!=MAP_FAILED){if(partial){extended_=new(p) Extended{};data_=&extended_->base;}else data_=new(p) Data{};data_->magic=partial?magic+1:magic;}
            }
            close(fd);
            if(!data_)unlinkat(dir,name,0);
        }
        close(dir);
    }
    ~ChildTrace(){if(data_)munmap(data_,bytes_);}
    ChildTrace(const ChildTrace&)=delete;
    ChildTrace&operator=(const ChildTrace&)=delete;
    bool enabled()const noexcept{return data_!=nullptr;}
    static uint64_t now()noexcept{
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    volatile Row* begin(uint64_t sequence,uint64_t ns)noexcept{
        if(!data_)return nullptr;
        volatile Data* d=data_;
        const auto i=d->count;
        if(i>=capacity){d->dropped=d->dropped+1;return nullptr;}
        auto* r=&d->rows[i];
        r->sequence=sequence;r->ns[HeaderIn]=ns;d->count=i+1;
        return r;
    }
    static void mark(volatile Row* r,Stage stage,uint64_t ns)noexcept{
        if(r)r->ns[stage]=ns;
    }
    void encoder(volatile Row* r,bool reused)noexcept{
        if(!extended_||!r||!reused)return;
        const auto i=r-data_->rows;
        volatile auto* bits=extended_->reused;
        bits[i/64]=bits[i/64]|(uint64_t(1)<<(i%64));
    }
private:
    Data* data_=nullptr;
    Extended* extended_=nullptr;
    size_t bytes_=0;
};
}
