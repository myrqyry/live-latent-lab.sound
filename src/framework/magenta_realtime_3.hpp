#pragma once
// Contract, catalog metadata, and option validation for audio.cpp's native
// magenta_realtime_3 family (CC-BY-4.0 weights, Apache-2.0 upstream code).
// Verified against audio.cpp commit 3f469993 (docs/models/magenta_realtime_3.md
// and model_specs/magenta_realtime_3.json, PR #1620 / #1622).
// Pure header-only control/worker helper: never performs I/O or allocation on
// an OBS audio/render callback.

#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sound_magenta_rt3 {

inline constexpr const char* kFamily = "magenta_realtime_3";
inline constexpr const char* kTask = "gen";
inline constexpr const char* kHuggingFaceRepo = "audio-cpp/Magenta-RealTime-3-GGUF";
inline constexpr const char* kRepoUrl = "https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF";
inline constexpr const char* kModelCardUrl =
    "https://github.com/magenta/magenta-realtime/blob/main/MODEL-MRT3.md";
inline constexpr const char* kWeightsLicense = "CC-BY-4.0";
inline constexpr const char* kUpstreamCodeLicense = "Apache-2.0";
inline constexpr const char* kAttribution =
    "Magenta RealTime 3 weights by Google (CC-BY-4.0); upstream code Apache-2.0. "
    "Retain attribution and upstream usage terms when redistributing converted weights.";

inline constexpr int kSampleRate = 48000;
inline constexpr int kOutputChannels = 2;
inline constexpr int kFrameMs = 40;
inline constexpr int kFrameSamples = (kSampleRate * kFrameMs) / 1000;  // 1920
inline constexpr int kInputRvqLevels = 8;
inline constexpr int kOutputRvqLevels = 12;

inline constexpr double kMinDurationSec = 0.04;
inline constexpr double kDefaultDurationSec = 10.0;
inline constexpr int kMaxTopK = 1024;
inline constexpr uint32_t kMaxSeed = 0xFFFFFFFFu;
inline constexpr int kMaxStyleRvqLevels = 12;

inline constexpr const char* kSessionWeightTypeKey = "magenta_realtime_3.weight_type";

struct Package {
    const char* id;
    const char* display_name;
    const char* filename;
    const char* precision;
    const char* url;
    const char* license;
    uint64_t approx_bytes;
    bool is_default;
};

// Note: approx_bytes are documented Hugging Face package sizes, not verified
// local digests. Exact SHA-256 verification belongs in model_install.hpp once
// weights are downloaded and pinned locally.
inline constexpr std::array<Package, 2> kPackages{{
    {
        "magenta_realtime_3_base_f16",
        "Magenta RealTime 3 Base F16",
        "magenta-rt3-base-f16.gguf",
        "f16",
        "https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF/resolve/main/magenta-rt3-base-f16.gguf",
        kWeightsLicense,
        5720000000ULL,
        true,
    },
    {
        "magenta_realtime_3_base_q8_0",
        "Magenta RealTime 3 Base Q8_0",
        "magenta-rt3-base-q8_0.gguf",
        "q8_0",
        "https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF/resolve/main/magenta-rt3-base-q8_0.gguf",
        kWeightsLicense,
        3590000000ULL,
        false,
    },
}};

inline const Package* find_package(std::string_view id_or_filename) {
    for (const auto& pkg : kPackages) {
        if (id_or_filename == pkg.id || id_or_filename == pkg.filename) return &pkg;
    }
    return nullptr;
}

enum class Mode {
    Offline,
    Streaming,
};

inline constexpr const char* to_string(Mode mode) {
    switch (mode) {
    case Mode::Offline:
        return "offline";
    case Mode::Streaming:
        return "streaming";
    }
    return "";
}

inline bool parse_mode(std::string_view s, Mode& out) {
    if (s == "offline") {
        out = Mode::Offline;
        return true;
    }
    if (s == "streaming") {
        out = Mode::Streaming;
        return true;
    }
    return false;
}

enum class TargetRole {
    Masked,
    Bass,
    Drums,
    Other,
    BassDrums,
    BassOther,
    DrumsOther,
    BassDrumsOther,
};

inline constexpr std::array<TargetRole, 8> kAllTargetRoles{{
    TargetRole::Masked,
    TargetRole::Bass,
    TargetRole::Drums,
    TargetRole::Other,
    TargetRole::BassDrums,
    TargetRole::BassOther,
    TargetRole::DrumsOther,
    TargetRole::BassDrumsOther,
}};

inline constexpr const char* to_string(TargetRole role) {
    switch (role) {
    case TargetRole::Masked:
        return "masked";
    case TargetRole::Bass:
        return "bass";
    case TargetRole::Drums:
        return "drums";
    case TargetRole::Other:
        return "other";
    case TargetRole::BassDrums:
        return "bass+drums";
    case TargetRole::BassOther:
        return "bass+other";
    case TargetRole::DrumsOther:
        return "drums+other";
    case TargetRole::BassDrumsOther:
        return "bass+drums+other";
    }
    return "";
}

inline bool parse_target_role(std::string_view s, TargetRole& out) {
    for (auto role : kAllTargetRoles) {
        if (s == to_string(role)) {
            out = role;
            return true;
        }
    }
    return false;
}

enum class WeightType {
    Native,
    F32,
    F16,
    Bf16,
    Q8_0,
    Q4_K,
};

inline constexpr std::array<WeightType, 6> kAllWeightTypes{{
    WeightType::Native,
    WeightType::F32,
    WeightType::F16,
    WeightType::Bf16,
    WeightType::Q8_0,
    WeightType::Q4_K,
}};

inline constexpr const char* to_string(WeightType wt) {
    switch (wt) {
    case WeightType::Native:
        return "native";
    case WeightType::F32:
        return "f32";
    case WeightType::F16:
        return "f16";
    case WeightType::Bf16:
        return "bf16";
    case WeightType::Q8_0:
        return "q8_0";
    case WeightType::Q4_K:
        return "q4_k";
    }
    return "";
}

inline bool parse_weight_type(std::string_view s, WeightType& out) {
    for (auto wt : kAllWeightTypes) {
        if (s == to_string(wt)) {
            out = wt;
            return true;
        }
    }
    return false;
}

struct SessionOptions {
    WeightType weight_type = WeightType::Native;
};

struct RequestOptions {
    // Only valid for masked-input generation (has_audio_input == false).
    // Must be omitted when audio input is supplied.
    std::optional<double> duration_sec;
    double temperature = 1.0;
    int top_k = 30;
    uint32_t seed = 0;
    double guidance_scale = 1.4;
    double audio_guidance_scale = 0.6;
    double role_guidance_scale = 3.6;
    TargetRole target_role = TargetRole::Masked;
    int style_rvq_levels = 6;
    bool use_mapper = true;
    bool has_audio_input = false;
    int input_sample_rate = 0;
    int input_channels = 0;
};

inline bool needs_soxr_resampling(int sample_rate) {
    return sample_rate > 0 && sample_rate != kSampleRate;
}

inline int64_t masked_duration_frames(double duration_sec) {
    if (!std::isfinite(duration_sec) || duration_sec < kMinDurationSec) return 0;
    const double frames = duration_sec / (double(kFrameMs) / 1000.0);
    return static_cast<int64_t>(std::ceil(frames - 1e-9));
}

inline bool validate(const RequestOptions& opts, std::string& error) {
    error.clear();
    if (opts.has_audio_input) {
        if (opts.duration_sec.has_value()) {
            error = "duration_sec cannot be set when audio input is supplied";
            return false;
        }
        if (opts.input_sample_rate <= 0) {
            error = "input_sample_rate must be positive when audio input is supplied";
            return false;
        }
        if (opts.input_channels != 1 && opts.input_channels != 2) {
            error = "input_channels must be 1 (mono) or 2 (stereo) when audio input is supplied";
            return false;
        }
    } else if (opts.duration_sec.has_value()) {
        if (!std::isfinite(*opts.duration_sec) || *opts.duration_sec < kMinDurationSec) {
            error = "duration_sec must be finite and at least 0.04";
            return false;
        }
    }

    if (!std::isfinite(opts.temperature) || opts.temperature < 0.0) {
        error = "temperature must be finite and >= 0";
        return false;
    }
    if (opts.top_k < 0 || opts.top_k > kMaxTopK) {
        error = "top_k must be in [0, 1024]";
        return false;
    }
    if (!std::isfinite(opts.guidance_scale) || opts.guidance_scale < -1.0 || opts.guidance_scale > 4.0) {
        error = "guidance_scale must be finite and in [-1, 4]";
        return false;
    }
    if (!std::isfinite(opts.audio_guidance_scale) || opts.audio_guidance_scale < 0.0 ||
        opts.audio_guidance_scale > 2.0) {
        error = "audio_guidance_scale must be finite and in [0, 2]";
        return false;
    }
    if (!std::isfinite(opts.role_guidance_scale) || opts.role_guidance_scale < -1.0 ||
        opts.role_guidance_scale > 4.0) {
        error = "role_guidance_scale must be finite and in [-1, 4]";
        return false;
    }
    if (opts.style_rvq_levels < 0 || opts.style_rvq_levels > kMaxStyleRvqLevels) {
        error = "style_rvq_levels must be in [0, 12]";
        return false;
    }
    return true;
}

inline std::string format_double(double v) {
    std::ostringstream oss;
    oss << std::setprecision(6) << std::defaultfloat << v;
    return oss.str();
}

inline std::pair<std::string, std::string> to_session_option_pair(const SessionOptions& opts) {
    return {kSessionWeightTypeKey, to_string(opts.weight_type)};
}

inline bool to_request_option_pairs(const RequestOptions& opts,
                                    std::vector<std::pair<std::string, std::string>>& out,
                                    std::string& error) {
    if (!validate(opts, error)) return false;
    out.clear();
    if (!opts.has_audio_input) {
        const double dur = opts.duration_sec.value_or(kDefaultDurationSec);
        out.emplace_back("duration_sec", format_double(dur));
    }
    out.emplace_back("temperature", format_double(opts.temperature));
    out.emplace_back("top_k", std::to_string(opts.top_k));
    out.emplace_back("seed", std::to_string(opts.seed));
    out.emplace_back("guidance_scale", format_double(opts.guidance_scale));
    out.emplace_back("audio_guidance_scale", format_double(opts.audio_guidance_scale));
    out.emplace_back("role_guidance_scale", format_double(opts.role_guidance_scale));
    out.emplace_back("target_role", to_string(opts.target_role));
    out.emplace_back("style_rvq_levels", std::to_string(opts.style_rvq_levels));
    out.emplace_back("use_mapper", opts.use_mapper ? "true" : "false");
    return true;
}

}  // namespace sound_magenta_rt3
