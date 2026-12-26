#pragma once
// Contract, catalog metadata, and option validation for audio.cpp's native
// ace_music family (ACE Music V1 Flash).
// Verified against audio.cpp commit 3f469993 (docs/models/ace_music.md,
// model_specs/ace_music.json, and docs/model_licenses.md).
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

namespace sound_ace_music {

inline constexpr const char* kFamily = "ace_music";
inline constexpr const char* kTask = "gen";
inline constexpr const char* kHuggingFaceRepo = "audio-cpp/ACE-Music-V1-Flash-GGUF";
inline constexpr const char* kRepoUrl = "https://huggingface.co/audio-cpp/ACE-Music-V1-Flash-GGUF";
inline constexpr const char* kLicenseUrl =
    "https://huggingface.co/ACE-Music/ACE-Music-V1-Flash/blob/main/LICENSE";
inline constexpr const char* kWeightsLicense = "ACE-Music-v1-Flash-Community";
inline constexpr const char* kClassifierLicense = "BSD-3-Clause";
inline constexpr const char* kUpstreamCodeLicense = "Apache-2.0";
inline constexpr const char* kAttribution =
    "ACE Music V1 Flash weights under ACE Music v1 Flash Community License Agreement "
    "(visible ACE Music attribution required; revenue and music-generation-service "
    "conditions apply). Packaged py3langid classifier is BSD-3-Clause.";

inline constexpr int kSampleRate = 48000;
inline constexpr int kOutputChannels = 2;
inline constexpr int kFrameMs = 40;
inline constexpr int kFrameSamples = (kSampleRate * kFrameMs) / 1000;  // 1920

inline constexpr double kMinDurationSec = 0.08;
inline constexpr double kMaxDurationSec = 600.0;
inline constexpr double kDefaultDurationSec = 30.0;
inline constexpr uint32_t kDefaultSeed = 42;
inline constexpr int kDefaultInferenceSteps = 15;
inline constexpr int kMinLoopDepth = 1;
inline constexpr int kMaxLoopDepth = 3;
inline constexpr int kDefaultLoopDepth = 2;
inline constexpr int kMinStreamFramesPerEvent = 32;
inline constexpr int kMaxStreamFramesPerEvent = 768;
inline constexpr int kDefaultStreamFramesPerEvent = 768;
inline constexpr int kMinVaeTileFrames = 33;
inline constexpr int kMaxVaeTileFrames = 128;
inline constexpr int kDefaultVaeTileFrames = 128;
inline constexpr int kMemSaverVaeTileCap = 64;
inline constexpr int kMinKvCacheAlignment = 1;
inline constexpr int kMaxKvCacheAlignment = 24576;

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
inline constexpr std::array<Package, 3> kPackages{{
    {
        "ace_music_v1_flash_q8_0",
        "ACE Music V1 Flash Q8_0",
        "ace-music-v1-flash-q8_0.gguf",
        "q8_0",
        "https://huggingface.co/audio-cpp/ACE-Music-V1-Flash-GGUF/resolve/main/ace-music-v1-flash-q8_0.gguf",
        kWeightsLicense,
        6770000000ULL,
        true,
    },
    {
        "ace_music_v1_flash_q4_0",
        "ACE Music V1 Flash Q4_0",
        "ace-music-v1-flash-q4_0.gguf",
        "q4_0",
        "https://huggingface.co/audio-cpp/ACE-Music-V1-Flash-GGUF/resolve/main/ace-music-v1-flash-q4_0.gguf",
        kWeightsLicense,
        4890000000ULL,
        false,
    },
    {
        "ace_music_v1_flash_f16",
        "ACE Music V1 Flash F16",
        "ace-music-v1-flash-f16.gguf",
        "f16",
        "https://huggingface.co/audio-cpp/ACE-Music-V1-Flash-GGUF/resolve/main/ace-music-v1-flash-f16.gguf",
        kWeightsLicense,
        10300000000ULL,
        false,
    },
}};

inline const Package* find_package(std::string_view id_or_filename) {
    for (const auto& pkg : kPackages) {
        if (id_or_filename == pkg.id || id_or_filename == pkg.filename) return &pkg;
    }
    return nullptr;
}

enum class Mode { Offline, Streaming };

inline constexpr const char* to_string(Mode m) {
    return m == Mode::Offline ? "offline" : "streaming";
}

inline bool parse_mode(std::string_view s, Mode& out) {
    if (s == "offline") { out = Mode::Offline; return true; }
    if (s == "streaming") { out = Mode::Streaming; return true; }
    return false;
}

enum class StopAfter { Audio, Semantic };

inline constexpr const char* to_string(StopAfter v) {
    return v == StopAfter::Audio ? "audio" : "semantic";
}

inline bool parse_stop_after(std::string_view s, StopAfter& out) {
    if (s == "audio") { out = StopAfter::Audio; return true; }
    if (s == "semantic") { out = StopAfter::Semantic; return true; }
    return false;
}

enum class SamplerMode { Ab3, Euler };

inline constexpr const char* to_string(SamplerMode v) {
    return v == SamplerMode::Ab3 ? "ab3" : "euler";
}

inline bool parse_sampler_mode(std::string_view s, SamplerMode& out) {
    if (s == "ab3") { out = SamplerMode::Ab3; return true; }
    if (s == "euler") { out = SamplerMode::Euler; return true; }
    return false;
}

enum class StreamChunkPolicy { Fixed, Grow };

inline constexpr const char* to_string(StreamChunkPolicy v) {
    return v == StreamChunkPolicy::Fixed ? "fixed" : "grow";
}

inline bool parse_stream_chunk_policy(std::string_view s, StreamChunkPolicy& out) {
    if (s == "fixed") { out = StreamChunkPolicy::Fixed; return true; }
    if (s == "grow") { out = StreamChunkPolicy::Grow; return true; }
    return false;
}

enum class MemSaver { Off, Balanced, Aggressive };

inline constexpr const char* to_string(MemSaver v) {
    switch (v) {
    case MemSaver::Off: return "off";
    case MemSaver::Balanced: return "balanced";
    case MemSaver::Aggressive: return "aggressive";
    }
    return "";
}

inline bool parse_mem_saver(std::string_view s, MemSaver& out) {
    if (s == "off" || s == "0" || s == "false" || s == "no") { out = MemSaver::Off; return true; }
    if (s == "balanced" || s == "1" || s == "true" || s == "yes" || s == "on") { out = MemSaver::Balanced; return true; }
    if (s == "aggressive" || s == "2") { out = MemSaver::Aggressive; return true; }
    return false;
}

enum class PerfMode { Off, CudaPerf };

inline constexpr const char* to_string(PerfMode v) {
    return v == PerfMode::Off ? "off" : "cuda_perf";
}

inline bool parse_perf_mode(std::string_view s, PerfMode& out) {
    if (s == "off") { out = PerfMode::Off; return true; }
    if (s == "cuda_perf") { out = PerfMode::CudaPerf; return true; }
    return false;
}

enum class WeightType { Native, F32, F16, Bf16, Q8_0 };

inline constexpr std::array<WeightType, 5> kAllWeightTypes{{
    WeightType::Native, WeightType::F32, WeightType::F16, WeightType::Bf16, WeightType::Q8_0,
}};

inline constexpr const char* to_string(WeightType wt) {
    switch (wt) {
    case WeightType::Native: return "native";
    case WeightType::F32: return "f32";
    case WeightType::F16: return "f16";
    case WeightType::Bf16: return "bf16";
    case WeightType::Q8_0: return "q8_0";
    }
    return "";
}

inline bool parse_weight_type(std::string_view s, WeightType& out) {
    for (auto wt : kAllWeightTypes) {
        if (s == to_string(wt)) { out = wt; return true; }
    }
    return false;
}

enum class VaeWeightType { Native, F16, F32 };

inline constexpr const char* to_string(VaeWeightType wt) {
    switch (wt) {
    case VaeWeightType::Native: return "native";
    case VaeWeightType::F16: return "f16";
    case VaeWeightType::F32: return "f32";
    }
    return "";
}

inline bool parse_vae_weight_type(std::string_view s, VaeWeightType& out) {
    if (s == "native") { out = VaeWeightType::Native; return true; }
    if (s == "f16") { out = VaeWeightType::F16; return true; }
    if (s == "f32") { out = VaeWeightType::F32; return true; }
    return false;
}

struct SessionOptions {
    WeightType llm_weight_type = WeightType::Native;
    WeightType dit_weight_type = WeightType::Native;
    WeightType text_encoder_weight_type = WeightType::Native;
    VaeWeightType vae_weight_type = VaeWeightType::Native;
    MemSaver mem_saver = MemSaver::Off;
    std::optional<bool> stage_release;
    std::optional<int> kv_cache_alignment;
    PerfMode perf_mode = PerfMode::Off;
    std::optional<bool> packed_projections;
    std::optional<bool> pipeline_overlap;
    bool vae_implicit_gemm = true;
    bool vae_direct_output_conv = false;
    int vae_tile_frames = kDefaultVaeTileFrames;
    std::string exec_plan_json;
    std::string lora_path;
    double lora_scale = 1.0;
};

struct RequestOptions {
    std::string text;
    std::string lyrics;
    StopAfter stop_after = StopAfter::Audio;
    bool export_semantic = false;
    double duration_sec = kDefaultDurationSec;
    std::string language = "auto";
    int num_inference_steps = kDefaultInferenceSteps;
    SamplerMode sampler_mode = SamplerMode::Ab3;
    int loop_depth = kDefaultLoopDepth;
    StreamChunkPolicy stream_chunk_policy = StreamChunkPolicy::Fixed;
    int stream_frames_per_event = kDefaultStreamFramesPerEvent;
    bool generate_score = false;
    uint32_t seed = kDefaultSeed;
};

inline int effective_vae_tile_frames(const SessionOptions& opts) {
    if (opts.mem_saver != MemSaver::Off && opts.vae_tile_frames > kMemSaverVaeTileCap) {
        return kMemSaverVaeTileCap;
    }
    return opts.vae_tile_frames;
}

inline bool validate(const SessionOptions& opts, Mode mode, std::string& error) {
    error.clear();
    if (opts.vae_tile_frames < kMinVaeTileFrames || opts.vae_tile_frames > kMaxVaeTileFrames) {
        error = "vae_tile_frames must be in [33, 128]";
        return false;
    }
    if (opts.kv_cache_alignment.has_value() &&
        (*opts.kv_cache_alignment < kMinKvCacheAlignment || *opts.kv_cache_alignment > kMaxKvCacheAlignment)) {
        error = "kv_cache_alignment must be in [1, 24576]";
        return false;
    }
    if (!std::isfinite(opts.lora_scale) || opts.lora_scale < 0.0) {
        error = "lora_scale must be finite and >= 0";
        return false;
    }
    if (opts.stage_release.value_or(false) && opts.pipeline_overlap.value_or(false)) {
        error = "stage_release and pipeline_overlap cannot both be enabled";
        return false;
    }
    if (mode == Mode::Streaming) {
        if (opts.stage_release.value_or(false)) {
            error = "stage_release is offline only";
            return false;
        }
        if (opts.pipeline_overlap.value_or(false)) {
            error = "pipeline_overlap requires offline mode";
            return false;
        }
    }
    return true;
}

inline bool validate(const RequestOptions& opts, Mode mode, std::string& error) {
    error.clear();
    if (!std::isfinite(opts.duration_sec) || opts.duration_sec < kMinDurationSec ||
        opts.duration_sec > kMaxDurationSec) {
        error = "duration_sec must be finite and in [0.08, 600]";
        return false;
    }
    if (opts.num_inference_steps < 1) {
        error = "num_inference_steps must be >= 1";
        return false;
    }
    if (opts.loop_depth < kMinLoopDepth || opts.loop_depth > kMaxLoopDepth) {
        error = "loop_depth must be in [1, 3]";
        return false;
    }
    if (opts.stream_frames_per_event < kMinStreamFramesPerEvent ||
        opts.stream_frames_per_event > kMaxStreamFramesPerEvent) {
        error = "stream_frames_per_event must be in [32, 768]";
        return false;
    }
    if (mode == Mode::Streaming && opts.stop_after == StopAfter::Semantic) {
        error = "stop_after=semantic is offline only";
        return false;
    }
    return true;
}

inline std::string format_double(double v) {
    std::ostringstream oss;
    oss << std::setprecision(6) << std::defaultfloat << v;
    return oss.str();
}

inline bool to_session_option_pairs(const SessionOptions& opts,
                                    Mode mode,
                                    std::vector<std::pair<std::string, std::string>>& out,
                                    std::string& error) {
    if (!validate(opts, mode, error)) return false;
    out.clear();
    out.emplace_back("ace_music.llm_weight_type", to_string(opts.llm_weight_type));
    out.emplace_back("ace_music.dit_weight_type", to_string(opts.dit_weight_type));
    out.emplace_back("ace_music.text_encoder_weight_type", to_string(opts.text_encoder_weight_type));
    out.emplace_back("ace_music.vae_weight_type", to_string(opts.vae_weight_type));
    out.emplace_back("ace_music.mem_saver", to_string(opts.mem_saver));
    out.emplace_back("ace_music.perf_mode", to_string(opts.perf_mode));
    out.emplace_back("ace_music.vae_implicit_gemm", opts.vae_implicit_gemm ? "true" : "false");
    out.emplace_back("ace_music.vae_direct_output_conv", opts.vae_direct_output_conv ? "true" : "false");
    out.emplace_back("ace_music.vae_tile_frames", std::to_string(opts.vae_tile_frames));
    if (opts.stage_release.has_value()) {
        out.emplace_back("ace_music.stage_release", *opts.stage_release ? "true" : "false");
    }
    if (opts.kv_cache_alignment.has_value()) {
        out.emplace_back("ace_music.kv_cache_alignment", std::to_string(*opts.kv_cache_alignment));
    }
    if (opts.packed_projections.has_value()) {
        out.emplace_back("ace_music.packed_projections", *opts.packed_projections ? "true" : "false");
    }
    if (opts.pipeline_overlap.has_value()) {
        out.emplace_back("ace_music.pipeline_overlap", *opts.pipeline_overlap ? "true" : "false");
    }
    if (!opts.exec_plan_json.empty()) {
        out.emplace_back("ace_music.exec_plan", opts.exec_plan_json);
    }
    if (!opts.lora_path.empty()) {
        out.emplace_back("ace_music.lora", opts.lora_path);
        out.emplace_back("ace_music.lora_scale", format_double(opts.lora_scale));
    }
    return true;
}

inline bool to_request_option_pairs(const RequestOptions& opts,
                                    Mode mode,
                                    std::vector<std::pair<std::string, std::string>>& out,
                                    std::string& error) {
    if (!validate(opts, mode, error)) return false;
    out.clear();
    if (!opts.lyrics.empty()) out.emplace_back("lyrics", opts.lyrics);
    out.emplace_back("stop_after", to_string(opts.stop_after));
    out.emplace_back("export_semantic", opts.export_semantic ? "true" : "false");
    out.emplace_back("duration_sec", format_double(opts.duration_sec));
    out.emplace_back("language", opts.language.empty() ? "auto" : opts.language);
    out.emplace_back("num_inference_steps", std::to_string(opts.num_inference_steps));
    out.emplace_back("sampler_mode", to_string(opts.sampler_mode));
    out.emplace_back("loop_depth", std::to_string(opts.loop_depth));
    if (mode == Mode::Streaming) {
        out.emplace_back("stream_chunk_policy", to_string(opts.stream_chunk_policy));
        out.emplace_back("stream_frames_per_event", std::to_string(opts.stream_frames_per_event));
    }
    out.emplace_back("generate_score", opts.generate_score ? "true" : "false");
    out.emplace_back("seed", std::to_string(opts.seed));
    return true;
}

}  // namespace sound_ace_music
