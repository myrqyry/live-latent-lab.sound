#pragma once
#include "framework/dac44-live-crop.hpp"
#include <filesystem>
#include <fstream>
#include <memory>
#include <openssl/evp.h>
namespace sound_dac44 {
inline constexpr std::string_view crop_manifest=
    "dac44-live-crop-v1\nsource_sha256=9a52d0422a3f38bdc9ffd6fecf1bd302bc935cb2fc0add80a6c0f56ab4a42f2a\n"
    "decoder_sha256=0f54fb8c7fda2d827efac1f7003335a7eaee4629c90bade8589fafdd934ad85d\n"
    "frames=36\nstart=6128\nstop=12304\n";
inline std::vector<char> verified_live_crop(const std::filesystem::path& root){
    auto dir=root/"split-v1/live-crop-v1";
    std::ifstream manifest(dir/"manifest.txt",std::ios::binary);
    std::array<char,512> text{};
    manifest.read(text.data(),text.size());
    require(manifest.eof()&&!manifest.bad()&&std::string_view(text.data(),size_t(manifest.gcount()))==crop_manifest,"Unqualified DAC44 live crop manifest");
    std::ifstream file(dir/"decoder.onnx",std::ios::binary|std::ios::ate);
    constexpr size_t size=216458604;
    require(file&&file.tellg()==std::streamoff(size),"Unqualified DAC44 live crop size");
    std::vector<char> bytes(size);file.seekg(0);
    require(bool(file.read(bytes.data(),bytes.size()))&&file.peek()==EOF,"Cannot read DAC44 live crop");
    unsigned char hash[32]{};unsigned n=0;
    require(EVP_Digest(bytes.data(),bytes.size(),hash,&n,EVP_sha256(),nullptr)==1&&n==32,"DAC44 live crop digest failed");
    char hex[65]{};for(size_t i=0;i<32;++i)std::snprintf(hex+2*i,3,"%02x",hash[i]);
    require(std::string_view(hex)=="0f54fb8c7fda2d827efac1f7003335a7eaee4629c90bade8589fafdd934ad85d","Unqualified DAC44 live crop hash");
    return bytes;
}
}
