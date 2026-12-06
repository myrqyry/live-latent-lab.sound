#include "framework/rvc_voice_library.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace rvc_stream;
namespace fs=std::filesystem;
int main(int argc,char**argv){
 if(argc==3){
    auto c=scan_library(argv[1],argv[2]);
    std::cout<<"RVC_LIBRARY checkpoints="<<c.checkpoints.size()<<" packages="<<c.packages.size()<<" truncated="<<c.truncated<<"\n";
    for(auto&v:c.checkpoints)std::cout<<v.label<<" index="<<(!v.index.empty())<<"\n";
    for(auto&v:c.packages)std::cout<<v.label<<" "<<v.rate<<" "<<v.pitch<<" indexed="<<v.retrieval<<"\n";
    return c.checkpoints.empty()||c.packages.empty();
 }
 char temp[]="/tmp/rvc-library-test.XXXXXX";auto* name=mkdtemp(temp);assert(name);
 fs::path root(name);struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{root};
 auto put=[](fs::path p,std::string s){fs::create_directories(p.parent_path());std::ofstream(p,std::ios::binary)<<s;};
 const std::string hash(64,'a'),dec(64,'b');
 const auto manifest="RVS1-VOICE-V1 40000 192 768 0\n"+hash+"  voice.enc.onnx\n"+dec+"  voice.dec.onnx\n";
 auto make=[&](const char* name,bool fcpe,bool index){
    auto p=root/"packages"/name;
    for(auto n:{"hubert.onnx","voice.enc.onnx","voice.dec.onnx"})put(p/n,"x");
    put(p/(fcpe?"fcpe.onnx":"rmvpe.onnx"),"x");
    put(p/"voice.manifest",manifest);
    if(index){put(p/"retrieval.index","x");put(p/"retrieval.manifest","RVS1-RETRIEVAL-V1\n"+hash+"\n"+dec+"\n"+hash+"\n");}
 };
 make("ordinary",false,false);make("indexed",true,true);make("broken",true,true);
 put(root/"packages/broken/retrieval.manifest","bad");
 make(".scratch",true,false);
 make("ambiguous",true,false);put(root/"packages/ambiguous/rmvpe.onnx","x");
 put(root/"raw/Voice A/model.pth","x");
 std::string idx("IwFl\0\3\0\0",8);put(root/"raw/Voice A/model.index",idx);
 put(root/"raw/Voice B/model.pth","x");put(root/"raw/Voice B/model.index","wrong");
 put(root/"raw/Voice C/other.pth","x");put(root/"raw/Voice C/model.index",idx);
 fs::create_directory_symlink(root/"raw/Voice A",root/"raw/alias");
 auto c=scan_library(root/"raw",root/"packages");
 assert(c.checkpoints.size()==3&&c.packages.size()==2&&!c.truncated);
 assert(c.checkpoints[0].label=="Voice A/model"&&!c.checkpoints[0].index.empty());
 assert(c.checkpoints[1].index.empty()&&c.checkpoints[2].index.empty());
 assert(c.packages[0].retrieval&&c.packages[0].pitch=="fcpe"&&c.packages[0].rate==40000);
 assert(!c.packages[1].retrieval&&c.packages[1].pitch=="rmvpe");
 const std::string mixed(64,'c');
 const auto report=[&](const std::string& source,const std::string& candidate){
    return "{\"schema\":\"rvc-decoder-precision-v1\",\"pass\":true,\"source_sha256\":\""+source+"\",\"candidate_sha256\":\""+candidate+"\"}";
 };
 make("optimized",true,true);
 auto opt=root/"packages/optimized";
 put(opt/"voice.manifest","RVS1-VOICE-V1 40000 192 768 0\n"+hash+"  voice.enc.onnx\n"+mixed+"  voice.dec.onnx\n");
 put(opt/"retrieval.manifest","RVS1-RETRIEVAL-V1\n"+hash+"\n"+mixed+"\n"+hash+"\n");
 put(opt/"decoder-precision.json",report(dec,mixed));
 make("bad-report",true,false);put(root/"packages/bad-report/decoder-precision.json",report(dec,mixed));
 put(root/"qualification/one/report.json",report(dec,mixed));
 put(root/"qualification/one/candidate-unseeded.onnx","x");
 auto extended=scan_library(root/"raw",root/"packages",4096,nullptr,root/"qualification");
 auto find=[&](const char* name)->const PackageCandidate&{for(auto&v:extended.packages)if(v.label==name)return v;throw std::runtime_error(name);};
 assert(find("optimized").precision=="mixed metadata");
 assert(find("bad-report").precision=="invalid precision metadata");
 assert(find("indexed").precision=="no precision report");
 assert(related_variant(find("indexed"),find("optimized")));
 assert(!related_variant(find("ordinary"),find("optimized")));
 assert(qualification_matches(extended,find("indexed"))==1);
 assert(qualification_matches(extended,find("optimized"))==0);
 fs::remove_all(opt);fs::remove_all(root/"packages/bad-report");
 assert(scan_library(root/"raw",root/"packages",2).truncated);
 auto unavailable=scan_library("relative",root/"missing");
 assert(unavailable.checkpoints.empty()&&unavailable.raw_unavailable&&unavailable.prepared_unavailable);
 auto only=scan_library(root/"raw","");
 assert(only.checkpoints.size()==3&&!only.raw_unavailable&&!only.prepared_unavailable);
 LibraryScan scan;assert(scan.start((root/"raw").string(),(root/"packages").string()));
 for(int i=0;i<1000&&scan.snapshot().status=="scanning";++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 auto snap=scan.snapshot();assert(snap.status=="ready"&&snap.entries.checkpoints.size()==3&&snap.entries.packages.size()==2);
 std::cout<<"RVC_LIBRARY PASS\n";
}
