#include "framework/rvc_retrieval.hpp"
#include <cassert>
#include <iostream>
int main(int argc,char**argv){
    assert(argc==2||argc==3);
    if(argc==3){
        rvc_stream::Retrieval full(argv[1]);
        bool rejected=false;
        try{rvc_stream::Retrieval compact(argv[1],true);}catch(const std::runtime_error&){rejected=true;}
        assert(rejected);std::cout<<"RVC_COMPACT_LOSSY_REJECTED PASS\n";return 0;
    }
    rvc_stream::Retrieval a(argv[1]), b(argv[1],true);
    assert(a.rows()==b.rows()&&a.lists()==b.lists());
    assert(b.vector_bytes()*2==a.vector_bytes());
    std::vector<float>x(768),y=x;
    assert(a.blend(x.data(),1,0)==0&&b.blend(y.data(),1,0)==0&&x==y);
    std::cout<<"RVC_COMPACT_STORAGE PASS\n";
}
