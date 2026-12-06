#include "framework/rvc_retrieval.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <iomanip>
using namespace rvc_stream;
int main(int argc,char**argv){
    if(argc!=3)return 2;
    std::ifstream f(argv[2],std::ios::binary|std::ios::ate);
    auto n=f.tellg();if(n<=0||n%(59*768*4)||n>16*59*768*4)return 2;
    std::vector<float> inputs(size_t(n)/4);f.seekg(0);if(!f.read(reinterpret_cast<char*>(inputs.data()),n))return 2;
    Retrieval full(argv[1],false),compact(argv[1],true);
    std::vector<double> timings[2];double max_rel=0,max_abs=0;size_t common=0,all=0,exact=0,frames=0,bypass=0;
    for(size_t t=0;t<inputs.size();t+=59*768){
        std::vector<float> base(inputs.begin()+t,inputs.begin()+t+59*768),a,b;
        std::array<size_t,59*8> na{},nb{};
        for(int repeat=0;repeat<4;++repeat){
            a=base;b=base;
            for(int step=0;step<2;++step){
                int mode=(repeat+step)%2;auto start=std::chrono::steady_clock::now();
                auto count=mode?compact.blend(b.data(),59,.5f,nb.data()):full.blend(a.data(),59,.5f,na.data());
                timings[mode].push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
                (void)count;
            }
        }
        for(size_t j=0;j<59;++j){
            auto p=na.begin()+j*8,q=nb.begin()+j*8;
            if((*p==SIZE_MAX)!=(*q==SIZE_MAX))++bypass;
            if(*p==SIZE_MAX||*q==SIZE_MAX)continue;
            ++frames;exact+=std::equal(p,p+8,q);
            for(auto i=p;i!=p+8;++i)common+=std::find(q,q+8,*i)!=q+8;
            all+=8;
        }
        double delta=0,norm=0;
        for(size_t i=0;i<a.size();++i){double e=double(a[i])-b[i];delta+=e*e;norm+=double(a[i])*a[i];max_abs=std::max(max_abs,std::abs(e));}
        max_rel=std::max(max_rel,std::sqrt(delta/std::max(norm,1e-24)));
    }
    for(auto&t:timings)std::sort(t.begin(),t.end());
    std::cout<<std::setprecision(10)<<"{\"rows\":"<<full.rows()<<",\"fp32_bytes\":"<<full.vector_bytes()<<",\"fp16_bytes\":"<<compact.vector_bytes()
        <<",\"frames\":"<<frames<<",\"neighbor_overlap\":"<<double(common)/all<<",\"exact_order_fraction\":"<<double(exact)/frames<<",\"bypass_mismatch\":"<<bypass
        <<",\"max_relative_l2\":"<<max_rel<<",\"max_abs\":"<<max_abs<<",\"fp32_median_ms\":"<<timings[0][timings[0].size()/2]<<",\"fp16_median_ms\":"<<timings[1][timings[1].size()/2]<<"}\n";
    return all&&bypass==0&&double(common)/all>=.98&&max_rel<=.002&&max_abs<=.01?0:1;
}
