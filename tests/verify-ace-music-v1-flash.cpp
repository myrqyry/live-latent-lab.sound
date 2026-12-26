#include "framework/ace_music_v1_flash.hpp"

#include <cassert>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace sound_ace_music;

static std::string find_val(const std::vector<std::pair<std::string, std::string>>& pairs,
                            const std::string& key) {
    for (const auto& kv : pairs) {
        if (kv.first == key) return kv.second;
    }
    return {};
}

static bool has_key(const std::vector<std::pair<std::string, std::string>>& pairs,
                    const std::string& key) {
    for (const auto& kv : pairs) {
        if (kv.first == key) return true;
    }
    return false;
}

int main() {
    // Constants & licenses.
    assert(std::string(kFamily) == "ace_music");
    assert(std::string(kTask) == "gen");
    assert(kSampleRate == 48000);
    assert(kOutputChannels == 2);
    assert(kFrameMs == 40);
    assert(kFrameSamples == 1920);
    assert(std::string(kWeightsLicense) == "ACE-Music-v1-Flash-Community");
    assert(std::string(kClassifierLicense) == "BSD-3-Clause");

    // Packages.
    assert(kPackages.size() == 3);
    const auto* q8 = find_package("ace_music_v1_flash_q8_0");
    const auto* q4 = find_package("ace-music-v1-flash-q4_0.gguf");
    const auto* f16 = find_package("ace_music_v1_flash_f16");
    assert(q8 != nullptr && q8->is_default);
    assert(q4 != nullptr && !q4->is_default);
    assert(f16 != nullptr && !f16->is_default);
    assert(q4->approx_bytes < q8->approx_bytes && q8->approx_bytes < f16->approx_bytes);
    assert(find_package("unknown.gguf") == nullptr);

    // Enums.
    {
        MemSaver ms = MemSaver::Off;
        assert(parse_mem_saver("off", ms) && ms == MemSaver::Off);
        assert(parse_mem_saver("0", ms) && ms == MemSaver::Off);
        assert(parse_mem_saver("balanced", ms) && ms == MemSaver::Balanced);
        assert(parse_mem_saver("1", ms) && ms == MemSaver::Balanced);
        assert(parse_mem_saver("true", ms) && ms == MemSaver::Balanced);
        assert(parse_mem_saver("aggressive", ms) && ms == MemSaver::Aggressive);
        assert(parse_mem_saver("2", ms) && ms == MemSaver::Aggressive);
        assert(!parse_mem_saver("ultra", ms));
    }
    {
        PerfMode pm = PerfMode::Off;
        assert(parse_perf_mode("off", pm) && pm == PerfMode::Off);
        assert(parse_perf_mode("cuda_perf", pm) && pm == PerfMode::CudaPerf);
        assert(!parse_perf_mode("turbo", pm));
    }
    {
        SamplerMode sm = SamplerMode::Ab3;
        assert(parse_sampler_mode("ab3", sm) && sm == SamplerMode::Ab3);
        assert(parse_sampler_mode("euler", sm) && sm == SamplerMode::Euler);
        assert(!parse_sampler_mode("ddim", sm));
    }
    {
        VaeWeightType vw = VaeWeightType::Native;
        assert(parse_vae_weight_type("native", vw) && vw == VaeWeightType::Native);
        assert(parse_vae_weight_type("f16", vw) && vw == VaeWeightType::F16);
        assert(parse_vae_weight_type("f32", vw) && vw == VaeWeightType::F32);
        assert(!parse_vae_weight_type("q8_0", vw));
    }
    for (auto wt : kAllWeightTypes) {
        WeightType parsed = WeightType::Native;
        assert(parse_weight_type(to_string(wt), parsed) && parsed == wt);
    }

    // mem_saver caps effective VAE tile frames at 64.
    {
        SessionOptions s;
        assert(effective_vae_tile_frames(s) == 128);
        s.mem_saver = MemSaver::Balanced;
        assert(effective_vae_tile_frames(s) == 64);
        s.vae_tile_frames = 48;
        assert(effective_vae_tile_frames(s) == 48);
    }

    // Session option validation & serialization.
    std::string err;
    std::vector<std::pair<std::string, std::string>> pairs;
    {
        SessionOptions s;
        assert(to_session_option_pairs(s, Mode::Offline, pairs, err));
        assert(find_val(pairs, "ace_music.mem_saver") == "off");
        assert(find_val(pairs, "ace_music.perf_mode") == "off");
        assert(find_val(pairs, "ace_music.vae_tile_frames") == "128");
        assert(find_val(pairs, "ace_music.vae_implicit_gemm") == "true");
        assert(find_val(pairs, "ace_music.vae_direct_output_conv") == "false");

        // stage_release + pipeline_overlap conflict.
        s.stage_release = true;
        s.pipeline_overlap = true;
        assert(!validate(s, Mode::Offline, err));

        // stage_release offline only.
        s.pipeline_overlap.reset();
        assert(validate(s, Mode::Offline, err));
        assert(!validate(s, Mode::Streaming, err));

        // pipeline_overlap offline only.
        s.stage_release.reset();
        s.pipeline_overlap = true;
        assert(!validate(s, Mode::Streaming, err));

        // Tile frame bounds.
        s = SessionOptions{};
        s.vae_tile_frames = 32;
        assert(!validate(s, Mode::Offline, err));
        s.vae_tile_frames = 129;
        assert(!validate(s, Mode::Offline, err));
    }

    // Request option validation & serialization.
    {
        RequestOptions r;
        assert(to_request_option_pairs(r, Mode::Offline, pairs, err));
        assert(find_val(pairs, "duration_sec") == "30");
        assert(find_val(pairs, "num_inference_steps") == "15");
        assert(find_val(pairs, "sampler_mode") == "ab3");
        assert(find_val(pairs, "loop_depth") == "2");
        assert(find_val(pairs, "seed") == "42");
        assert(!has_key(pairs, "stream_chunk_policy"));

        assert(to_request_option_pairs(r, Mode::Streaming, pairs, err));
        assert(find_val(pairs, "stream_chunk_policy") == "fixed");
        assert(find_val(pairs, "stream_frames_per_event") == "768");

        r.stop_after = StopAfter::Semantic;
        assert(validate(r, Mode::Offline, err));
        assert(!validate(r, Mode::Streaming, err));

        r = RequestOptions{};
        r.duration_sec = 0.07;
        assert(!validate(r, Mode::Offline, err));
        r.duration_sec = 601.0;
        assert(!validate(r, Mode::Offline, err));
        r.duration_sec = std::numeric_limits<double>::quiet_NaN();
        assert(!validate(r, Mode::Offline, err));

        r = RequestOptions{};
        r.loop_depth = 4;
        assert(!validate(r, Mode::Offline, err));
        r = RequestOptions{};
        r.stream_frames_per_event = 31;
        assert(!validate(r, Mode::Streaming, err));
    }

    printf("ACE_MUSIC_V1_FLASH_CONTRACT_PASS=1\n");
    return 0;
}
