// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include <openssl/evp.h>
namespace moshi_worker {
// Check the explicitly qualified local model bytes on each cold launch.
inline bool verified(const std::filesystem::path& path,uintmax_t size,const EVP_MD* algorithm,const char* expected){
    std::error_code ec;
    if(!std::filesystem::is_regular_file(path,ec)||std::filesystem::file_size(path,ec)!=size||ec)return false;
    auto stamp=std::filesystem::last_write_time(path,ec);if(ec)return false;
    std::ifstream file(path,std::ios::binary);
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    if(!file||!ctx||EVP_DigestInit_ex(ctx.get(),algorithm,nullptr)!=1)return false;
    std::vector<char> buffer(1024*1024);uintmax_t total=0;
    while(file){
        file.read(buffer.data(),buffer.size());auto n=file.gcount();
        if(n>0){total+=uintmax_t(n);if(total>size||EVP_DigestUpdate(ctx.get(),buffer.data(),size_t(n))!=1)return false;}
    }
    if(!file.eof()||total!=size)return false;
    unsigned char digest[EVP_MAX_MD_SIZE];unsigned n=0;
    if(EVP_DigestFinal_ex(ctx.get(),digest,&n)!=1)return false;
    std::string hex;for(unsigned i=0;i<n;++i){char pair[3];std::snprintf(pair,sizeof(pair),"%02x",unsigned(digest[i]));hex+=pair;}
    return hex==expected&&std::filesystem::last_write_time(path,ec)==stamp&&!ec;
}
}
