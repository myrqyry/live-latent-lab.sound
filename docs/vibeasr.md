# VibeASR / BitNet CPU recognition

**lll.sound STT** → **Speech recognition engine** → **VibeASR / BitNet (CPU)** uses the MIT-licensed [VibeASR.cpp](https://github.com/microsoft/VibeASR.cpp) native runtime. Choose the directory containing both files from the [pinned Microsoft model revision](https://huggingface.co/microsoft/VibeVoice-ASR-BitNet/tree/66e78021ab8f5f06133d1ab421ba4d348bda97c9):

- `vibeasr-vae-encoder-i8_s.gguf`
- `vibeasr-lm-i2_s-embed-q6_k.gguf`

They occupy about 1.58 GB together. Set **VibeASR CPU threads** (1–8, default 3); the compute device is CPU only. The filter starts its own local worker, reuses the loaded models between completed phrases, cancels and reaps it on disable or epoch invalidation, and uses the same caption destination, energy gate, phrase timing and native Sound transcript signal as other engines. No service, cloud fallback, interim captions, speaker labels, or translation within the recognizer are required or claimed. The shared translation stage can consume completed phrases independently when available.

## Runtime setup

A package builder can place `sound-vibeasr-worker` and its provenance files in `bin/64bit/stt-runtime` using `SOUND_STT_VIBEASR_RUNTIME_DIR`. Alternatively, choose the binary in OBS Settings → Live Latent Lab → lll.sound → Shared runtime dependencies, or in the filter's runtime override. This is a persistent path, not a service to start by hand. Open **Refresh recognition status** to distinguish missing model/runtime files from load errors.

Build the qualified worker from a disposable dependency checkout (Linux with GCC/Clang, CMake, Git):

```sh
git clone --recursive https://github.com/microsoft/VibeASR.cpp.git /path/to/VibeASR.cpp
git -C /path/to/VibeASR.cpp checkout c4334009c88060f86cdbbd684b62662f710b6c20
git -C /path/to/VibeASR.cpp submodule update --init --recursive
bash tools/build-vibeasr-runtime.sh /path/to/VibeASR.cpp /path/to/new-vibeasr-runtime
```

The checked patch pins the original server source and exchanges bounded length-prefixed final text rather than the upstream token-line / delimiter protocol. It loads 16 kHz WAV data from an inherited anonymous Linux memory file; microphone phrases do not become disk files. The build script verifies the submodule revision, carries source notices and writes a SHA-256 manifest. Keep the model weights separate and review downstream third-party redistribution notices before publishing any installer.

## Qualification

On Linux Mint, OBS 32.0.1 and a Ryzen 7 7700, the three-thread native worker recognized a public LibriSpeech recording twice, in 3.69 and 3.39 seconds, with successful cancellation/restart and child teardown. The native 48 kHz OBS filter routed its final to a text source, preserved dry audio, dropped zero samples and recovered after invalid model selection. The picker also passes alongside Whisper, Parakeet and Nemotron. These tests use the actual pinned CPU runtime and models; not a mock ASR response. Use `tests/verify-stt-vibeasr-native.cpp` and `tests/verify-stt-vibeasr-obs.cpp` with trusted speech fixtures. A synthetic voice test misrecognized some words; JSON recognition mode is not exposed. These results do not establish broad multilingual accuracy, continuous live stream performance, speaker diarization, or a speedup over the installed Whisper backend.
