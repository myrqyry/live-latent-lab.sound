#pragma once
// Control-thread owned asynchronous local preparation. Never called by audio().
#include <atomic>
#include <chrono>
#include <cerrno>
#include <fcntl.h>
#include <filesystem>
#include <mutex>
#include <signal.h>
#include <spawn.h>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>
extern char** environ;
namespace rvc_stream {
struct ImportResult {
    std::string status="idle",detail,output,helper;
    bool retrieval=false;
};
class ImportJob {
    mutable std::mutex mutex_;
    ImportResult result_;
    std::atomic<bool> cancelled_{false};
    std::thread thread_;
    static constexpr size_t tail_limit=8192;
    static void append(std::string& tail,const char* p,size_t n){
        tail.append(p,n);
        if(tail.size()>tail_limit)tail.erase(0,tail.size()-tail_limit);
    }
    static std::pair<std::string,std::string> execute(std::vector<std::string> args,const std::string& runtime,const std::atomic<bool>& cancel,bool cuda){
        using namespace std::chrono_literals;
        if(cancel.load())return {"cancelled","Cancelled before launch"};
        if(args.empty()||args.front().empty()||args.front()[0]!='/')return {"error","Explicit absolute interpreter path required"};
        std::vector<char*> argv,ep;
        for(auto& a:args)argv.push_back(a.data());
        argv.push_back(nullptr);
        std::vector<std::string> env;
        for(char** p=environ;*p;++p){
            std::string e=*p;
            if(e.rfind("LD_LIBRARY_PATH=",0)&&e.rfind("LD_PRELOAD=",0)&&e.rfind("LD_AUDIT=",0)&&
               e.rfind("PYTHONPATH=",0)&&e.rfind("PYTHONHOME=",0)&&e.rfind("PYTHONSTARTUP=",0)&&
               e.rfind("HF_HUB_OFFLINE=",0)&&e.rfind("TRANSFORMERS_OFFLINE=",0)&&
               e.rfind("OPENBLAS_NUM_THREADS=",0)&&e.rfind("OMP_NUM_THREADS=",0)&&
               (cuda||e.rfind("CUDA_VISIBLE_DEVICES=",0)))env.push_back(std::move(e));
        }
        env.insert(env.end(),{"LD_LIBRARY_PATH="+runtime,"HF_HUB_OFFLINE=1","TRANSFORMERS_OFFLINE=1","OPENBLAS_NUM_THREADS=1","OMP_NUM_THREADS=2","PYTHONDONTWRITEBYTECODE=1","PYTHONNOUSERSITE=1"});
        if(!cuda)env.emplace_back("CUDA_VISIBLE_DEVICES=");
        for(auto& e:env)ep.push_back(e.data());
        ep.push_back(nullptr);
        int fds[2];
        if(pipe2(fds,O_CLOEXEC))return {"error","Cannot create import output pipe"};
        struct Pipe{int* f;~Pipe(){for(int i=0;i<2;++i)if(f[i]>=0)close(f[i]);}} pipe{fds};
        if(fds[0]<3||fds[1]<3||fcntl(fds[0],F_SETFL,O_NONBLOCK)<0)return {"error","Cannot configure import pipe"};
        posix_spawn_file_actions_t actions;
        if(posix_spawn_file_actions_init(&actions))return {"error","Cannot initialize import spawn"};
        struct Actions{posix_spawn_file_actions_t* p;~Actions(){posix_spawn_file_actions_destroy(p);}} act{&actions};
        posix_spawnattr_t attr;
        if(posix_spawnattr_init(&attr))return {"error","Cannot initialize import process group"};
        struct Attr{posix_spawnattr_t* p;~Attr(){posix_spawnattr_destroy(p);}} at{&attr};
        if(posix_spawnattr_setflags(&attr,POSIX_SPAWN_SETPGROUP)||posix_spawnattr_setpgroup(&attr,0)||
           posix_spawn_file_actions_addopen(&actions,0,"/dev/null",O_RDONLY,0)||
           posix_spawn_file_actions_adddup2(&actions,fds[1],1)||posix_spawn_file_actions_adddup2(&actions,1,2))
            return {"error","Cannot configure import spawn"};
        pid_t pid=0;
        int rc=posix_spawn(&pid,args[0].c_str(),&actions,&attr,argv.data(),ep.data());
        if(rc)return {"error","Cannot launch importer (code "+std::to_string(rc)+")"};
        struct ChildGuard{pid_t& p;~ChildGuard(){if(p>0){kill(-p,SIGKILL);int s;while(waitpid(p,&s,0)<0&&errno==EINTR){}}}} child{pid};
        close(fds[1]);fds[1]=-1;
        std::string tail;
        auto drain=[&]{
            char bytes[2048];
            // Bounded drain per iteration so output cannot starve cancellation.
            for(int i=0;i<16;++i){auto n=read(fds[0],bytes,sizeof bytes);if(n<=0)break;append(tail,bytes,size_t(n));}
        };
        auto deadline=std::chrono::steady_clock::now()+180s;
        bool stopping=false,user_cancel=false;
        int status=0;
        for(;;){
            drain();
            siginfo_t info{};
            int n=waitid(P_PID,pid,&info,WEXITED|WNOHANG|WNOWAIT);
            if(n==0&&info.si_pid==pid){
                // Still unreaped: process-group ID cannot be recycled here.
                if(stopping)kill(-pid,SIGKILL);
                pid_t reaped;do{reaped=waitpid(pid,&status,0);}while(reaped<0&&errno==EINTR);
                if(reaped!=pid){pid=0;return {"error","Cannot reap importer"};}
                pid=0;break;
            }
            if(n<0&&errno!=EINTR){if(errno==ECHILD)pid=0;return {"error","Cannot observe importer"};}
            const auto now=std::chrono::steady_clock::now();
            if(!stopping&&(cancel.load()||now>=deadline)){
                user_cancel=cancel.load();stopping=true;
                kill(-pid,SIGTERM);deadline=now+500ms;
            }else if(stopping&&now>=deadline){kill(-pid,SIGKILL);deadline=now+500ms;}
            std::this_thread::sleep_for(20ms);
        }
        drain();
        if(stopping)return {user_cancel?"cancelled":"error",(user_cancel?"Import cancelled. ":"Import timed out. ")+tail};
        if(WIFEXITED(status)&&WEXITSTATUS(status)==0)return {"ready",tail};
        return {"error","Importer failed ("+std::to_string(WIFEXITED(status)?WEXITSTATUS(status):-1)+"). "+tail};
    }
public:
    ~ImportJob(){cancel();if(thread_.joinable())thread_.join();}
    ImportJob()=default;
    ImportJob(const ImportJob&)=delete;
    ImportResult snapshot()const{std::lock_guard lock(mutex_);return result_;}
    void cancel(){cancelled_=true;}
    bool reject(std::string detail){
        std::lock_guard lock(mutex_);
        if(result_.status!="running")result_={"error",std::move(detail),"","",false};
        return false;
    }
    bool start(std::vector<std::string> args,std::string runtime,std::string output,std::string helper,bool retrieval){
        return launch(std::move(args),std::move(runtime),std::move(output),std::move(helper),retrieval,{});
    }
    bool start_check(std::vector<std::string> args,std::string runtime,std::string output,std::string helper,bool retrieval,std::string marker){
        if(marker.empty()||marker.find_first_of("\r\n")!=std::string::npos)return false;
        return launch(std::move(args),std::move(runtime),std::move(output),std::move(helper),retrieval,std::move(marker));
    }
    // Separate explicit GPU qualification only; ordinary imports remain CPU-only.
    bool start_cuda_check(std::vector<std::string> args,std::string runtime,std::string output,std::string marker){
        if(marker.empty()||marker.find_first_of("\r\n")!=std::string::npos)return false;
        return launch(std::move(args),std::move(runtime),std::move(output),"",false,std::move(marker),true);
    }
private:
    static bool has_line(std::string_view text,std::string_view marker){
        while(!text.empty()){
            auto end=text.find('\n');auto line=text.substr(0,end);
            if(line==marker)return true;
            if(end==std::string_view::npos)break;
            text.remove_prefix(end+1);
        }
        return false;
    }
    bool launch(std::vector<std::string> args,std::string runtime,std::string output,std::string helper,bool retrieval,std::string marker,bool cuda=false){
        std::lock_guard lock(mutex_);
        if(result_.status=="running")return false;
        if(thread_.joinable())thread_.join();
        cancelled_=false;
        result_={"running",marker.empty()?"Preparing trusted local voice":"Checking trusted local assets",std::move(output),std::move(helper),retrieval};
        try{
            thread_=std::thread([this,args=std::move(args),runtime=std::move(runtime),expected=result_.output,retrieval,marker=std::move(marker),cuda]()mutable{
                std::pair<std::string,std::string> r;
                try{
                    r=execute(std::move(args),runtime,cancelled_,cuda);
                    if(r.first=="ready"&&!marker.empty()){
                        if(!has_line(r.second,marker))r={"error","Missing completion marker. "+r.second};
                    }else if(r.first=="ready"){
                        namespace fs=std::filesystem;
                        const fs::path p(expected);
                        if(r.second.find("RVC_OBS_IMPORT_READY ")==std::string::npos||
                           !fs::is_directory(p)||!fs::is_regular_file(p/"preparation.json")||
                           !fs::is_regular_file(p/"voice.manifest")||
                           (retrieval&&!fs::is_regular_file(p/"retrieval.manifest")))
                            r={"error","Importer exited without a verified package. "+r.second};
                    }
                }
                catch(const std::exception& e){r={"error",e.what()};}
                catch(...){r={"error","Unknown importer failure"};}
                std::lock_guard guard(mutex_);
                result_.status=std::move(r.first);result_.detail=std::move(r.second);
            });
        }catch(...){result_.status="error";result_.detail="Cannot start import thread";return false;}
        return true;
    }
};
}
