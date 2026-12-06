#include "pth_reader.hpp"
#include <cassert>
#include <exception>
#include <limits>
#include <cstdio>
template<class F> void rejects(F f){
 bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}
 assert(rejected);
}
int main(int argc,char**argv){
 assert(argc==2);
 rvc::TensorRef t;
 t.shape={2,3};t.stride={3,1};
 assert(t.numel()==6&&t.contiguous());
 t.shape={-1};t.stride={1};rejects([&]{(void)t.numel();});
 t.shape={std::numeric_limits<int64_t>::max(),2};t.stride={2,1};rejects([&]{(void)t.numel();});
 t.shape={2,3};t.stride={1};rejects([&]{(void)t.contiguous();});
 rvc::PthFile file(argv[1]);
 auto*p=file.root().get("weight")->get("example");assert(p);
 auto ref=p->tensor;auto data=file.tensor_f32(ref);assert(data.size()==6&&data[5]==5);
 ref.storage_offset=-1;rejects([&]{file.tensor_f32(ref);});
 ref=p->tensor;ref.stride={std::numeric_limits<int64_t>::max(),1};rejects([&]{file.tensor_f32(ref);});
 ref=p->tensor;ref.storage_elements=7;rejects([&]{file.tensor_f32(ref);});
 ref=p->tensor;ref.shape={134217728};ref.stride={1};rejects([&]{file.tensor_f32(ref);});
 ref=p->tensor;ref.shape={3,2};ref.stride={1,3};
 auto transposed=file.tensor_f32(ref);
 assert((transposed==std::vector<float>{0,3,1,4,2,5}));
 puts("MOBILE_RVC_READER_BOUNDS PASS");
}
