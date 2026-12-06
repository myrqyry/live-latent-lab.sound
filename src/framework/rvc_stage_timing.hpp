#pragma once
// Opt-in native worker diagnostics. No audio callback or per-stage file I/O.
#include "rvc_timing_trace.hpp"
#include <sys/resource.h>
namespace rvc_stream {
class StageTiming {
public:
    static constexpr uint64_t magic=0x5256435354473031ULL;
    static constexpr unsigned capacity=2048;
    enum Stage{Begin,Input,Pitch,Prepare,Content,Features,Encoder,Slice,Decoder,Output,count};
    struct Row{uint64_t sequence,wall[count],cpu[count],voluntary[count],involuntary[count];};
    struct Data{uint64_t magic,used,dropped;Row rows[capacity];};
    static_assert(sizeof(Row)==8+32*count);
    explicit StageTiming(const char*dir)noexcept{
        if(!dir||dir[0]!='/')return;
        int d=open(dir,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(d<0)return;
        struct stat st{};
        if(fstat(d,&st)||st.st_uid!=geteuid()||(st.st_mode&077)){close(d);return;}
        char name[64];std::snprintf(name,sizeof name,"rvc-stage-%ld.bin",(long)getpid());
        int fd=openat(d,name,O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
        if(fd>=0){
            if(ftruncate(fd,sizeof(Data))==0){
                void*p=mmap(nullptr,sizeof(Data),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
                if(p!=MAP_FAILED){data_=new(p) Data{};data_->magic=magic;}
            }
            close(fd);if(!data_)unlinkat(d,name,0);
        }
        close(d);
    }
    ~StageTiming(){if(data_)munmap(data_,sizeof(Data));}
    StageTiming(const StageTiming&)=delete;
    StageTiming&operator=(const StageTiming&)=delete;
    bool enabled()const noexcept{return data_!=nullptr;}
    volatile Row* begin(uint64_t sequence)noexcept{
        if(!data_)return nullptr;
        volatile Data*d=data_;auto i=d->used;
        if(i>=capacity){d->dropped=d->dropped+1;return nullptr;}
        auto*r=&d->rows[i];r->sequence=sequence;d->used=i+1;return r;
    }
    static void mark(volatile Row*r,unsigned stage)noexcept{
        if(!r||stage>=count)return;
        struct rusage ru{};
        if(getrusage(RUSAGE_THREAD,&ru)!=0)return;
        r->cpu[stage]=TimingTrace::thread_cpu();
        r->voluntary[stage]=uint64_t(ru.ru_nvcsw);
        r->involuntary[stage]=uint64_t(ru.ru_nivcsw);
        r->wall[stage]=TimingTrace::now();
    }
private:
    Data*data_=nullptr;
};
}
