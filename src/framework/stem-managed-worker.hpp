#pragma once
// Linux worker-thread-only private process. Never use a global socket or kill
// a process obtained from a file. Own the child PID until waitpid reaps it.
#include "../runtime/posix-child.hpp"
#include <chrono>
#include <thread>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <cerrno>
#include <fcntl.h>
#include <spawn.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
namespace stts {
class StemManagedWorker {
public:
    StemManagedWorker()=default;
    StemManagedWorker(const StemManagedWorker&)=delete;
    StemManagedWorker& operator=(const StemManagedWorker&)=delete;
    ~StemManagedWorker(){stop();}
    const std::string& path()const{return path_;}
    pid_t pid()const{return child_.pid()>0?child_.pid():0;}
    std::string error()const{
        if(dir_.empty())return {};
        std::ifstream f(dir_+"/worker.log",std::ios::binary|std::ios::ate);
        if(!f)return {};
        auto size=f.tellg();if(size<0)return {};
        f.seekg(size>2048?size-std::streamoff(2048):std::streampos(0));
        std::string out((std::istreambuf_iterator<char>(f)),{});
        return out;
    }
    bool start(const std::string& script,const std::string& profile,
               const std::string& python,const std::string& model,const std::string& safetensors){
        std::error_code ec;
        if(script.empty()||!std::filesystem::is_regular_file(script,ec)||!make_endpoint())return false;
        std::vector<std::string> args{"python3","-E","-s","-B",script,"run",profile,
            "--socket",path_,"--parent-pid",std::to_string(getpid())};
        if(!python.empty()){args.push_back("--python");args.push_back(python);}
        if(!model.empty()){args.push_back("--model");args.push_back(model);}
        if(!safetensors.empty()){args.push_back("--safetensors-package");args.push_back(safetensors);}
        return spawn(args);
    }
    bool start_native(const std::string& helper,const std::string& model,
                      const std::vector<std::string>& extra_args={}){
        std::error_code ec;
        if(helper.empty()||model.empty()||!std::filesystem::is_regular_file(helper,ec)||
           access(helper.c_str(),X_OK)||!make_endpoint())return false;
        std::vector<std::string> args{helper,"--model",model,"--socket",path_,
            "--parent-pid",std::to_string(getpid())};
        args.insert(args.end(),extra_args.begin(),extra_args.end());
        return spawn(args);
    }
    bool start_reader(const std::string& helper,const std::string& assets,int pair_fd=-1){
        namespace fs=std::filesystem;
        std::error_code ec;
        if(!fs::path(helper).is_absolute()||!fs::path(assets).is_absolute()||
           !fs::is_regular_file(helper,ec)||access(helper.c_str(),X_OK)||
           !fs::is_directory(assets,ec)||!make_endpoint())return false;
        std::vector<std::string> args{helper,"--assets",assets,"--socket",path_,
            "--parent-pid",std::to_string(getpid())};
        if(pair_fd>=3){args.push_back("--moshi-pair-pressure-fd");args.push_back(std::to_string(pair_fd));}
        return spawn(args,pair_fd);
    }
    bool start_scylla(const std::string& helper,const std::string& generation,
                     const std::string& bundle,const std::string& designs,const std::string& preview){
        namespace fs=std::filesystem;
        std::error_code ec;
        if((generation!="v2"&&generation!="v4")||!fs::path(helper).is_absolute()||
           !fs::is_regular_file(helper,ec)||access(helper.c_str(),X_OK)||
           !fs::is_regular_file(fs::path(bundle)/"manifest.json",ec)||
           !fs::is_directory(designs,ec)||(!preview.empty()&&!fs::is_directory(preview,ec))||!make_endpoint())return false;
        // Allocate a private scratch child under the selected volume so even
        // forced worker shutdown can remove its partially prepared graph.
        std::string pattern=(fs::path(preview.empty()?dir_:preview)/"lll-scylla-XXXXXX").string();
        if(!mkdtemp(pattern.data()))return false;
        scratch_=std::move(pattern);
        std::vector<std::string> args{helper,generation,"--bundle",bundle,"--design-dir",designs,
            "--socket",path_,"--parent-pid",std::to_string(getpid()),"--preview-root",scratch_};
        return spawn(args);
    }
    bool start_meanvc2(const std::string& helper,const std::string& model,const std::string& reference){
        namespace fs=std::filesystem;
        std::error_code ec;
        if(!fs::path(helper).is_absolute()||!fs::path(model).is_absolute()||!fs::path(reference).is_absolute()||
           !fs::is_regular_file(helper,ec)||access(helper.c_str(),X_OK)||
           !fs::is_regular_file(model,ec)||!fs::is_regular_file(reference,ec)||!make_endpoint())return false;
        std::vector<std::string> args{helper,model,reference,path_,"--managed",std::to_string(getpid())};
        return spawn(args);
    }
    bool start_crepe(const std::string& helper,const std::string& model,const std::string& device){
        namespace fs=std::filesystem;
        std::error_code ec;
        if(!fs::path(helper).is_absolute()||!fs::path(model).is_absolute()||
           !fs::is_regular_file(helper,ec)||access(helper.c_str(),X_OK)||
           !fs::is_regular_file(model,ec)||(device!="cpu"&&device!="cuda-hybrid")||!make_endpoint())return false;
        std::vector<std::string> args{helper,"--model",model,path_,std::to_string(getpid()),device};
        return spawn(args);
    }
    bool start_resonator(const std::string& helper,const std::string& models,const std::string& device){
        namespace fs=std::filesystem;std::error_code ec;
        if(!fs::path(helper).is_absolute()||!fs::path(models).is_absolute()||
           !fs::is_regular_file(helper,ec)||access(helper.c_str(),X_OK)||
           !fs::is_regular_file(fs::path(models)/"encoder.onnx",ec)||
           !fs::is_regular_file(fs::path(models)/"decoder.onnx",ec)||
           (device!="cpu"&&device!="cuda-hybrid")||!make_endpoint())return false;
        std::vector<std::string> args{helper,models,path_,std::to_string(getpid()),device};
        return spawn(args);
    }
    bool start_rave(const std::string& helper,const std::string& model,bool context=false){
        namespace fs=std::filesystem;
        std::error_code ec;
        if(!fs::path(helper).is_absolute()||!fs::path(model).is_absolute()||
           !fs::is_regular_file(helper,ec)||access(helper.c_str(),X_OK)||
           !fs::is_regular_file(fs::path(model)/"config.json",ec)||
           !fs::is_regular_file(fs::path(model)/"model.safetensors",ec)||!make_endpoint())return false;
        std::vector<std::string> args{helper,model,path_,std::to_string(getpid())};
        if(context)args.push_back("--context");
        return spawn(args);
    }
private:
    bool make_endpoint(){
        if(child_.pid()>0||!dir_.empty())return false;
        char temp[]="/tmp/lll-stem-worker-XXXXXX";
        auto* dir=mkdtemp(temp);if(!dir)return false;
        dir_=dir;path_=dir_+"/model.sock";return true;
    }
    bool spawn(std::vector<std::string>& args,int inherited_fd=-1){
        std::vector<char*> argv;for(auto& a:args)argv.push_back(a.data());argv.push_back(nullptr);
        posix_spawn_file_actions_t actions;
        if(posix_spawn_file_actions_init(&actions))return false;
        bool ok=!posix_spawn_file_actions_addopen(&actions,0,"/dev/null",O_RDONLY,0)&&
            !posix_spawn_file_actions_addopen(&actions,1,(dir_+"/worker.log").c_str(),O_WRONLY|O_CREAT|O_EXCL,0600)&&
            !posix_spawn_file_actions_adddup2(&actions,1,2);
        if(ok&&inherited_fd>=3)ok=!posix_spawn_file_actions_adddup2(&actions,inherited_fd,inherited_fd);
        pid_t pid=0;
        if(ok)ok=posix_spawnp(&pid,argv[0],&actions,nullptr,argv.data(),environ)==0;
        posix_spawn_file_actions_destroy(&actions);
        if(ok)child_.adopt(pid);
        return ok;
    }
public:
    bool alive(){
        int status=0;
        return child_.poll(status)==starter::runtime::ChildState::running;
    }
    template<class Current,class Duration>
    bool wait_ready(Current current,Duration timeout){
        auto until=std::chrono::steady_clock::now()+timeout;
        while(current()&&std::chrono::steady_clock::now()<until&&alive()){
            struct stat s{};
            if(lstat(path_.c_str(),&s)==0&&S_ISSOCK(s.st_mode)&&s.st_uid==geteuid()&&!(s.st_mode&077))return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return false;
    }
    void stop(){
        child_.stop(std::chrono::milliseconds(200));
        if(!scratch_.empty()){
            std::error_code ec;
            std::filesystem::remove_all(scratch_,ec);
            scratch_.clear();
        }
        if(!dir_.empty()){
            unlink(path_.c_str());unlink((dir_+"/worker.log").c_str());rmdir(dir_.c_str());
            dir_.clear();path_.clear();
        }
    }
private:
    starter::runtime::PosixChild child_;
    std::string dir_,path_,scratch_;
};
}
