# Magenta RealTime 3 (`audio.cpp` contract)

Contract, catalog metadata, and option validation for
[`audio-cpp/Magenta-RealTime-3-GGUF`](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF)
live in `src/framework/magenta_realtime_3.hpp`.

Verified against `/home/myrqyry/loam/audio.cpp` commit `3f469993`
(`docs/models/magenta_realtime_3.md` and `model_specs/magenta_realtime_3.json`,
including PR #1620 and PR #1622).

## Packages

| ID | File | Precision | Approx size | Default |
|---|---|---|---:|---|
| `magenta_realtime_3_base_f16` | `magenta-rt3-base-f16.gguf` | `f16` | 5.72 GB | yes |
| `magenta_realtime_3_base_q8_0` | `magenta-rt3-base-q8_0.gguf` | `q8_0` | 3.59 GB | no |

## Runtime & thread boundaries

- Family: `magenta_realtime_3`, task: `gen`, modes: `offline` and `streaming`.
- Output: 48 kHz stereo in 40 ms frames (1920 samples/frame); mono or stereo
  input with stateful SOXR resampling for non-48 kHz rates.
- Request option `duration_sec` is only valid for masked-input generation and
  is rejected/omitted whenever audio input is supplied.
- Session option: `magenta_realtime_3.weight_type` (`native`, `f32`, `f16`,
  `bf16`, `q8_0`, `q4_k`).
- `src/framework/magenta_realtime_3.hpp` is a pure control/worker header; do
  not perform model loading, resampling, or inference on OBS audio callbacks.

## Attribution & licensing

- Weights: **CC-BY-4.0** (see the upstream
  [MODEL-MRT3.md](https://github.com/magenta/magenta-realtime/blob/main/MODEL-MRT3.md)).
- Upstream code: **Apache-2.0**.
- Retain attribution and upstream usage terms when redistributing converted
  weights. No model weights or SHA-256 download pins are committed here until
  a local qualified copy is verified.

## Verification

```bash
c++ -std=c++17 -O2 -Wall -Wextra -Isrc tests/verify-magenta-realtime-3.cpp -o /tmp/verify-mrt3 && /tmp/verify-mrt3
```

## Isolated worker (`sound-mrt3-native`)

`src/magenta-rt3-worker.cpp` wraps `audio.cpp`'s C ABI (`audiocpp.h`) in a
dedicated process over a private `AF_UNIX` socket (`LLMRT301`), mirroring
`src/stem-native-worker.cpp` so model loading, inference, and resampling stay
outside OBS audio callbacks.

Enable it at configure time with `-DSOUND_MRT3_NATIVE_RUNTIME_DIR=<path>`
(either a staged runtime directory or an `audio.cpp` build directory containing
`audiocpp.h`/`include/audiocpp.h` and `libaudiocpp.so`). When unset, default
builds are unaffected.

Smoke-test linkage and registry registration without model weights:

```bash
./sound-mrt3-native --check-only --backend cuda --mode streaming --weight-type native --target-role masked
```

## Developer build and qualification

The source and worker are Linux-only candidates, not part of the standard
OBS package. Supply a local `audio.cpp` runtime containing the matching
header and shared library; an ordinary `audio.cpp` build directory with its
source tree still present also works. The runtime is not fetched, copied,
or redistributed by this build. Keep it at the configured location for the
installed helper to resolve its shared library.

```bash
cmake -S . -B build-music -DSOUND_EFFECTS=magenta_rt3 -DSOUND_EXPERIMENTAL=ON \
  -DSOUND_MRT3_NATIVE_RUNTIME_DIR=/path/to/audio.cpp/build -DBUILD_TESTING=ON
cmake --build build-music --target live-latent-lab-sound sound-mrt3-native verify-magenta-realtime-3
ctest --test-dir build-music --output-on-failure -R 'sound-(mrt3|magenta-realtime-3)'
```

The contract fixture exercises metadata and option validation, and the worker
check exercises the linked runtime registry without loading model weights.
Neither establishes inference quality, real-time throughput, or correct OBS
playback. Use a compatible local model for those separate qualification tests.
