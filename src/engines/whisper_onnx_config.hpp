#pragma once
#include <string>

namespace stts {

// Keep the optional tokenizer slots even when the source has no tokenizer paths.
inline std::string whisper_onnx_source_config(const std::string& encoder,
                                              const std::string& decoder, int threads,
                                              const std::string& language,
                                              const std::string& backend)
{
    return encoder + "|" + decoder + "|||" + std::to_string(threads) +
           "|" + language + "|" + (backend.empty() ? "auto" : backend);
}

}
