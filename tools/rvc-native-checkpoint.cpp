// Standalone offline tensor extraction, never used by an audio callback.
#include "pth_reader.hpp"
#include <cstdio>
#include <cmath>
#include <set>
#include <stdexcept>
#include <limits>
#include <string_view>
static void write(const void*p,size_t n){
    if(fwrite(p,1,n,stdout)!=n)throw std::runtime_error("tensor stream write failed");
}
static void line(const std::string&s){write(s.data(),s.size());write("\n",1);}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
    const uint16_t endian=1;if(*reinterpret_cast<const uint8_t*>(&endian)!=1)return 2;
    if(std::string_view(argv[1])=="--protocol"){puts("RVC_NATIVE_CHECKPOINT RVCW1");return 0;}
    try{
        rvc::PthFile model(argv[1]);
        const auto&root=model.root();
        auto*w=root.get("weight"),*c=root.get("config"),*v=root.get("version"),*f=root.get("f0");
        if(!w||w->kind!=rvc::PyObj::Dict||w->kv.empty()||w->kv.size()>4096||
           !c||(c->kind!=rvc::PyObj::List&&c->kind!=rvc::PyObj::Tuple)||c->items.size()>64||
           !v||v->kind!=rvc::PyObj::Str||v->s!="v2"||!f||f->kind!=rvc::PyObj::Int||f->i!=1)
            throw std::runtime_error("unsupported checkpoint profile");
        rvc::Json meta=rvc::Json::object();
        meta.set("version",rvc::Json("v2"));meta.set("f0",rvc::Json(1));
        meta.set("config",c->to_json());meta.set("count",rvc::Json(w->kv.size()));
        line("RVCW1");line(meta.dump());
        size_t total=0;std::set<std::string> names;
        for(const auto&pair:w->kv){
            if(!pair.first||pair.first->kind!=rvc::PyObj::Str||!pair.second||pair.second->kind!=rvc::PyObj::Tensor)
                throw std::runtime_error("invalid weight entry");
            const auto&name=pair.first->s;const auto&t=pair.second->tensor;
            if(name.empty()||name.size()>256||name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.")!=std::string::npos||!names.insert(name).second)
                throw std::runtime_error("invalid weight name");
            size_t n=size_t(t.numel());
            if(n>(512*1024*1024-total)/sizeof(float))throw std::runtime_error("expanded weight limit");
            auto values=model.tensor_f32(t);
            for(float x:values)if(!std::isfinite(x))throw std::runtime_error("nonfinite weight");
            if(values.size()!=n)throw std::runtime_error("weight length mismatch");
            rvc::Json dims=rvc::Json::array();for(auto d:t.shape)dims.push(rvc::Json(d));
            rvc::Json record=rvc::Json::array();record.push(rvc::Json(name));record.push(dims);
            line(record.dump());write(values.data(),n*sizeof(float));total+=n*sizeof(float);
        }
        line("END");if(fflush(stdout))throw std::runtime_error("tensor stream flush failed");
        return 0;
    }catch(const std::exception&e){fprintf(stderr,"%s\n",e.what());return 1;}
}
