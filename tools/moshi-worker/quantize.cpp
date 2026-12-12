// SPDX-License-Identifier: GPL-3.0-or-later
// Offline, CPU-only conversion of trusted local GGUF matrices. Never modifies input.
#include <ggml.h>
#include <gguf.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
namespace {
void require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
using Bytes=std::vector<unsigned char>;
bool selected(const ggml_tensor* t,bool transformer_only){
    // Preserve normalization, biases, tiny output/VAD heads and unsupported shapes.
    const std::string name=t->name;
    return ggml_n_dims(t)==2 && t->ne[0]%32==0 &&
           name.rfind("lm.",0)==0 && (!transformer_only||name.rfind("lm.transformer.",0)==0) && name.rfind("lm.extra_heads.",0)!=0 &&
           name.size()>=7 && name.compare(name.size()-7,7,".weight")==0 &&
           (t->type==GGML_TYPE_F32||t->type==GGML_TYPE_F16||t->type==GGML_TYPE_BF16);
}
}
int main(int argc,char** argv){
    try{
        require(argc==4,"usage: quantize INPUT.gguf NEW_OUTPUT.gguf q4_0|q8_0|q4_0-transformer|q8_0-transformer");
        const std::string quant=argv[3];
        const bool transformer_only=quant=="q4_0-transformer"||quant=="q8_0-transformer";
        require(quant=="q4_0"||quant=="q8_0"||transformer_only,"unsupported quantization");
        auto kind=quant.rfind("q4_0",0)==0?GGML_TYPE_Q4_0:GGML_TYPE_Q8_0;
        require(std::filesystem::is_regular_file(argv[1]),"input missing");
        // Reserve the destination without overwriting a preexisting file or symlink.
        int fd=open(argv[2],O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
        require(fd>=0,"output already exists or cannot be created");close(fd);
        struct Cleanup{const char* path;bool keep=false;~Cleanup(){if(!keep)unlink(path);}} cleanup{argv[2]};
        ggml_context* raw=nullptr;
        std::unique_ptr<gguf_context,decltype(&gguf_free)> src(gguf_init_from_file(argv[1],{true,&raw}),gguf_free);
        std::unique_ptr<ggml_context,decltype(&ggml_free)> ctx(raw,ggml_free);
        require(src&&ctx,"invalid input GGUF");
        std::unique_ptr<gguf_context,decltype(&gguf_free)> dst(gguf_init_empty(),gguf_free);
        require(bool(dst),"output context");
        // The qualified upstream Moshi caches are metadata-free. Reject
        // other architectures/metadata rather than silently preserving a
        // stale quantization descriptor in a generic GGUF.
        require(gguf_get_n_kv(src.get())==0,"only metadata-free Moshi caches qualified");
        const int64_t n=gguf_get_n_tensors(src.get());
        require(n>0&&n<=10000,"tensor count limit");
        std::vector<Bytes> payloads;payloads.reserve(size_t(n));
        std::ifstream input(argv[1],std::ios::binary);
        require(bool(input),"input open");
        size_t converted=0,old_bytes=0,new_bytes=0;
        for(int64_t i=0;i<n;++i){
            const char* name=gguf_get_tensor_name(src.get(),i);
            auto* t=ggml_get_tensor(ctx.get(),name);
            require(t!=nullptr,"missing tensor");
            size_t bytes=gguf_get_tensor_size(src.get(),i);
            require(bytes>0&&bytes<=size_t(512)*1024*1024,"tensor size limit");
            input.seekg(std::streamoff(gguf_get_data_offset(src.get())+gguf_get_tensor_offset(src.get(),i)));
            require(bool(input),"tensor seek");
            gguf_add_tensor(dst.get(),t);
            Bytes payload;
            if(selected(t,transformer_only)){
                const int64_t cols=t->ne[0],rows=ggml_nrows(t);
                const size_t src_stride=ggml_row_size(t->type,cols),dst_stride=ggml_row_size(kind,cols);
                require(src_stride*size_t(rows)==bytes&&cols<=65536,"tensor geometry");
                payload.resize(dst_stride*size_t(rows));
                std::vector<float> floats(size_t(cols)*64);
                Bytes block(src_stride*64);
                for(int64_t r=0;r<rows;r+=64){
                    int64_t batch=std::min<int64_t>(64,rows-r);
                    input.read(reinterpret_cast<char*>(block.data()),std::streamsize(src_stride*size_t(batch)));
                    require(bool(input),"truncated tensor");
                    int64_t elements=cols*batch;
                    if(t->type==GGML_TYPE_F32)std::memcpy(floats.data(),block.data(),size_t(elements)*4);
                    else if(t->type==GGML_TYPE_F16)ggml_fp16_to_fp32_row(reinterpret_cast<const ggml_fp16_t*>(block.data()),floats.data(),elements);
                    else ggml_bf16_to_fp32_row(reinterpret_cast<const ggml_bf16_t*>(block.data()),floats.data(),elements);
                    require(std::all_of(floats.begin(),floats.begin()+elements,[](float v){return std::isfinite(v);}),"nonfinite weight");
                    auto written=ggml_quantize_chunk(kind,floats.data(),payload.data()+size_t(r)*dst_stride,0,batch,cols,nullptr);
                    require(written==dst_stride*size_t(batch),"quantized byte count");
                }
                gguf_set_tensor_type(dst.get(),name,kind);++converted;
            }else{
                payload.resize(bytes);
                input.read(reinterpret_cast<char*>(payload.data()),std::streamsize(bytes));
                require(bool(input),"truncated tensor");
            }
            old_bytes+=bytes;new_bytes+=payload.size();
            payloads.push_back(std::move(payload));
            gguf_set_tensor_data(dst.get(),name,payloads.back().data());
        }
        require(converted>0,"no eligible matrices");
        require(gguf_write_to_file(dst.get(),argv[2],false),"output write");
        cleanup.keep=true;
        std::printf("MOSHI_QUANTIZE_PASS tensors=%zu original=%zu converted=%zu quant=%s\n",converted,old_bytes,new_bytes,quant.c_str());
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"Moshi quantize: %s\n",e.what());return 1;}
}
