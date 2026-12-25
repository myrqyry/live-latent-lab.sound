#include "framework/stt_config.hpp"
#include <cassert>
#include <iostream>

int main() {
    stts::SttConfig original;
    original.model = "whisper.bin";
    original.parakeet_model = "parakeet.litertlm";
    original.nemotron_model = "nemotron.gguf";

    auto live = original;
    live.threshold = -36;
    live.silence = 900;
    live.max_phrase = 6000;
    live.hold = 12000;
    live.target = "different-caption-uuid";
    live.prompt = "streamer names";
    live.while_muted = true;
    live.caption_lines = 3;
    assert(!stts::requires_model_reload(original, live));

    auto cold = original;
    cold.backend = "parakeet";
    assert(stts::requires_model_reload(original, cold));
    cold = original; cold.model = "another-whisper.bin";
    assert(stts::requires_model_reload(original, cold));
    cold = original; cold.whisper_device = "cpu";
    assert(stts::requires_model_reload(original, cold));
    cold = original; cold.language = "es";
    assert(stts::requires_model_reload(original, cold));
    cold = original; cold.translate = true;
    assert(stts::requires_model_reload(original, cold));
    cold = original; cold.threads = 8;
    assert(stts::requires_model_reload(original, cold));
    // Editing inactive engines must not unload the currently selected model.
    cold = original; cold.parakeet_model = "another-parakeet.litertlm";
    cold.parakeet_library = "libmediapipe.so"; cold.parakeet_device = "gpu";
    cold.nemotron_model = "another-nemotron.gguf"; cold.nemotron_device = "cpu";
    cold.nemotron_language = "es-ES"; cold.nemotron_threads = 6; cold.nemotron_right = 6;
    assert(!stts::requires_model_reload(original, cold));
    auto para = original; para.backend = "parakeet";
    cold = para; cold.parakeet_model = "another-parakeet.litertlm";
    assert(stts::requires_model_reload(para, cold));
    cold = para; cold.parakeet_library = "libmediapipe.so";
    assert(stts::requires_model_reload(para, cold));
    cold = para; cold.parakeet_device = "gpu";
    assert(stts::requires_model_reload(para, cold));
    cold = para; cold.model = "other.bin"; cold.whisper_device = "cpu";
    assert(!stts::requires_model_reload(para, cold));
    auto nemo = original; nemo.backend = "nemotron";
    cold = nemo; cold.nemotron_model = "another-nemotron.gguf";
    assert(stts::requires_model_reload(nemo, cold));
    cold = nemo; cold.nemotron_library = "libnemotron.so";
    assert(stts::requires_model_reload(nemo, cold));
    cold = nemo; cold.nemotron_language = "es-ES";
    assert(stts::requires_model_reload(nemo, cold));
    cold = nemo; cold.nemotron_threads = 6;
    assert(stts::requires_model_reload(nemo, cold));
    cold = nemo; cold.nemotron_device = "cpu";
    assert(stts::requires_model_reload(nemo, cold));
    cold = nemo; cold.nemotron_right = 6;
    assert(stts::requires_model_reload(nemo, cold));
    cold = nemo; cold.parakeet_device = "gpu"; cold.model = "unused.bin";
    assert(!stts::requires_model_reload(nemo, cold));
    cold=original;cold.zipformer_model="zipformer";cold.zipformer_threads=4;
    assert(!stts::requires_model_reload(original,cold));
    auto zip=original;zip.backend="zipformer";
    cold=zip;cold.zipformer_threads=4;assert(stts::requires_model_reload(zip,cold));
    cold=zip;cold.zipformer_model="new-model";assert(stts::requires_model_reload(zip,cold));
    cold=zip;cold.model="unused";cold.caption_lines=4;assert(!stts::requires_model_reload(zip,cold));
    live=original;live.whisper_decode.beam=true;live.whisper_decode.temperature=.2f;
    assert(!stts::requires_model_reload(original,live));
    cold=zip;cold.zipformer_decode.beam=true;assert(stts::requires_model_reload(zip,cold));
    cold=zip;cold.zipformer_decode.paths=8;assert(stts::requires_model_reload(zip,cold));
    cold=zip;cold.zipformer_decode.blank_penalty=.2f;assert(stts::requires_model_reload(zip,cold));
    cold=original;cold.zipformer_decode.beam=true;assert(!stts::requires_model_reload(original,cold));
    assert(!stts::requires_model_reload(original, original));
    auto moshi=original;moshi.backend="moshi_native";
    cold=moshi;cold.moshi_model_root="/models";assert(stts::requires_model_reload(moshi,cold));
    cold=moshi;cold.moshi_worker="/worker";assert(stts::requires_model_reload(moshi,cold));
    cold=moshi;cold.moshi_runtime="/runtime";assert(stts::requires_model_reload(moshi,cold));
    cold=moshi;cold.moshi_q4_model="/quant";assert(stts::requires_model_reload(moshi,cold));
    cold=original;cold.moshi_model_root="/models";assert(!stts::requires_model_reload(original,cold));
    // VibeASR is selected through the same STT model lifecycle.
    auto vibe=original;vibe.backend="vibeasr";
    cold=vibe;cold.vibeasr_model_root="/models";assert(stts::requires_model_reload(vibe,cold));
    cold=vibe;cold.vibeasr_worker="/worker";assert(stts::requires_model_reload(vibe,cold));
    cold=vibe;cold.vibeasr_threads=5;assert(stts::requires_model_reload(vibe,cold));
    cold=original;cold.vibeasr_model_root="/models";assert(!stts::requires_model_reload(original,cold));
    std::cout << "SOUND_STT_CONFIG_POLICY_PASS=1\n";
}
