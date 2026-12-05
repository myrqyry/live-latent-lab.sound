#pragma once
// Bounded, metadata-only local discovery. Full digest verification is the
// worker's responsibility; discovery never imports, executes or trusts a model.
#include "rvc_streaming_voice_manifest.hpp"
#include <filesystem>
#include <atomic>
#include <mutex>
#include <thread>
#include <fstream>
#include <vector>
namespace rvc_stream {
namespace library_fs=std::filesystem;
struct CheckpointCandidate {std::string label,path,index;};
struct PackageCandidate {std::string label,path,pitch;size_t rate;bool retrieval;};
struct VoiceLibrary {std::vector<CheckpointCandidate> checkpoints;std::vector<PackageCandidate> packages;bool truncated=false,raw_unavailable=false,prepared_unavailable=false;};
inline bool library_file(const library_fs::path&p,uintmax_t max=512ULL*1024*1024){
    std::error_code e;
    if(!library_fs::is_regular_file(p,e)||e)return false;
    auto n=library_fs::file_size(p,e);return !e&&n>0&&n<=max;
}
inline bool library_present(const library_fs::path&p){
    std::error_code e;auto s=library_fs::symlink_status(p,e);
    return s.type()!=library_fs::file_type::not_found;
}
inline std::string library_manifest(const library_fs::path&p){
    std::error_code e;
    if(!library_fs::is_regular_file(library_fs::symlink_status(p,e))||!library_file(p,256))return {};
    std::ifstream f(p,std::ios::binary);char buf[257];f.read(buf,sizeof buf);
    if(!f.eof()||f.bad())return {};
    return std::string(buf,size_t(f.gcount()));
}
inline bool library_index(const library_fs::path&p){
    if(!library_file(p))return false;
    std::ifstream f(p,std::ios::binary);char b[8]{};
    return bool(f.read(b,8))&&std::string_view(b,8)==std::string_view("IwFl\0\3\0\0",8);
}
inline std::string library_label(const library_fs::path&p,const library_fs::path&root){
    auto label=p.lexically_relative(root).generic_string();
    for(auto& c:label)if(static_cast<unsigned char>(c)<32||c=='<'||c=='>')c=' ';
    return label;
}
inline bool library_digest(std::string_view s){
    return s.size()==64&&std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline VoiceLibrary scan_library(const library_fs::path&raw,const library_fs::path&prepared,size_t limit=4096,const std::atomic<bool>* cancel=nullptr){
    namespace fs=library_fs;
    VoiceLibrary out;
    auto walk=[&](const fs::path&root,bool packages){
        std::error_code e;
        if(root.empty())return;
        if(!root.is_absolute()||!fs::is_directory(root,e)||e){
            (packages?out.prepared_unavailable:out.raw_unavailable)=true;return;
        }
        size_t seen=0;
        auto it=fs::recursive_directory_iterator(root,fs::directory_options::skip_permission_denied,e);
        for(;!e&&it!=fs::recursive_directory_iterator();it.increment(e)){
            if((cancel&&cancel->load())||++seen>limit){out.truncated=true;break;}
            const auto p=it->path();const auto name=p.filename().string();
            const auto status=it->symlink_status(e);if(e){e.clear();continue;}
            if(name.empty()||name[0]=='.'||fs::is_symlink(status)||it.depth()>=2)it.disable_recursion_pending();
            if(name.empty()||name[0]=='.'||fs::is_symlink(status))continue;
            if(!packages&&fs::is_regular_file(status)&&p.extension()==".pth"&&library_file(p)){
                auto index=p;index.replace_extension(".index");
                auto label=p;label.replace_extension();
                out.checkpoints.push_back({library_label(label,root),p.string(),library_index(index)?index.string():""});
                if(out.checkpoints.size()>=256){out.truncated=true;break;}
            }
            if(packages&&fs::is_directory(status)){
                if(!library_present(p/"voice.manifest"))continue;
                it.disable_recursion_pending();
                try{
                    auto m=parse_voice_manifest(library_manifest(p/"voice.manifest"));
                    if(!library_file(p/"hubert.onnx")||!library_file(p/"voice.enc.onnx")||!library_file(p/"voice.dec.onnx"))continue;
                    const bool fcpe=library_file(p/"fcpe.onnx"),rmvpe=library_file(p/"rmvpe.onnx");
                    if(fcpe==rmvpe||library_present(p/(fcpe?"rmvpe.onnx":"fcpe.onnx")))continue;
                    const bool indexed=library_present(p/"retrieval.manifest");
                    if(indexed){
                        auto r=library_manifest(p/"retrieval.manifest");
                        const auto prefix="RVS1-RETRIEVAL-V1\n"+m.encoder+"\n"+m.decoder+"\n";
                        if(!fcpe||!library_file(p/"retrieval.index")||r.size()!=prefix.size()+65||
                            r.compare(0,prefix.size(),prefix)||r.back()!='\n'||!library_digest(std::string_view(r).substr(prefix.size(),64)))continue;
                    }else if(library_present(p/"retrieval.index"))continue;
                    out.packages.push_back({library_label(p,root),p.string(),fcpe?"fcpe":"rmvpe",m.sample_rate,indexed});
                    if(out.packages.size()>=256){out.truncated=true;break;}
                }catch(const std::exception&){continue;}
            }
        }
        if(e)out.truncated=true;
    };
    walk(raw,false);walk(prepared,true);
    auto less=[](const auto&a,const auto&b){return a.label<b.label||(a.label==b.label&&a.path<b.path);};
    std::sort(out.checkpoints.begin(),out.checkpoints.end(),less);
    std::sort(out.packages.begin(),out.packages.end(),less);
    return out;
}
struct CatalogSnapshot {VoiceLibrary entries;std::string raw,prepared,status="idle";};
class LibraryScan {
    mutable std::mutex mutex_;
    CatalogSnapshot result_;
    std::thread thread_;
    std::atomic<bool> cancel_{false};
public:
    ~LibraryScan(){cancel_=true;if(thread_.joinable())thread_.join();}
    CatalogSnapshot snapshot()const{std::lock_guard guard(mutex_);return result_;}
    bool start(std::string raw,std::string prepared){
        std::lock_guard guard(mutex_);
        if(result_.status=="scanning")return false;
        if(thread_.joinable())thread_.join();
        cancel_=false;result_={{},std::move(raw),std::move(prepared),"scanning"};
        try{
            thread_=std::thread([this,raw=result_.raw,prepared=result_.prepared]{
                VoiceLibrary entries;std::string status="ready";
                try{entries=scan_library(raw,prepared,4096,&cancel_);}
                catch(...){status="error";}
                std::lock_guard guard(mutex_);result_.entries=std::move(entries);result_.status=std::move(status);
            });
        }catch(...){result_.status="error";return false;}
        return true;
    }
};

}
