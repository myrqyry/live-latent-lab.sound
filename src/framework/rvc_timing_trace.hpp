#pragma once
// Qualification only: one writer per mapping, read after retirement.
// No PCM, model data, callback access, or per-request filesystem operations.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <new>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
namespace rvc_stream {
class TimingTrace {
public:
    static constexpr uint64_t magic=0x52564354494d3031ULL;
    static constexpr unsigned capacity=2048;
    enum class Role{host,child};
    struct Row{uint64_t sequence,ns[6],cpu_ns;};
    struct Data{uint64_t magic,count,dropped;Row rows[capacity];};
    static_assert(sizeof(Row)==64&&sizeof(Data)==24+capacity*64);
    TimingTrace(const char* dir,Role role,pid_t worker) noexcept {
        if(!dir||dir[0]!='/'||worker<=0)return;
        int d=open(dir,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(d<0)return;
        struct stat st{};
        if(fstat(d,&st)||st.st_uid!=geteuid()||(st.st_mode&077)){close(d);return;}
        char name[80];std::snprintf(name,sizeof name,"rvc-timing-%s-%ld.bin",role==Role::host?"host":"child",(long)worker);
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
    ~TimingTrace(){if(data_)munmap(data_,sizeof(Data));}
    TimingTrace(const TimingTrace&)=delete;
    TimingTrace& operator=(const TimingTrace&)=delete;
    bool enabled()const noexcept{return data_!=nullptr;}
    static uint64_t now()noexcept{return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
    static uint64_t thread_cpu()noexcept{timespec ts{};return clock_gettime(CLOCK_THREAD_CPUTIME_ID,&ts)==0?uint64_t(ts.tv_sec)*1000000000+uint64_t(ts.tv_nsec):0;}
    volatile Row* begin(uint64_t seq,uint64_t ns)noexcept{
        if(!data_)return nullptr;
        volatile Data*d=data_;auto i=d->count;
        if(i>=capacity){d->dropped=d->dropped+1;return nullptr;}
        auto*r=&d->rows[i];r->sequence=seq;r->ns[0]=ns;d->count=i+1;return r;
    }
    static void mark(volatile Row*r,unsigned stage,uint64_t ns)noexcept{if(r&&stage<6)r->ns[stage]=ns;}
    static void cpu(volatile Row*r,uint64_t ns)noexcept{if(r)r->cpu_ns=ns;}
private:
    Data* data_=nullptr;
};
}
