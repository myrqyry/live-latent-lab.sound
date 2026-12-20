#pragma once
#include "framework/rave_protocol.hpp"
#include <array>
#include <algorithm>
#include <stdexcept>
#include <vector>
#include <fstream>
#include <openssl/evp.h>
namespace brosoundml { class Rave; }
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
template<class Model>
class StreamContext {
public:
 explicit StreamContext(Model& model):model_(model){}
 void reset(){pcm_.clear();for(auto& row:history_)row.clear();next_=0;}
 bool process(const Request& req,float* l,float* r){
  if(!valid(req)||req.count!=context_frames||req.sequence!=next_)return false;
  for(size_t i=0;i<context_frames;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))return false;
  // Stage the next frame and latent history until the full decode is valid.
  auto next_pcm=pcm_;
  if(next_pcm.size()==17*context_frames)next_pcm.erase(next_pcm.begin(),next_pcm.begin()+context_frames);
  for(size_t i=0;i<context_frames;++i)next_pcm.push_back(.5f*(l[i]+r[i]));
  auto z=model_.encode(next_pcm);
  if(z.n_latent!=8||z.frames!=int(next_pcm.size()/context_frames))throw std::runtime_error("context encoder geometry");
  auto next_history=history_;
  for(int c=0;c<8;++c){
   const float v=z.at(c,z.frames-1)+req.latent[c];
   if(!std::isfinite(v))throw std::runtime_error("nonfinite latent");
   auto& row=next_history[c];if(row.size()==41)row.erase(row.begin());
   row.push_back(v);
  }
  decltype(z) h;h.n_latent=8;h.frames=int(next_history[0].size());
  for(auto& row:next_history)h.data.insert(h.data.end(),row.begin(),row.end());
  auto y=model_.decode(h);
  if(y.samples.size()!=size_t(h.frames)*context_frames||y.sample_rate!=rate)throw std::runtime_error("context decoder geometry");
  const auto tail=y.samples.end()-context_frames;
  if(!std::all_of(tail,y.samples.end(),[](float v){return std::isfinite(v);}))
   throw std::runtime_error("nonfinite output");
  pcm_.swap(next_pcm);
  history_.swap(next_history);
  for(size_t i=0;i<context_frames;++i){
   const float v=tail[i];
   l[i]=l[i]*(1-req.mix)+v*req.mix;r[i]=r[i]*(1-req.mix)+v*req.mix;
  }
  ++next_;return true;
 }
private:
 Model& model_;std::vector<float> pcm_;
 std::array<std::vector<float>,8> history_;
 uint32_t next_=0;
};
using Context = StreamContext<brosoundml::Rave>;
}
