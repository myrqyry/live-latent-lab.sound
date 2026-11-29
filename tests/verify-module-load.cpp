// Real libobs module registration smoke test.
// Expected set is explicit; all non-selected historical effect IDs must be absent.
#include <obs.h>
#include <obs-module.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

struct Effect { const char *id; const char *gate; };
static const Effect effects[] = {
    {"stts_rvc_filter", "rvc"},
    {"sound_dac_filter", "codec_dac"},
    {"meanvc2_bridge_source", "meanvc2_bridge"},
    {"demucs_audio_filter", "demucs_filter"},
    {"mic_modeler_filter", nullptr},
    {"stem_live_buffered_filter", "stem_live"},
    {"stem_live_melband_filter", "stem_live"},
    {"stem_live_output", "stem_live"},
    {"deepfilter_noise_suppression", "deepfilter"},
    {"matchering_filter", "matchering"},
    {"demucs_stem_output", "demucs_source"},
    {"demucs_stem_source", "demucs_source"},
    {"chatterbox_source", "chatterbox"},
    {"kokoro_tts_source", "kokoro"},
    {"musicgen_source", "musicgen"},
    {"whisper_text_source", "whisper"},
    {"sound_stt_filter", "stt"},
    {"sound_audio_diffusion_source", "diffusion"},
    {"sound_ddsp_filter", "ddsp"},
    {"mediapipe_filter", "mediapipe"},
    {"yamnet_classifier_source", "yamnet"},
    {"sound_kokoro_tts_source", nullptr},
    {"sound_piper_tts_source", nullptr},
    {"sound_chatterbox_tts_source", nullptr},
    {"sound_tiktok_tts_source", nullptr},
    {"sound_tts_source", "tts"},
};

static bool contains(const std::string &list, const char *candidate)
{
    size_t start = 0;
    while (start <= list.size()) {
        size_t end = list.find(';', start);
        if (end == std::string::npos) end = list.size();
        if (list.substr(start, end - start) == candidate) return true;
        if (end == list.size()) break;
        start = end + 1;
    }
    return false;
}

int main(int argc, char **argv)
{
    if (argc != 4) {
        std::fprintf(stderr, "usage: check MODULE.so DATA_DIR EXPECTED_EFFECTS_SEMICOLON_LIST\n");
        return 2;
    }
    const std::string expected = argv[3];
    if (!obs_startup("en-US", nullptr, nullptr)) return 2;

    obs_module_t *module = nullptr;
    int open = obs_open_module(&module, argv[1], argv[2]);
    if (open != MODULE_SUCCESS) {
        std::fprintf(stderr, "SOUND_MODULE_OPEN_FAILED=%d\n", open);
        obs_shutdown();
        return 3;
    }
    bool initialized = obs_init_module(module);
    bool matched = initialized && std::string(obs_get_module_name(module)) == "lll.sound";
    int registered = 0;
    for (const auto &item : effects) {
        obs_properties_t *props = initialized ? obs_get_source_properties(item.id) : nullptr;
        const bool found = props != nullptr;
        const bool wanted = item.gate && contains(expected, item.gate);
        if (found) {
            ++registered;
            const auto* label=obs_source_get_display_name(item.id);
            if (!label || std::strncmp(label,"lll.sound ",10)!=0) {
                std::fprintf(stderr,"DISPLAY_NAMESPACE_MISMATCH id=%s\n",item.id);
                matched=false;
            }
        }
        if (found != wanted) {
            std::fprintf(stderr, "REGISTRY_MISMATCH id=%s expected=%d actual=%d\n",
                         item.id, wanted, found);
            matched = false;
        }
        if (props) obs_properties_destroy(props);
    }
    if(const char* path=std::getenv("SOUND_DAC_EXPECT_DEFAULT_HELPER")){
        auto* defaults=obs_get_source_defaults("sound_dac_filter");
        const bool same=defaults&&std::string(obs_data_get_string(defaults,"helper"))==path;
        if(defaults)obs_data_release(defaults);
        std::printf("SOUND_DAC_DEFAULT_HELPER_MATCH=%d\n",int(same));matched &= same;
    }
    if(std::getenv("SOUND_EXPECT_NATIVE_STEM")){
        auto* props=obs_get_source_properties("stem_live_melband_filter");
        auto* field=props?obs_properties_get(props,"native_backend"):nullptr;
        bool enabled=field&&obs_property_enabled(field);
        if(props)obs_properties_destroy(props);
        std::printf("SOUND_NATIVE_STEM_PICKER_ENABLED=%d\n",int(enabled));matched &= enabled;
    }
    std::printf("SOUND_REGISTRY_MATCH=%d EXPECTED=[%s] ACTUAL_COUNT=%d\n",
                matched, expected.c_str(), registered);
    obs_shutdown();
    return matched ? 0 : 1;
}
