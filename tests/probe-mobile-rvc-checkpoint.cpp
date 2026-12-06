// Qualification probe for the pinned external MIT Mobile RVC reader.
// Never linked into the Sound plugin. Run in a resource-bounded child.
#include "pth_reader.hpp"
#include <openssl/evp.h>
#include <cmath>
#include <cstdio>
#include <exception>
#include <limits>
#include <set>
int main(int argc,char**argv){
    if(argc!=2)return 2;
    try{
        rvc::PthFile model(argv[1]);
        auto* weights=model.root().get("weight");
        auto* config=model.root().get("config");
        auto* version=model.root().get("version");
        auto* f0=model.root().get("f0");
        if(!weights||weights->kind!=rvc::PyObj::Dict||!config||!version||!f0||weights->kv.size()>4096)
            throw std::runtime_error("unsupported checkpoint profile");
        if(version->kind!=rvc::PyObj::Str||version->s!="v2"||f0->kind!=rvc::PyObj::Int||f0->i!=1)
            throw std::runtime_error("expected v2 F0 profile");
        printf("CONFIG %s\n",config->to_json().dump().c_str());
        std::set<std::string> keys;
        for(auto& pair:weights->kv){
            if(!pair.first||pair.first->kind!=rvc::PyObj::Str||!pair.second||pair.second->kind!=rvc::PyObj::Tensor)
                throw std::runtime_error("non-tensor parameter");
            const auto& name=pair.first->s;const auto& t=pair.second->tensor;
            if(name.empty()||name.size()>256||name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.")!=std::string::npos||!keys.insert(name).second)
                throw std::runtime_error("invalid parameter key");
            if(t.dtype!=rvc::DType::F16&&t.dtype!=rvc::DType::F32)throw std::runtime_error("unsupported dtype");
            if(t.shape.empty()||t.shape.size()>8||t.shape.size()!=t.stride.size()||t.storage_offset<0||t.storage_offset>134217728)
                throw std::runtime_error("invalid geometry");
            uint64_t count=1,max_offset=t.storage_offset;
            for(size_t i=0;i<t.shape.size();++i){
                auto d=t.shape[i],s=t.stride[i];
                if(d<=0||d>134217728||s<0||s>134217728||count>134217728/uint64_t(d))
                    throw std::runtime_error("invalid tensor shape/stride");
                count*=uint64_t(d);
                max_offset+=uint64_t(d-1)*uint64_t(s);
                if(max_offset>=134217728)throw std::runtime_error("tensor span exceeds probe limit");
            }
            auto vals=model.tensor_f32(t);
            if(vals.size()!=count)throw std::runtime_error("unexpected tensor length");
            for(float x:vals)if(!std::isfinite(x))throw std::runtime_error("nonfinite weight");
            unsigned char hash[EVP_MAX_MD_SIZE];unsigned int len=0;
            if(!EVP_Digest(vals.data(),vals.size()*sizeof(float),hash,&len,EVP_sha256(),nullptr)||len!=32)
                throw std::runtime_error("digest failure");
            printf("TENSOR %s %s ",name.c_str(),t.dtype==rvc::DType::F16?"f16":"f32");
            for(size_t i=0;i<t.shape.size();++i)printf("%s%lld",i?",":"",(long long)t.shape[i]);
            printf(" ");for(unsigned i=0;i<len;++i)printf("%02x",hash[i]);puts("");
        }
        printf("MOBILE_RVC_CHECKPOINT_PROBE %zu\n",keys.size());return 0;
    }catch(const std::exception&e){fprintf(stderr,"%s\n",e.what());return 1;}
}
