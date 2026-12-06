#include "framework/rvc_import_job.hpp"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
int main(int argc,char**argv){
 using namespace rvc_stream;
 using namespace std::chrono_literals;
 namespace fs=std::filesystem;
 if(argc!=2)return 2;
 char temp[]="/tmp/rvc-import-job-test.XXXXXX";
 auto* tmp=mkdtemp(temp);assert(tmp);
 const fs::path root(tmp);
 struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{root};
 ImportJob job;
 auto wait=[&]{for(int i=0;i<400&&job.snapshot().status=="running";++i)std::this_thread::sleep_for(10ms);return job.snapshot();};
 auto start=[&](const char* mode,const char* name,bool retrieval){
     auto out=(root/name).string();
     return job.start({argv[1],mode,out},"",out,"/helper",retrieval);
 };
 assert(start("ok","verified",true));
 assert(!start("ok","other",false));
 auto r=wait();assert(r.status=="ready"&&r.output==(root/"verified").string()&&r.helper=="/helper"&&r.retrieval&&r.detail.find("fixture ok")!=std::string::npos);
 assert(start("fail","bad",false));
 r=wait();assert(r.status=="error"&&r.detail.find("fixture failure")!=std::string::npos);
 assert(start("false-success","empty",false));
 r=wait();assert(r.status=="error"&&r.detail.find("verified package")!=std::string::npos);
 assert(job.start_check({argv[1],"check-ok",(root/"check").string()},"","/selected","/helper",true,"RVC_PACKAGE_VERIFIED"));
 r=wait();assert(r.status=="ready"&&r.output=="/selected"&&r.helper=="/helper"&&r.retrieval);
 assert(job.start_check({argv[1],"false-success",(root/"check").string()},"","/selected","/helper",true,"RVC_PACKAGE_VERIFIED"));
 r=wait();assert(r.status=="error"&&r.detail.find("completion marker")!=std::string::npos);
 assert(job.start_check({argv[1],"check-fake",(root/"check").string()},"","/selected","/helper",true,"RVC_PACKAGE_VERIFIED"));
 r=wait();assert(r.status=="error");
 setenv("CUDA_VISIBLE_DEVICES","7",1);setenv("PYTHONPATH","/untrusted-inherited",1);
 assert(job.start_check({argv[1],"cpu-env","/unused"},"","","",false,"RVC_ENV_VERIFIED"));
 assert(wait().status=="ready");
 assert(job.start_cuda_check({argv[1],"cuda-env","/unused"},"","/selected","RVC_ENV_VERIFIED"));
 assert(wait().status=="ready");
 setenv("CUDA_VISIBLE_DEVICES","",1);
 assert(job.start_cuda_check({argv[1],"cuda-hidden","/unused"},"","/selected","RVC_ENV_VERIFIED"));
 assert(wait().status=="ready");
 unsetenv("CUDA_VISIBLE_DEVICES");unsetenv("PYTHONPATH");
 for(bool cuda:{false,true}){
 fs::remove(root/"pid");
 if(cuda)assert(job.start_cuda_check({argv[1],"slow",(root/"pid").string()},"","/selected","RVC_DECODER_QUALIFIED"));
 else assert(start("slow","pid",false));
 long child=0;
 for(int i=0;i<400&&!child;++i){std::ifstream f(root/"pid");f>>child;if(!child)std::this_thread::sleep_for(10ms);}
 assert(child>1);
 auto start_cancel=std::chrono::steady_clock::now();job.cancel();
 r=wait();assert(r.status=="cancelled"&&std::chrono::steady_clock::now()-start_cancel<2s);
 // The orphan may briefly remain a zombie, but must not keep running.
 bool gone=false;
 for(int i=0;i<100&&!gone;++i){
     std::ifstream f("/proc/"+std::to_string(child)+"/stat");
     std::string line;std::getline(f,line);auto n=line.rfind(')');
     gone=!f|| (n!=std::string::npos&&n+2<line.size()&&line[n+2]=='Z');
     if(!gone)std::this_thread::sleep_for(10ms);
 }
 assert(gone);
 }
 std::cout<<"RVC_IMPORT_JOB PASS success failure false-success duplicate running cancellation descendant terminated\n";
}
