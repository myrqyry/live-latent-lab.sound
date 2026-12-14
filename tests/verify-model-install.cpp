#include "framework/model_install.hpp"
#include <iostream>
#include <chrono>
using namespace sound_model_install;
using namespace std::chrono_literals;
static Result wait(Job& j){
 for(int i=0;i<1200;++i){auto r=j.snapshot();if(r.phase!=Phase::Running)return r;std::this_thread::sleep_for(50ms);}
 j.cancel();return {};
}
int main(int argc,char**argv){
 if(argc!=2)return 2;
 fs::path root=argv[1];fs::create_directories(root/"fresh");fs::create_directories(root/"bad");fs::create_directories(root/"wronghash");fs::create_directories(root/"cancel");
 Job j;bool ok=j.start(gtcrn,root/"fresh")&&wait(j).phase==Phase::Ready;
 auto file=root/"fresh"/gtcrn.filename;auto stamp=fs::last_write_time(file);
 ok=ok&&j.start(gtcrn,root/"fresh")&&wait(j).phase==Phase::Ready&&fs::last_write_time(file)==stamp;
 std::cout<<"MODEL_INSTALL_CACHE "<<ok<<std::endl;
 {std::ofstream f(root/"bad"/gtcrn.filename);f<<"preserve existing file";}
 bool reject=j.start(gtcrn,root/"bad")&&wait(j).phase==Phase::Error&&fs::file_size(root/"bad"/gtcrn.filename)==22;
 std::cout<<"MODEL_INSTALL_NO_REPLACE "<<reject<<std::endl;ok&=reject;
 auto wrong=gtcrn;wrong.sha="0000000000000000000000000000000000000000000000000000000000000000";
 bool mismatch=j.start(wrong,root/"wronghash")&&wait(j).phase==Phase::Error&&fs::is_empty(root/"wronghash");
 std::cout<<"MODEL_INSTALL_BAD_HASH "<<mismatch<<std::endl;ok&=mismatch;
 bool started=j.start(gtcrn,root/"cancel");j.cancel();
 bool cancelled=started&&wait(j).phase==Phase::Cancelled&&fs::is_empty(root/"cancel");
 std::cout<<"MODEL_INSTALL_CANCEL "<<cancelled<<std::endl;ok&=cancelled;
 return ok?0:1;
}
