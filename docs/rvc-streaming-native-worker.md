# Native split ONNX RVC worker — 2026-12-04

**Qualification only; not registered or installed in OBS.** Builds a separate C++17 private Unix-socket worker, pinned to the four actual FP32 graphs documented in [the ONNX qualification](rvc-streaming-onnx-qualification.md). Existing RVC3 GGUF worker, filter, and build configuration are untouched. No Python or PyTorch dependency in native worker. FFTW3f, OpenSSL, ORT 1.23.2 CUDA and the existing CUDA12/cuDNN9 libraries are required. Only the known 40 kHz v2 F0 voice, speaker 0, 150 ms hop and 1.2 s context are supported. The runtime is explicit CUDA; initialization failures propagate, not silently switched to CPU. ORT shape/control partitions on CPU are allowed. The model hashes are a qualification pin, not a general trust policy for arbitrary user-supplied checkpoints.

## Parity evidence

`tests/verify-rvc-streaming-parity.py` compares the exported ONNX graphs on **explicit CPU ORT** with the original CPU PyTorch modules, identical actual speech and explicit latent noise, 100/120/200 frames. All 15 tests passed. ContentVec relative RMSE <=1.35e-6; RMVPE <=8.68e-7; encoder/flow <=3.99e-7; voiced/unvoiced decisions identical with mean voiced F0 error <0.000034 Hz; stochastic decoder averaged log-mel spectral correlation >=0.9999962. No exact sample parity claimed for stochastic decoder; this is not a subjective quality evaluation or proof of equivalence to the official real-time UI. Initial CUDA parity attempt importing PyTorch and ORT GPU in one process failed with cuDNN frontend initialization; mixed CUDA library versions are a plausible explanation, not isolated conclusively. CPU parity is explicit and the separate native CUDA path independently qualified. `checkpoint-parity.json`, `checkpoint-parity-cpu.log`, failed `checkpoint-parity.log` in the external model directory.

Native mel compared with Python/Librosa over actual speech for 480 ms and 1200 ms contexts: max absolute log-mel errors 2.3842e-6 and 1.2589e-4 (threshold 0.002). Native geometry RED missing implementation, GREEN pitch bin/decode/cache, decoder region, reflection and strict protocol unit tests. Existing native SOLA reused, slightly different normalization/fade endpoint and RNG from Python reference, so native output is not asserted sample-identical. All native tests build with -Wall -Wextra -Werror.

## Native protocol and safety

RVS1 magic 0x52565331, little-endian local host only, separate from RVC3. 20-byte request `{uint32 magic, sequence, command, frames; int32 semitones;}`, 16-byte reply `{uint32 magic, sequence, status, frames;}`. Sequence starts at one, exact increasing (no wrap); convert command=1 takes 2400 mono float32 samples at 16 kHz, emits 6000 mono samples at 40 kHz; reset command=2 requires zero frames and semitones and returns zero frames while retaining sessions. Pitch shift -24..24 semitones; no retrieval, RMS mix, alternate voice/speaker, median switch or host-rate resampling yet. Finite [-1,1] PCM, exact shape and finite tensor checks, output bounded. Verify four graph SHA256 before opening ORT sessions; 512 MiB per graph upper bound. Use trusted local asset directory (not hardened against concurrent file replacement). Inherited socket only, parent-death signal and private process, no listener. 4000 MiB startup/1024 MiB per-hop free-memory guard retained from legacy worker; point-in-time observation, not GPU reservation. First attempt refused startup correctly at ~3152 MiB free; other GPU work was left untouched. Successful repeat started with 5718 MiB observed free. Recovery is reset/restart at caller; not yet wired into OBS state/revision/cold admission. No full standard Sound suite run because production behavior is unchanged and this is an independent worker.

## Actual native CUDA results

| Run | Blocks | p50 socket round trip | p99 | max | Scheduled misses |
|---|---:|---:|---:|---:|---:|
| Native provider profile | 3 | 53.30 ms | 65.82 ms | 66.07 ms | not paced |
| Native paced 20 s | 133 | 51.57 ms | 62.61 ms | 63.84 ms | 0 |
| Native + actual Sight CUDA, 25 s | 167 | 51.40 ms | 63.08 ms | 65.97 ms | 0 |

All runs passed exact finite nonempty output and reset/resumed wet check. The paced probe also verifies malformed frame count rejection (exit 4). Profile showed zero CPU execution of the inspected heavy operator set and CUDA heavy-op counts 3275/3275/2750/2100 across ContentVec/RMVPE/encoder-flow/decoder; CPU shape/control partitions possible. Decoder ScatterND warning persists (no numerical/spectral problem observed in parity; not universally validated). Mixed run started 6026 MiB free; four actual Sight CUDA sessions, warp counts 2/3/1 with no CPU warps or denials, changed pixels and actual matte logged within scheduled audio interval. Peak total device memory 4031 MiB, not worker-specific. No audio-priority protection. These are worker round-trip deadlines, not real audio device or libobs output deadlines. The earlier 100 ms Python candidate missed headroom target, so native remains 150 ms. Audio quality listening and real host-latency remain open.

## Reproduce

From Sound root; use the same authorized model assets and prior qualified runtime. No downloads or install. `tests/build-rvc-streaming-worker.sh` explicitly compiles independent binaries; no production build target. The existing ORT 1.17.1 headers target the compatible C API exposed by the pinned 1.23.2 shared library, as in DAC44.

```sh
export RVC_ORT_INCLUDE="$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1/include"
d="$HOME/loam/.cache/dac44-onnx-c831ed0"
export RVC_ORT_LIBRARY="$d/cuda-runtime/libonnxruntime.so.1"
export RVC_BUILD_DIR=/tmp/rvc-streaming-native-build
export LD_LIBRARY_PATH="$d/cuda-runtime:$d/cuda-deps/nvidia/cudnn/lib"
tests/build-rvc-streaming-worker.sh
p="$HOME/loam/droplette-music/.venv/bin/python"
root='/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-qualification.ySTtwY'
speech="$HOME/loam/.cache/sound-rvc-native.oJtHXm/fixture.wav"
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=2 PYTHONDONTWRITEBYTECODE=1
"$p" tests/verify-rvc-streaming-mel.py --probe "$RVC_BUILD_DIR/mel" --speech "$speech"
"$p" tests/verify-rvc-streaming-native.py --worker "$RVC_BUILD_DIR/rvc-streaming-worker" --models "$root" --speech "$speech" --profile
"$p" tests/verify-rvc-streaming-native.py --worker "$RVC_BUILD_DIR/rvc-streaming-worker" --models "$root" --speech "$speech"
"$p" tests/verify-rvc-streaming-sight.py --workspace "$HOME/loam" --models "$root" --speech "$speech" --native-worker "$RVC_BUILD_DIR/rvc-streaming-worker" --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit"
```

Evidence: `native-profile.json`, per-graph `native-ort-*.json`, `native-paced.json` / `.wav`, `native-sight-mixed.log`, `rvc-streaming-sight.2tukz_8p/summary.json` and timestamped audio/video logs in external qualification directory. Native build logs `/tmp/rvc-stream-build-clean.log`; geometry red `/tmp/rvc-stream-geometry-red.log`. No model weights committed.

## Next gate

Native worker ready for an **explicit experimental** OBS adapter, not a silent replacement. Preserve legacy RVC source/voice settings, distinct protocol/backend selection and opt-in registration. Implement bounded stateful 44.1/48 kHz resampling with exact 150 ms hops (6615/7200 frames), host-rate output, clock-aligned delayed stereo dry, 60 ms model lookahead plus measured inference/resampler/queue margin, generation-safe reset, private child lifetime and cooperative cold-start admission. Measure actual end-to-end latency and wet output in isolated libobs, validate reset/recovery and unload, then rerun sustained real mixed load. No claim that 150 ms is end-to-end latency. Add model export/manifest flexibility only after broader compatibility and quality checks; current hash pins deliberately constrain candidate.

## OBS follow-up

[Experimental OBS adapter](rvc-streaming-obs.md) is now implemented and qualified on actual 44.1/48 kHz libobs with a 450 ms fixed dry delay; mixed-load repeat passed but an earlier run faulted before Sight launched. Still opt-in and not deployed.

## Current preparation workflow

See [streaming pitch alternatives and one-command checkpoint preparation](rvc-streaming-pitch.md) for the integrated local importer, explicit FCPE helper and latest qualification. Earlier measurements above remain historical evidence.
