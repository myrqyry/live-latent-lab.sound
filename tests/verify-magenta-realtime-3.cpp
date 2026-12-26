#include "framework/magenta_realtime_3.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace sound_magenta_rt3;

static bool has_key(const std::vector<std::pair<std::string, std::string>>& pairs,
                    const std::string& key) {
    for (const auto& kv : pairs) {
        if (kv.first == key) return true;
    }
    return false;
}

static std::string find_val(const std::vector<std::pair<std::string, std::string>>& pairs,
                            const std::string& key) {
    for (const auto& kv : pairs) {
        if (kv.first == key) return kv.second;
    }
    return {};
}

int main() {
    // Geometry & constants.
    assert(std::string(kFamily) == "magenta_realtime_3");
    assert(std::string(kTask) == "gen");
    assert(kSampleRate == 48000);
    assert(kOutputChannels == 2);
    assert(kFrameMs == 40);
    assert(kFrameSamples == 1920);
    assert(kInputRvqLevels == 8);
    assert(kOutputRvqLevels == 12);
    assert(std::string(kWeightsLicense) == "CC-BY-4.0");
    assert(std::string(kUpstreamCodeLicense) == "Apache-2.0");

    // Catalog descriptors.
    assert(kPackages.size() == 2);
    const auto* f16 = find_package("magenta_realtime_3_base_f16");
    const auto* q8 = find_package("magenta-rt3-base-q8_0.gguf");
    assert(f16 != nullptr && f16->is_default);
    assert(q8 != nullptr && !q8->is_default);
    assert(std::string(f16->precision) == "f16");
    assert(std::string(q8->precision) == "q8_0");
    assert(std::string(f16->license) == "CC-BY-4.0");
    assert(std::string(q8->license) == "CC-BY-4.0");
    assert(find_package("nonexistent.gguf") == nullptr);

    // Resampling & frame rounding.
    assert(!needs_soxr_resampling(48000));
    assert(needs_soxr_resampling(44100));
    assert(needs_soxr_resampling(16000));
    assert(!needs_soxr_resampling(0));
    assert(masked_duration_frames(0.04) == 1);
    assert(masked_duration_frames(0.05) == 2);
    assert(masked_duration_frames(10.0) == 250);
    assert(masked_duration_frames(0.03) == 0);
    assert(masked_duration_frames(std::numeric_limits<double>::quiet_NaN()) == 0);

    // Enums round-trip.
    for (auto role : kAllTargetRoles) {
        TargetRole parsed = TargetRole::Masked;
        assert(parse_target_role(to_string(role), parsed));
        assert(parsed == role);
    }
    {
        TargetRole parsed = TargetRole::Masked;
        assert(!parse_target_role("vocals", parsed));
        assert(!parse_target_role("", parsed));
    }

    for (auto wt : kAllWeightTypes) {
        WeightType parsed = WeightType::Native;
        assert(parse_weight_type(to_string(wt), parsed));
        assert(parsed == wt);
    }
    {
        WeightType parsed = WeightType::Native;
        assert(!parse_weight_type("q5_k", parsed));
        assert(!parse_weight_type("", parsed));
    }

    {
        Mode m = Mode::Offline;
        assert(parse_mode("offline", m) && m == Mode::Offline);
        assert(parse_mode("streaming", m) && m == Mode::Streaming);
        assert(!parse_mode("batch", m));
    }

    // Session option serialization.
    {
        SessionOptions s;
        auto kv = to_session_option_pair(s);
        assert(kv.first == "magenta_realtime_3.weight_type");
        assert(kv.second == "native");
        s.weight_type = WeightType::Q8_0;
        kv = to_session_option_pair(s);
        assert(kv.second == "q8_0");
    }

    // Masked-input defaults include duration_sec=10.
    std::string err;
    std::vector<std::pair<std::string, std::string>> pairs;
    {
        RequestOptions r;
        assert(to_request_option_pairs(r, pairs, err));
        assert(err.empty());
        assert(has_key(pairs, "duration_sec"));
        assert(find_val(pairs, "duration_sec") == "10");
        assert(find_val(pairs, "temperature") == "1");
        assert(find_val(pairs, "top_k") == "30");
        assert(find_val(pairs, "seed") == "0");
        assert(find_val(pairs, "guidance_scale") == "1.4");
        assert(find_val(pairs, "audio_guidance_scale") == "0.6");
        assert(find_val(pairs, "role_guidance_scale") == "3.6");
        assert(find_val(pairs, "target_role") == "masked");
        assert(find_val(pairs, "style_rvq_levels") == "6");
        assert(find_val(pairs, "use_mapper") == "true");
    }

    // Audio-input request omits duration_sec when unset and rejects explicit duration_sec.
    {
        RequestOptions r;
        r.has_audio_input = true;
        r.input_sample_rate = 48000;
        r.input_channels = 2;
        r.target_role = TargetRole::Bass;
        r.use_mapper = false;
        assert(to_request_option_pairs(r, pairs, err));
        assert(!has_key(pairs, "duration_sec"));
        assert(find_val(pairs, "target_role") == "bass");
        assert(find_val(pairs, "use_mapper") == "false");

        r.duration_sec = 10.0;
        assert(!to_request_option_pairs(r, pairs, err));
        assert(!err.empty());
    }

    // Audio-input channel / rate validation.
    {
        RequestOptions r;
        r.has_audio_input = true;
        r.input_sample_rate = 0;
        r.input_channels = 2;
        assert(!validate(r, err));

        r.input_sample_rate = 44100;
        r.input_channels = 3;
        assert(!validate(r, err));

        r.input_channels = 1;
        assert(validate(r, err));
    }

    // Parameter bounds checks.
    {
        RequestOptions r;
        r.duration_sec = 0.039;
        assert(!validate(r, err));

        r.duration_sec = std::numeric_limits<double>::infinity();
        assert(!validate(r, err));

        r = RequestOptions{};
        r.temperature = -0.1;
        assert(!validate(r, err));

        r = RequestOptions{};
        r.top_k = 1025;
        assert(!validate(r, err));

        r = RequestOptions{};
        r.guidance_scale = 4.1;
        assert(!validate(r, err));

        r = RequestOptions{};
        r.audio_guidance_scale = -0.1;
        assert(!validate(r, err));

        r = RequestOptions{};
        r.role_guidance_scale = -1.1;
        assert(!validate(r, err));

        r = RequestOptions{};
        r.style_rvq_levels = 13;
        assert(!validate(r, err));
    }

    printf("MAGENTA_REALTIME_3_CONTRACT_PASS=1\n");
    return 0;
}
