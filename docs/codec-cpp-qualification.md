# codec.cpp isolated native qualification (2026-11-29)

Upstream: https://github.com/mybigday/codec.cpp, inspected main c82abc2498bd5931289e6719548310032887c647; actual binaries are the v0.1.0 release, published 2026-11-24, not a build of main. MIT runtime; model licenses separate. No OBS module or installed service changes. Native binaries run outside OBS to avoid GGML symbol/ABI conflicts with existing Sound runtimes.

## Artifacts and reproduction

Local cache: ~/loam/.cache/codec-cpp-v010-qualification (334 MiB including archives, models and logs). Verified release archive SHA256:
- codec-v0.1.0-bin-linux-x64-cpu.tar.gz: c633855f06400c396fde0b1550d326209efa79355b5423342f61c99c82140232
- codec-v0.1.0-bin-linux-x64-vulkan.tar.gz: 39f14df2aea28eae9ea7f1d1c1abfe06fd7a89225a6c47be51a895ba7f9ddafc

Extract each archive into the corresponding cpu/ or vulkan/ subdirectory. Place the following files in models/:
- BricksDisplay/Soprano-1.1-80M-GGUF revision d4f2e3747c5b2b1d303b7e9752555b5b8ee69d02: Soprano-1.1-80M.Q8_0.gguf, codec-Q8_0.gguf (117,617,824 bytes total), Apache-2.0 model card.
- BricksDisplay/codec.cpp-gguf revision 935562cdf3f64fcf551c9ebecac34f35030cef64: ibm-research--DAC.speech-Q4_K_M.gguf (50,022,144 bytes), CDLA-Permissive-2.0 per model card.

The test pins sizes and observed SHA256 model hashes. No binaries or weights are committed. Download only from the pinned revisions. Reproduce the speech and optional roundtrip test:

    root="$HOME/loam/.cache/codec-cpp-v010-qualification"
    "$root/cpu/codec-v0.1.0-bin-linux-x64-cpu/bin/tts-cli" synthesize --backbone "$root/models/Soprano-1.1-80M.Q8_0.gguf" --model "$root/models/codec-Q8_0.gguf" --text "The birch canoe slid on the smooth planks." --output "$root/cpu.wav" --seed 42 --n-threads 4 --max-frames 512
    ffmpeg -i "$root/cpu.wav" -ar 24000 -ac 1 "$root/dac-input.wav"
    python3 tests/verify-codec-cpp.py "$root" --backend both --dac-input "$root/dac-input.wav"

The test runs a temporary loopback-only authenticated server, rejects unauthenticated voice-list access, validates bounded PCM WAV and distinct text output, and tears down its child. Vulkan mode deliberately expects device zero to be the locally qualified NVIDIA RTX 2070 SUPER (other adapters are not qualified by this test). The server has no builtin named voices for Soprano, so omit voice, rather than sending "default". It emits 24 kHz mono PCM with UINT32_MAX streaming RIFF/data lengths; the test reconstructs a finite header from a bounded completed body. CLI emits 32 kHz mono. A production adapter must handle streaming status, size, cancellation and truncation explicitly; HTTP success and non-silence alone do not prove content accuracy.

## Actual results

Ryzen 7 7700, four CPU threads; NVIDIA RTX 2070 SUPER via Vulkan, no other GPU exposed to final probe. Text output 2.304 seconds. Initial fresh CLI CPU 0.22 s / Vulkan 4.32 s; the latter includes cold shader/pipeline work. First resident Vulkan speech request initially 4.255 s, after driver cache warmup 0.106 s. Five warm resident requests: CPU median 0.170 / 0.173 s across two runs; Vulkan median 0.083 / 0.079 s. Fixed seed stable within each backend, not bit-identical across backends. No objective quality or intelligibility test.

DAC full encode/decode of the same 2.304 s resampled Soprano speech produced 172 frames, two codebooks, 344 tokens, 2.293 s 24 kHz reconstructed PCM. Final warm medians over three iterations: CPU 1949.1 ms, Vulkan 122.5 ms (15.9x speedup, 18.8x input duration divided by compute time). Earlier fresh Vulkan first encode+decode 11232.8 ms; final prewarmed first 150.0 ms. Do not confuse warmed driver/cache state with a fresh machine. Output finite/non-silent, similar duration and RMS; no perceptual similarity claim. CLI operates on whole clips, not continuous low-latency blocks. No audio callback or OBS contention test.

Final combined run CODEC_CPP_PASS=1. Logs: local cache cpu.log, vulkan.log, dac-{cpu,vulkan}.log, resident/{results,dac-results}.json and /tmp/codec-cpp-combined-test.log. Test-only code, existing full Sound suite not run because no production behavior changed.

## Next production seam

Use the existing private resident-worker/lease pattern, not direct linking of another GGML into libobs. Add Soprano as an explicitly selected local backend with default (unnamed) voice, normalized English input and separate CPU/Vulkan choice; no silent fallback. Reuse bounded playback and cancellation. For creative DAC effects, first qualify chunk overlap/continuity, real latency, bounded queues, token and latent operations, unload/restart and simultaneous Sound/Sight/HyperShader GPU load. Tiny speech model results are not evidence of larger model speed. No backend enabled or installed by this checkpoint.
