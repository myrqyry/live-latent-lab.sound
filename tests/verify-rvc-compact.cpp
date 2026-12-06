#include "framework/rvc_retrieval.hpp"
#include <cassert>
#include <iostream>
int main(int argc,char**argv){
    assert(argc==2||argc==3);
    if(argc==3){
        rvc_stream::Retrieval full(argv[1],false), automatic(argv[1]);
        assert(automatic.vector_bytes()==full.vector_bytes());
        for(float v:{.25f,1.f,10.f,11.f}){
            std::vector<float>x(768,v),y=x;
            std::array<size_t,8> a{},b{};
            assert(full.blend(x.data(),1,1,a.data())==automatic.blend(y.data(),1,1,b.data())&&x==y&&a==b);
        }
        bool rejected=false;
        try{rvc_stream::Retrieval compact(argv[1],true);}catch(const std::runtime_error&){rejected=true;}
        assert(rejected);std::cout<<"RVC_COMPACT_LOSSY_REJECTED PASS\n";return 0;
    }
    rvc_stream::Retrieval a(argv[1],false), b(argv[1],true), automatic(argv[1]);
    assert(automatic.is_compact()&&automatic.vector_bytes()==b.vector_bytes());
    assert(a.rows()==b.rows()&&a.lists()==b.lists());
    assert(b.vector_bytes()*2==a.vector_bytes());
    std::vector<float>x(768),y=x;
    assert(a.blend(x.data(),1,0)==0&&b.blend(y.data(),1,0)==0&&x==y);
    std::cout<<"RVC_COMPACT_STORAGE PASS\n";
}
