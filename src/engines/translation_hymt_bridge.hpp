#pragma once
#include <memory>
#include <string>
namespace sound_translation {
// Do not include llama/GGML headers in the Whisper translation unit.
class HyMtBridge {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    explicit HyMtBridge(std::string runtime);
    ~HyMtBridge();
    bool open(const std::string&,const std::string&,std::string&);
    bool translate(const std::string&,const std::string&,const std::string&,std::string&,std::string&);
    void close();
};
}
