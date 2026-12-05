#include "framework/rvc_retrieval.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace rvc_stream;
int main(int argc,char**argv){
 try {
    if(argc!=2&&argc!=5)return 2;
    Retrieval r(argv[1]);
    std::vector<float> q(768,0.f);
    if(argc==5){
        std::ifstream in(argv[2],std::ios::binary|std::ios::ate);
        auto n=in.tellg();
        if(n<=0||n>60*768*4||n%(768*4))return 2;
        q.resize(size_t(n)/4);in.seekg(0);
        if(!in.read(reinterpret_cast<char*>(q.data()),n))return 2;
    }
    auto original=q;
    assert(r.blend(q.data(),q.size()/768,0.f)==0&&q==original);
    auto begin=std::chrono::steady_clock::now();
    auto count=r.blend(q.data(),q.size()/768,argc==5?std::stof(argv[4]):1.f);
    auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    for(float x:q)assert(std::isfinite(x));
    if(argc==5){
        std::ofstream out(argv[3],std::ios::binary);
        if(!out.write(reinterpret_cast<const char*>(q.data()),q.size()*4))return 2;
    }
    std::cout<<"RVC_RETRIEVAL rows="<<r.rows()<<" lists="<<r.lists()<<" blended="<<count<<" ms="<<ms<<" PASS\n";
 } catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}
