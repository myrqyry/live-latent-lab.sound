#pragma once
// CTranslate2 + SentencePiece native text translation. No Python, network,
// subprocess or OBS callback dependency. One owner (non-real-time worker).
#include <ctranslate2/translator.h>
#include <ctranslate2/vocabulary.h>
#include <sentencepiece_processor.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include <stdexcept>
#include <algorithm>
#include "framework/tts_text.hpp"

namespace sound_translation {
class Engine {
public:
    Engine()=default;
    Engine(const Engine&)=delete;
    Engine& operator=(const Engine&)=delete;
    // Explicit devices never fall back. No hidden model reload per request.
    bool open(const std::string& dir,const std::string& device,std::string& error) {
        close();error.clear();
        try {
            if(device!="cpu"&&device!="cuda")throw std::runtime_error("Select CPU or CUDA explicitly");
            namespace fs=std::filesystem;
            auto path=fs::u8path(dir);
            if(!path.is_absolute()||!fs::is_directory(path)||!ctranslate2::models::contains_model(dir))
                throw std::runtime_error("Invalid local CTranslate2 model directory");
            std::ifstream file(path/"shared_vocabulary.json");
            if(!file)throw std::runtime_error("Missing shared vocabulary");
            auto vocab=std::make_unique<ctranslate2::Vocabulary>(ctranslate2::Vocabulary::from_json_file(file));
            if(!vocab->contains("__en__")||!vocab->contains("__es__")||!vocab->contains("</s>"))
                throw std::runtime_error("Expected M2M-100 language tokens");
            auto sp=std::make_unique<sentencepiece::SentencePieceProcessor>();
            auto status=sp->Load((path/"sentencepiece.bpe.model").u8string());
            if(!status.ok())throw std::runtime_error(status.ToString());
            auto selected=ctranslate2::str_to_device(device);
            const auto compute=device=="cuda"?ctranslate2::ComputeType::INT8_FLOAT16:ctranslate2::ComputeType::INT8_FLOAT32;
            ctranslate2::models::ModelLoader loader(dir);
            loader.device=selected;loader.compute_type=compute;loader.device_indices={0};
            auto models=loader.load();
            if(models.size()!=1||models.front()->device()!=selected||models.front()->effective_compute_type()!=compute)
                throw std::runtime_error("Requested compute device or precision unavailable");
            ctranslate2::ReplicaPoolConfig cfg;
            cfg.num_threads_per_replica=2;cfg.max_queued_batches=1;
            auto translator=std::make_unique<ctranslate2::Translator>(models,cfg);
            vocab_=std::move(vocab);sp_=std::move(sp);translator_=std::move(translator);
            device_=device;compute_=ctranslate2::compute_type_to_str(compute);++loads_;
            return true;
        }catch(const std::exception& e){error=e.what();close();return false;}
    }
    bool translate(const std::string& text,const std::string& source,const std::string& target,
                   std::string& out,std::string& error) {
        out.clear();error.clear();
        try {
            if(!translator_)throw std::runtime_error("No local translation model loaded");
            if(text.empty()||text.size()>8192||text.find('\0')!=std::string::npos||!stts::valid_utf8(text))throw std::runtime_error("Input text outside supported size");
            auto tag=[&](const std::string& lang){
                if(lang.size()<2||lang.size()>3||
                   !std::all_of(lang.begin(),lang.end(),[](char c){return c>='a'&&c<='z';}))
                    throw std::runtime_error("Invalid M2M-100 language code");
                std::string t="__"+lang+"__";
                if(!vocab_->contains(t))throw std::runtime_error("Unsupported language");
                return t;
            };
            const auto from=tag(source),to=tag(target);
            if(source==target){out=text;return true;}
            std::vector<std::string> pieces;
            auto status=sp_->Encode(text,&pieces);
            if(!status.ok()||pieces.empty()||pieces.size()>510)throw std::runtime_error("Invalid or overlong input token sequence");
            pieces.insert(pieces.begin(),from);pieces.emplace_back("</s>");
            ctranslate2::TranslationOptions options;
            options.beam_size=2;options.max_input_length=512;options.max_decoding_length=256;
            options.return_scores=false;
            auto result=translator_->translate_batch({pieces},{{to}},options);
            if(result.size()!=1||result.front().hypotheses.empty())throw std::runtime_error("Translation returned no hypothesis");
            auto& tokens=result.front().hypotheses.front();
            if(tokens.size()<2||tokens.front()!=to)throw std::runtime_error("Translation returned invalid language prefix");
            std::vector<std::string> decoded(tokens.begin()+1,tokens.end());
            status=sp_->Decode(decoded,&out);
            if(!status.ok()||out.empty())throw std::runtime_error("Translation decoding failed");
            return true;
        }catch(const std::exception& e){out.clear();error=e.what();return false;}
    }
    void close(){translator_.reset();sp_.reset();vocab_.reset();device_.clear();compute_.clear();}
    const std::string& device()const{return device_;}
    const std::string& compute()const{return compute_;}
    unsigned load_count()const{return loads_;}
private:
    std::unique_ptr<ctranslate2::Vocabulary> vocab_;
    std::unique_ptr<sentencepiece::SentencePieceProcessor> sp_;
    std::unique_ptr<ctranslate2::Translator> translator_;
    std::string device_,compute_;
    unsigned loads_=0;
};
}
