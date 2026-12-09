#pragma once
#include "framework/rave_protocol.hpp"
#include "brosoundml/rave.h"
#include <array>
#include <algorithm>
#include <stdexcept>
#include <vector>
#include <fstream>
#include <openssl/evp.h>
namespace sound_rave {
inline std::string sha256_file(const std::string& path){
 std::ifstream f(path,std::ios::binary);if(!f)return {};
 auto* ctx=EVP_MD_CTX_new();if(!ctx)return {};
 struct Guard{EVP_MD_CTX* p;~Guard(){EVP_MD_CTX_free(p);}} guard{ctx};
 if(EVP_DigestInit_ex(ctx,EVP_sha256(),nullptr)!=1)return {};
 std::array<char,65536> buf{};
 while(f){f.read(buf.data(),buf.size());if(EVP_DigestUpdate(ctx,buf.data(),f.gcount())!=1)return {};}
 if(!f.eof()||f.bad())return {};
 unsigned char hash[EVP_MAX_MD_SIZE];unsigned n=0;
 if(EVP_DigestFinal_ex(ctx,hash,&n)!=1||n!=32)return {};
 std::string hex;const char* digits="0123456789abcdef";
 for(unsigned i=0;i<n;++i){hex+=digits[hash[i]>>4];hex+=digits[hash[i]&15];}
 return hex;
}
inline bool qualified_context_model(const std::string& path){
 return sha256_file(path+"/config.json")=="8358c68ed1a27c956d46febed4230cdb19ad92221440536d4822e9ebfdc02df9"&&
 sha256_file(path+"/model.safetensors")=="59b4eea19d5a1cbe922d42e8b0c69dcf4b7f9afc51677b48a245d83d6291da69";
}
// One instance per private managed stream. Only the latest latent is edited;
// older controls remain historical instead of repainting the decoder context.
class Context {
public:
 explicit Context(brosoundml::Rave& model):model_(model){}
 void reset(){pcm_.clear();for(auto& row:history_)row.clear();next_=0;}
 bool process(const Request& req,float* l,float* r){
  if(!valid(req)||req.count!=context_frames||req.sequence!=next_)return false;
  for(size_t i=0;i<context_frames;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))return false;
  if(pcm_.size()==17*context_frames)pcm_.erase(pcm_.begin(),pcm_.begin()+context_frames);
  for(size_t i=0;i<context_frames;++i)pcm_.push_back(.5f*(l[i]+r[i]));
  auto z=model_.encode(pcm_);
  if(z.n_latent!=8||z.frames!=int(pcm_.size()/context_frames))throw std::runtime_error("context encoder geometry");
  for(int c=0;c<8;++c){
   auto& row=history_[c];if(row.size()==41)row.erase(row.begin());
   const float v=z.at(c,z.frames-1)+req.latent[c];
   if(!std::isfinite(v))throw std::runtime_error("nonfinite latent");
   row.push_back(v);
  }
  brosoundml::RaveLatent h;h.n_latent=8;h.frames=int(history_[0].size());
  for(auto& row:history_)h.data.insert(h.data.end(),row.begin(),row.end());
  auto y=model_.decode(h);
  if(y.samples.size()!=size_t(h.frames)*context_frames||y.sample_rate!=rate)throw std::runtime_error("context decoder geometry");
  for(size_t i=0;i<context_frames;++i){
   float v=y.samples[y.samples.size()-context_frames+i];if(!std::isfinite(v))throw std::runtime_error("nonfinite output");
   l[i]=l[i]*(1-req.mix)+v*req.mix;r[i]=r[i]*(1-req.mix)+v*req.mix;
  }
  ++next_;return true;
 }
private:
 brosoundml::Rave& model_;std::vector<float> pcm_;
 std::array<std::vector<float>,8> history_;
 uint32_t next_=0;
};
}
