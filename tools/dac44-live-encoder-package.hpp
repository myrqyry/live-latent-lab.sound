#pragma once
#include "framework/dac44-encoder-history.hpp"
#include <filesystem>
#include <fstream>
#include <openssl/evp.h>
namespace sound_dac44 {
inline constexpr std::string_view encoder_manifest=
 "dac44-live-encoder-v1\nsource_sha256=d81082939351ed88323c4943fe51b221a72087e0da4eb03263e3f5d12a3d890d\n"
 "seed_sha256=cdb0bd57f05342a84899ec90eec3910aee3ee8007531ab9bc3975ee30cb37760\n"
 "partial_sha256=d87ffcae6c865f16029790e3f3eb26557f6fc37593f005f65bda3645f986d7ad\n"
 "frames=36\nstride=64\n";
struct EncoderModels{std::vector<char> seed,partial;};
inline EncoderModels verified_live_encoder(const std::filesystem::path&root){
 auto dir=root/"split-v1/live-encoder-v1";
 std::ifstream manifest(dir/"manifest.txt",std::ios::binary);std::array<char,512> text{};
 manifest.read(text.data(),text.size());
 require(manifest.eof()&&!manifest.bad()&&std::string_view(text.data(),size_t(manifest.gcount()))==encoder_manifest,"Unqualified DAC44 live encoder manifest");
 auto read=[&](const char*name,size_t size,std::string_view expected){
  std::ifstream f(dir/name,std::ios::binary|std::ios::ate);
  require(f&&f.tellg()==std::streamoff(size),"Unqualified DAC44 live encoder size");
  std::vector<char> bytes(size);f.seekg(0);
  require(bool(f.read(bytes.data(),bytes.size()))&&f.peek()==EOF,"Cannot read live encoder");
  unsigned char hash[32]{};unsigned n=0;
  require(EVP_Digest(bytes.data(),bytes.size(),hash,&n,EVP_sha256(),nullptr)==1&&n==32,"Live encoder digest failed");
  char hex[65]{};for(size_t i=0;i<32;++i)std::snprintf(hex+2*i,3,"%02x",hash[i]);
  require(std::string_view(hex)==expected,"Unqualified DAC44 live encoder hash");return bytes;
 };
 return {read("encoder-seed.onnx",90550164,"cdb0bd57f05342a84899ec90eec3910aee3ee8007531ab9bc3975ee30cb37760"),
         read("encoder-partial.onnx",90523972,"d87ffcae6c865f16029790e3f3eb26557f6fc37593f005f65bda3645f986d7ad")};
}
}
