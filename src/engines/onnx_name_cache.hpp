#pragma once

#include <onnxruntime_cxx_api.h>
#include <string>
#include <vector>

namespace stts {

// Build C-string views only after the owning strings have reached their final locations.
inline void cache_onnx_names(Ort::Session& session, bool input,
                             std::vector<std::string>& names,
                             std::vector<const char*>& views)
{
    Ort::AllocatorWithDefaultOptions allocator;
    const size_t count = input ? session.GetInputCount() : session.GetOutputCount();
    views.clear();
    names.clear();
    names.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const auto name = input ? session.GetInputNameAllocated(i, allocator)
                                : session.GetOutputNameAllocated(i, allocator);
        names.emplace_back(name.get());
    }
    views.reserve(count);
    for (const auto& name : names)
        views.push_back(name.c_str());
}

}
