#include <obs.h>
#include "engines/bpe_tokenizer.hpp"
#include "engines/chatterbox_engine.hpp"
#include "engines/matchering_engine.hpp"
#include "engines/musicgen_engine.hpp"
#include "engines/mediapipe_onnx_engine.hpp"
#include "engines/whisper_engine.hpp"
#include "engines/whisper_onnx_config.hpp"
#include <filesystem>
#include <iostream>

int main(int argc, char** argv)
{
    if (argc < 2 || argc > 3) return 1;
    const std::filesystem::path root(argv[1]);
    const auto file = [&](const char* name) { return (root / name).string(); };

    if (argc == 3 && std::string(argv[2]) == "fallback-only") {
        stts::MusicGenEngine engine;
        const std::vector<float> fallback(4096, 0.75f);
        for (int i = 0; i < 3; ++i) {
            engine.set_fallback_wav(fallback.data(), fallback.size());
            if (engine.generate("a", 0.025f).front() != fallback.front()) return 11;
            if (engine.initialize(file("no-models"))) return 12;
            if (engine.generate("a", 0.025f).front() == fallback.front()) return 13;
        }
        return 0;
    }

    stts::BPETokenizer tokenizer;
    if (!tokenizer.load(file("bpe.json"), file("merges.txt")) ||
        tokenizer.encode("a b") != std::vector<int64_t>{1, 2} ||
        tokenizer.decode({1, 2}) != "a b") return 2;
    if (!tokenizer.load(file("alternate-bpe.json"), file("merges.txt")) ||
        tokenizer.encode("a b") != std::vector<int64_t>{11, 12} ||
        !tokenizer.get_token_str(1).empty() ||
        tokenizer.load(file("bpe.json"), file("missing-merges.txt")) ||
        tokenizer.is_ready() || !tokenizer.encode("a b").empty() ||
        !tokenizer.get_token_str(11).empty() || !tokenizer.get_token_str(1).empty() ||
        !tokenizer.load(file("bpe.json"), file("merges.txt")) ||
        tokenizer.encode("a b") != std::vector<int64_t>{1, 2}) return 14;

    stts::MatcheringEngine matcher;
    if (!matcher.initialize(file("reference.wav"))) return 3;
    const auto profile = matcher.reference_profile();
    if (!profile.ready || !std::isfinite(profile.rms) || profile.rms <= 0.f ||
        !std::all_of(profile.energy.begin(), profile.energy.end(),
                     [](float value) { return std::isfinite(value); })) return 4;

    stts::WhisperEngine whisper;
    const auto config = stts::whisper_onnx_source_config(file("text_encoder.onnx"),
        file("text_encoder.onnx"), 4, "en", "cpu");
    if (!whisper.initialize(config)) return 5;

    stts::MusicGenEngine music;
    if (!music.initialize(root.string())) return 6;
    const auto wave = music.generate("a", 0.025f);
    if (wave.size() != 800 || std::abs(wave.front() - 0.25f) > 1e-6) return 7;

    stts::ChatterboxEngine speech;
    const auto speech_config = file("speech_encoder.onnx") + "|" + file("embed_tokens.onnx") +
        "|" + file("language_model.onnx") + "|" + file("speech_decoder.onnx") + "|2|cpu";
    if (!speech.initialize(speech_config)) return 15;
    speech.set_text("a");
    if (speech.process(std::vector<float>(256, .1f), 24000) != std::vector<float>{6562.f})
        return 16;

    stts::MediapipeOnnxEngine media;
    if (!media.initialize(file("media.onnx"))) return 8;
    Ort::Env env(ORT_LOGGING_LEVEL_WARNING, "name-fixture");
    Ort::SessionOptions opts;
    Ort::Session session(env, file("media.onnx").c_str(), opts);
    std::vector<std::string> names;
    std::vector<const char*> views;
    for (bool input : {true, false}) {
        stts::cache_onnx_names(session, input, names, views);
        if (names.size() != 3 || views.size() != names.size()) return 9;
        for (size_t i = 0; i < names.size(); ++i)
            if (views[i] != names[i].c_str() || names[i].empty()) return 10;
    }
    std::cout << "SOUND_EXPERIMENTAL_ENGINE_CONTRACTS_PASS\n";
}
