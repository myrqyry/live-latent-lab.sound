#include "framework/model_install.hpp"
#include <chrono>
#include <iostream>
using namespace sound_model_install;
using namespace std::chrono_literals;
static Result wait(Job& job) {
 for(int i=0;i<200;++i) {
  auto r=job.snapshot();
  if(r.phase!=Phase::Running)return r;
  std::this_thread::sleep_for(5ms);
 }
 job.cancel();return {};
}
int main(int argc,char** argv) {
 if(argc!=2)return 2;
 const fs::path root=argv[1];
 if(!fs::create_directory(root))return 2;
 const char* digest="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
 const Model first{nullptr,"first",3,digest},second{nullptr,"second",3,digest};
 {std::ofstream f(root/"first",std::ios::binary);f<<"abc";}
 const auto first_stamp=fs::last_write_time(root/"first");
 Job j;const std::vector<Model> set{first,second};
 bool started=j.start_all(set,root);
 auto incomplete=wait(j);
 bool missing=started&&incomplete.phase==Phase::Error&&incomplete.detail.find("second")!=std::string::npos
  &&incomplete.bytes==3&&incomplete.total==6&&!fs::exists(root/"second");
 {std::ofstream f(root/"second",std::ios::binary);f<<"bad";}
 const auto bad_stamp=fs::last_write_time(root/"second");
 started=j.start_all(set,root);auto bad=wait(j);
 bool mismatch=started&&bad.phase==Phase::Error&&bad.detail.find("second")!=std::string::npos
  &&fs::last_write_time(root/"second")==bad_stamp;
 {std::ofstream f(root/"second",std::ios::binary|std::ios::trunc);f<<"abc";}
 const auto second_stamp=fs::last_write_time(root/"second");
 started=j.start_all(set,root);auto complete=wait(j);
 bool ready=started&&complete.phase==Phase::Ready&&complete.path==root.string()&&complete.bytes==6&&complete.total==6
  &&fs::last_write_time(root/"first")==first_stamp&&fs::last_write_time(root/"second")==second_stamp;
 bool pack=ddsp_set.size()==12&&std::string(ddsp_set.back().filename)=="extract_features_micro.tflite"&&ddsp_set.back().url;
 for(size_t i=0;i<std::size(ddsp::instruments);++i)
  pack&=!ddsp_set[i].url&&std::string(ddsp_set[i].filename)==std::string(ddsp::instruments[i].name)+".tflite"
    &&ddsp_set[i].size==ddsp::instruments[i].bytes&&ddsp_set[i].sha==ddsp::instruments[i].sha;
 std::cout<<"MODEL_INSTALL_LOCAL missing="<<missing<<" corrupt="<<mismatch<<" complete="<<ready<<" ddsp_pack="<<pack<<"\n";
 return missing&&mismatch&&ready&&pack?0:1;
}
