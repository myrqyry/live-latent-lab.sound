# ACE Music V1 Flash (`audio.cpp` contract)

Contract, catalog metadata, and option validation for
[`audio-cpp/ACE-Music-V1-Flash-GGUF`](https://huggingface.co/audio-cpp/ACE-Music-V1-Flash-GGUF)
live in `src/framework/ace_music_v1_flash.hpp`.

Verified against `/home/myrqyry/loam/audio.cpp` commit `3f469993`
(`docs/models/ace_music.md`, `model_specs/ace_music.json`, and
`docs/model_licenses.md`).

## Packages

| ID | File | Precision | Approx size | Default |
|---|---|---|---:|---|
| `ace_music_v1_flash_q8_0` | `ace-music-v1-flash-q8_0.gguf` | `q8_0` | 6.77 GB | yes |
| `ace_music_v1_flash_q4_0` | `ace-music-v1-flash-q4_0.gguf` | `q4_0` | 4.89 GB | no |
| `ace_music_v1_flash_f16` | `ace-music-v1-flash-f16.gguf` | `f16` | 10.30 GB | no |

## Runtime & thread boundaries

- Family: `ace_music`, task: `gen`, modes: `offline` and `streaming`.
- Output: 48 kHz stereo (40 ms music frames, `1920` samples/frame).
- Session tuning: `ace_music.mem_saver` (`off`, `balanced`, `aggressive`),
  `ace_music.vae_tile_frames` (`33`–`128`, capped at `64` by `mem_saver`),
  `ace_music.perf_mode` (`off`, `cuda_perf`), `stage_release`,
  `pipeline_overlap`, per-component weight types, `exec_plan`, and optional LoRA.
- `src/ace-music-worker.cpp` isolates model loading, inference, and socket IO
  over a private `AF_UNIX` socket (`LLACEM01`). Enable at configure time with
  `-DSOUND_ACE_MUSIC_NATIVE_RUNTIME_DIR=<path>`.

## Attribution & licensing

- Weights: [ACE Music v1 Flash Community License Agreement](https://huggingface.co/ACE-Music/ACE-Music-V1-Flash/blob/main/LICENSE)
  (conditional; visible ACE Music attribution required; revenue and
  music-generation-service conditions apply).
- Packaged `py3langid` classifier: **BSD-3-Clause**.
- Upstream code: **Apache-2.0**.
- No model weights or SHA-256 download pins are committed here until a local
  qualified copy is verified.

## Verification

```bash
c++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tests/verify-ace-music-v1-flash.cpp -o /tmp/verify-ace && /tmp/verify-ace
./sound-ace-music-native --check-only --backend cuda --mode offline --mem-saver balanced --perf-mode cuda_perf
```

## Developer build and qualification

The source and worker are Linux-only candidates, not part of the standard
OBS package. Supply a local `audio.cpp` runtime containing the matching
header and shared library; an ordinary `audio.cpp` build directory with its
source tree still present also works. The runtime is not fetched, copied,
or redistributed by this build. Keep it at the configured location for the
installed helper to resolve its shared library.

```bash
cmake -S . -B build-music -DSOUND_EFFECTS=ace_music -DSOUND_EXPERIMENTAL=ON \
  -DSOUND_ACE_MUSIC_NATIVE_RUNTIME_DIR=/path/to/audio.cpp/build -DBUILD_TESTING=ON
cmake --build build-music --target live-latent-lab-sound sound-ace-music-native verify-ace-music-v1-flash
ctest --test-dir build-music --output-on-failure -R 'sound-(ace-music)'
```

The contract fixture exercises metadata and option validation, and the worker
check exercises the linked runtime registry without loading model weights.
Neither establishes inference quality, real-time throughput, or correct OBS
playback. Use a compatible local model for those separate qualification tests.
