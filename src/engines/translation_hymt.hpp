#pragma once
// Hy-MT3 native adapter. Isolated library names and local/deep-bound symbol
// resolution prevent linking a second incompatible GGML into Whisper.
#include <llama.h>
#include <dlfcn.h>
#include <filesystem>
#include <string>
#include <vector>
#include <memory>
#include <stdexcept>
#include <algorithm>
#include <cstring>
#include "framework/tts_text.hpp"

namespace sound_translation {
class HyMtEngine {
    std::string runtime_;
    void* lib_=nullptr;
    llama_model* model_=nullptr;
    llama_context* ctx_=nullptr;
    unsigned loads_=0;
    std::string device_;
#define HY_API(n) decltype(&n) n##_ = nullptr
    HY_API(llama_backend_init); HY_API(ggml_backend_dev_by_name);
    HY_API(llama_model_default_params); HY_API(llama_context_default_params);
    HY_API(llama_model_load_from_file); HY_API(llama_model_free);
    HY_API(llama_init_from_model); HY_API(llama_free);
    HY_API(llama_model_meta_val_str); HY_API(llama_model_get_vocab);
    HY_API(llama_tokenize); HY_API(llama_token_to_piece);
    HY_API(llama_get_memory); HY_API(llama_memory_clear);
    HY_API(llama_batch_get_one); HY_API(llama_decode);
    HY_API(llama_sampler_init_greedy); HY_API(llama_sampler_sample); HY_API(llama_sampler_free);
    HY_API(llama_vocab_is_eog);
#undef HY_API
    bool load_runtime(){
        if(lib_)return true;
        lib_=dlopen(runtime_.c_str(),RTLD_NOW|RTLD_LOCAL|RTLD_DEEPBIND|RTLD_NODELETE);
        if(!lib_)return false;
#define HY_RESOLVE(n) n##_=reinterpret_cast<decltype(n##_)>(dlsym(lib_,#n));if(!n##_){dlclose(lib_);lib_=nullptr;return false;}
        HY_RESOLVE(llama_backend_init); HY_RESOLVE(ggml_backend_dev_by_name);
        HY_RESOLVE(llama_model_default_params); HY_RESOLVE(llama_context_default_params);
        HY_RESOLVE(llama_model_load_from_file); HY_RESOLVE(llama_model_free);
        HY_RESOLVE(llama_init_from_model); HY_RESOLVE(llama_free);
        HY_RESOLVE(llama_model_meta_val_str); HY_RESOLVE(llama_model_get_vocab);
        HY_RESOLVE(llama_tokenize); HY_RESOLVE(llama_token_to_piece);
        HY_RESOLVE(llama_get_memory); HY_RESOLVE(llama_memory_clear);
        HY_RESOLVE(llama_batch_get_one); HY_RESOLVE(llama_decode);
        HY_RESOLVE(llama_sampler_init_greedy); HY_RESOLVE(llama_sampler_sample); HY_RESOLVE(llama_sampler_free);
        HY_RESOLVE(llama_vocab_is_eog);
#undef HY_RESOLVE
        llama_backend_init_();
        return true;
    }
    static const char* language(const std::string& code){
        // Initial explicit language map; unsupported codes fail closed.
        static const std::pair<const char*,const char*> langs[]={
            {"en","English"},{"es","Spanish"},{"fr","French"},{"ja","Japanese"},
            {"de","German"},{"zh","Chinese"},{"ko","Korean"},{"pt","Portuguese"},
            {"it","Italian"},{"ru","Russian"},{"ar","Arabic"},{"hi","Hindi"},
            {"vi","Vietnamese"},{"th","Thai"},{"id","Indonesian"},{"tr","Turkish"},
            {"nl","Dutch"},{"pl","Polish"},{"uk","Ukrainian"},{"sv","Swedish"},
            {"he","Hebrew"},{"fa","Persian"},{"el","Greek"},{"ro","Romanian"}
        };
        for(auto& l:langs)if(code==l.first)return l.second;
        return nullptr;
    }
public:
    explicit HyMtEngine(std::string runtime):runtime_(std::move(runtime)){}
    HyMtEngine(const HyMtEngine&)=delete;
    ~HyMtEngine(){close();if(lib_)dlclose(lib_);}
    bool open(const std::string& file,const std::string& device,std::string& err){
        close();err.clear();
        try{
            auto p=std::filesystem::u8path(file);
            if(!p.is_absolute()||p.extension()!=".gguf"||!std::filesystem::is_regular_file(p))
                throw std::runtime_error("Expected local Hy-MT3 GGUF file");
            if(device!="cpu"&&device!="cuda")throw std::runtime_error("Explicit CPU or CUDA required");
            if(!load_runtime())throw std::runtime_error("Hy-MT3 native runtime unavailable");
            ggml_backend_dev_t devices[2]{};
            if(device=="cuda"){
                devices[0]=ggml_backend_dev_by_name_("CUDA0");
                if(!devices[0])throw std::runtime_error("CUDA0 unavailable");
            }
            auto mp=llama_model_default_params_();
            mp.devices=devices;mp.n_gpu_layers=device=="cuda"?-1:0;
            mp.split_mode=LLAMA_SPLIT_MODE_NONE;
            model_=llama_model_load_from_file_(file.c_str(),mp);
            if(!model_)throw std::runtime_error("GGUF load failed");
            char name[128]{},arch[64]{};
            llama_model_meta_val_str_(model_,"general.basename",name,sizeof(name));
            llama_model_meta_val_str_(model_,"general.architecture",arch,sizeof(arch));
            if(std::string(name)!="Hy-MT3"||std::string(arch)!="hunyuan-dense")
                throw std::runtime_error("Not a supported Hy-MT3 dense GGUF");
            auto cp=llama_context_default_params_();
            cp.n_ctx=2048;cp.n_batch=512;cp.n_ubatch=512;cp.n_threads=2;cp.n_threads_batch=4;
            cp.flash_attn_type=LLAMA_FLASH_ATTN_TYPE_DISABLED;
            ctx_=llama_init_from_model_(model_,cp);
            if(!ctx_)throw std::runtime_error("Native context creation failed");
            device_=device;++loads_;return true;
        }catch(const std::exception& e){err=e.what();close();return false;}
    }
    bool translate(const std::string& text,const std::string& source,const std::string& target,std::string& out,std::string& err){
        out.clear();err.clear();
        try{
            if(!ctx_)throw std::runtime_error("No Hy-MT3 session");
            if(text.empty()||text.size()>8192||text.find('\0')!=std::string::npos||!stts::valid_utf8(text))
                throw std::runtime_error("Invalid or oversized UTF-8");
            const char* dest=language(target);
            if(!language(source)||!dest)throw std::runtime_error("Unsupported Hy-MT3 language code");
            if(source==target){out=text;return true;}
            auto* vocab=llama_model_get_vocab_(model_);
            // Exact single-turn format from the official GGUF chat template.
            // Tokenize user content separately with special parsing OFF.
            std::vector<llama_token> tokens;
            auto append=[&](const std::string& value,bool special){
                int n=llama_tokenize_(vocab,value.data(),value.size(),nullptr,0,false,special);
                if(n>=0||n<-1536)throw std::runtime_error("Prompt token limit");
                std::vector<llama_token> tmp(-n);
                if(llama_tokenize_(vocab,value.data(),value.size(),tmp.data(),tmp.size(),false,special)!=-n)
                    throw std::runtime_error("Tokenization failed");
                tokens.insert(tokens.end(),tmp.begin(),tmp.end());
            };
            append("<｜hy_begin▁of▁sentence｜><｜hy_User｜>",true);
            append(std::string("Translate the following text into ")+dest+". Note that you should only output the translated result without any additional explanation:\n\n"+text,false);
            append("<｜hy_Assistant｜>",true);
            if(tokens.size()>1536)throw std::runtime_error("Prompt too long");
            llama_memory_clear_(llama_get_memory_(ctx_),true);
            for(size_t pos=0;pos<tokens.size();pos+=512){
                if(llama_decode_(ctx_,llama_batch_get_one_(tokens.data()+pos,std::min<size_t>(512,tokens.size()-pos)))!=0)
                    throw std::runtime_error("Prompt decode failed");
            }
            std::unique_ptr<llama_sampler,decltype(llama_sampler_free_)> sampler(llama_sampler_init_greedy_(),llama_sampler_free_);
            if(!sampler)throw std::runtime_error("Sampler creation failed");
            bool done=false;
            for(int i=0;i<512;++i){
                auto token=llama_sampler_sample_(sampler.get(),ctx_,-1);
                if(llama_vocab_is_eog_(vocab,token)){done=true;break;}
                char buf[1024];auto n=llama_token_to_piece_(vocab,token,buf,sizeof(buf),0,false);
                if(n<0||out.size()+size_t(n)>8192)throw std::runtime_error("Output limit");
                out.append(buf,n);
                if(llama_decode_(ctx_,llama_batch_get_one_(&token,1))!=0)throw std::runtime_error("Token decode failed");
            }
            auto first=out.find_first_not_of(" \r\n\t");
            if(!done||first==std::string::npos||!stts::valid_utf8(out))throw std::runtime_error("Incomplete or invalid translation");
            out=out.substr(first,out.find_last_not_of(" \r\n\t")-first+1);
            return true;
        }catch(const std::exception& e){out.clear();err=e.what();return false;}
    }
    void close(){if(ctx_)llama_free_(ctx_);ctx_=nullptr;if(model_)llama_model_free_(model_);model_=nullptr;device_.clear();}
    unsigned load_count()const{return loads_;}
};
}
