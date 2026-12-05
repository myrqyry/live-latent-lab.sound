# Streaming RVC, DAC44 and dual-XL Sight — 2026-12-05

Three isolated libobs processes on Linux Mint/RTX 2070 SUPER, actual
native CUDA helpers and actual Sight matte/flow/warp execution. This is
concurrent workload qualification, not a single OBS process, a desktop
GL benchmark, audio chaining or a full plugin regression. The current
RVC adapter was built in a separate narrow build; the previous qualified
DAC44 binaries were held fixed. Sight's current build was held fixed.
No installed files, production defaults, model packages or other
agents' builds were changed.

## Reusable qualification

Optional SOUND_RVC_STREAM_HOP_TRACE=1 records up to 1024 completed
processing hops in worker-owned memory, including lifetime hop ID,
steady-clock finish timestamp and whole-hop processing duration.
This includes bridge conversion, IPC, inference and wet enqueue,
not an isolated GPU or wire latency measurement. No allocations or
logging in record(), no audio callback changes, flush on worker
retirement, explicit overflow count. Allocation failure leaves the
optional trace absent, which fails qualification. Existing default,
150 ms block cadence, 450 ms delay, 300 ms live exchange deadline
and recovery policy remain unchanged. The existing stress probe adds
exact begin/end lifetime hop IDs.

The existing contention runner accepts explicit RVC probe, module,
worker, model and fixture paths plus a bounded duration. It warms
Sight to its motion gate, starts RVC and requires actual continuous
wet readiness, starts DAC44, then releases the motion gate. All
processes share the private init lease. The triple path guards at
least 5500 MiB initially free; this is a local test admission threshold,
not a minimum hardware recommendation. No external process is stopped.
Complete RVC traces must cover the motion interval with ordered
contiguous hops, no missing or dropped records; the ordinary DAC44
transport/child joins and Sight motion/output/survivor checks remain
required. The final harness also validates both retired Sight motion
traces, intersects their union with DAC44 IPC intervals and RVC host
processing intervals and requires actual three-way overlap. RVC start
is reconstructed from its measured duration and finish timestamp
(printed duration rounded to 1 ns); these are **host intervals**, not
CUDA kernel overlap. Per-helper VRAM is sampled using exact worker
executable identity and owned process group, a single observed PID
and adequate coverage. DAC44 uses its existing trace PID. Samples
are not allocator high-water marks.

## Results

All runs used resident XL canvas, short-gap scratch reuse and bounded
busy-lease retry in Sight; DAC44 used crop, partial encoder and compact
arena. No audio-priority lease or adaptive cadence was enabled.
Each run used 20 seconds of dual-source motion, 26 seconds DAC44
audio (277 hops), and either 45 or 40 seconds RVC stress. The first
trial qualified the initial complete RVC trace, before adding exact
three-way interval intersection and RVC PID memory sampling. The
following two runs compared fixed session shapes, identical Miku voice
encoder/decoder and ContentVec graphs, with different pitch graphs.

| Trial | RVC worker | DAC44 motion p50/p95/p99/max ms | RVC motion p50/p95/p99/max ms | RVC stress hops | Sight CUDA warps A/B | Global sampled baseline/peak MiB |
| --- | --- | --- | --- | ---: | --- | --- |
| o2aaotad | Standard RMVPE | 28.190 / 46.044 / 49.103 / 49.912 | 65.570 / 84.780 / 87.546 / 133.012 | 300 | 67/125 | 1648/4802 |
| jwdzfc70 | Fixed RMVPE | 26.505 / 46.005 / 49.416 / 51.993 | 61.721 / 81.423 / 84.030 / 88.433 | 266 | 70/120 | 1752/4802 |
| 1nr_2wll | Fixed FCPE | 24.847 / 39.630 / 44.404 / 47.891 | 38.209 / 60.934 / 65.288 / 66.789 | 267 | 70/116 | 1650/4402 |

| Fixed worker | RVC helper sampled VRAM MiB | DAC44 helper sampled VRAM MiB | Three-way host overlap ms | RVC hops intersecting three-way overlap |
| --- | ---: | ---: | ---: | ---: |
| RMVPE | 1362 | 920 | 476.312 | 21 |
| FCPE | 962 | 920 | 61.379 | 5 |

All three overall passes, 831 DAC44 and 833 RVC stress hops,
568 completed CUDA motion warps, no natural audio transport or
pipeline faults, retries or CPU warp fallbacks. Dry-marker alignment
and wet continuity checks passed. RVC callback probes observed
5200/4700/4700 calls, p99 20.398/16.130/16.440 us; max
1341.289/52.388/58.279 us; zero observed allocations, frees,
locks, waits or >10 ms callbacks. This is bounded observed
qualification, not proof of universal real-time behavior.

The matched fixed-shape FCPE observation reduced RVC median by
38.1% and resident helper VRAM by 400 MiB (29.4%). It also had
a lower observed DAC44 tail. This is only one sequential trial per
pitch helper; external GPU load, motion scheduling and actual work
intervals differ. Neither latency causality nor broader reliability
is established. The prior pitch qualification documents the
differences in FCPE/RMVPE voicing and pitch; **not exact audio parity**.
Standard RMVPE remains default. No listening, singing corpus or
lower-memory GPU qualification here. No full suite (this narrow
RVC build registers no CTests); four RVC trace/parser tests, four
DAC44 child trace tests, native RVC host/recovery and bounded trace
contract tests, strict pitch comparison build/adapter test passed.

## Reproduce

From the Sound repository, use explicit trusted local paths:

```sh
d="$HOME/loam/.cache/dac44-onnx-c831ed0"
s="$HOME/loam/live-latent-lab-sight"
export RVC_ORT_INCLUDE="$s/external/onnxruntime-linux-x64-1.17.1/include"
export RVC_ORT_LIBRARY="$d/cuda-runtime/libonnxruntime.so.1"
# Choose separate Unix build directories.
cmake -S . -B "$rvc_build" -G Ninja -DSOUND_EXPERIMENTAL=ON \
  '-DSOUND_EFFECTS=rvc;rvc_streaming' -DCMAKE_BUILD_TYPE=Release \
  -DSOUND_RVC_STREAMING_ORT_INCLUDE="$RVC_ORT_INCLUDE" \
  -DSOUND_RVC_STREAMING_ORT_LIBRARY="$RVC_ORT_LIBRARY" \
  -DSOUND_RVC_STREAMING_RUNTIME_PATH="$d/cuda-runtime:$d/cuda-deps/nvidia/cudnn/lib"
cmake --build "$rvc_build" --target live-latent-lab-sound sound-rvc-streaming-native -j2
g++ -std=c++17 -O2 -pthread -DSOUND_RT_PROBE -rdynamic \
  -I/usr/local/include/obs tests/verify-rvc-streaming-obs.cpp \
  -lobs -ldl -o "$rvc_build/rvc-probe"
export RVC_BUILD_DIR="$rvc_build/pitch-comparison"
tests/build-rvc-fcpe-worker.sh
# dac_probe and dac_model_root must point to the qualified DAC44
# stress probe and prepared crop/partial package. Use matching helper/voice.
SIGHT_LONGPIPE_KEEP_WARP_ON_GAP=1 SIGHT_LONGPIPE_WARP_LEASE_RETRY=1 \
python3 tests/verify-sight-sound-contention.py --workspace "$HOME/loam" \
  --dac-probe "$dac_probe" --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" \
  --phase mixed --resident-canvas on --motion-seconds 20 --audio-seconds 26 \
  --dac-decoder crop --dac-encoder partial --dac-arena compact --dac-model-root "$dac_model_root" \
  --rvc-probe "$rvc_build/rvc-probe" --rvc-module "$rvc_build/live-latent-lab-sound.so" \
  --rvc-worker "$RVC_BUILD_DIR/rvc-fcpe-worker" \
  --rvc-model "$HOME/loam/.cache/rvc-streaming-voices/miku-static120-fcpe" \
  --rvc-fixture "$HOME/loam/.cache/sound-rvc-native.oJtHXm/fixture-48000.raw" \
  --rvc-seconds 40 --evidence-dir "$evidence"
```

Repeat with rvc-rmvpe-worker and miku-static120. For the standard
helper use the narrow build's sound-rvc-streaming-native and matching
RMVPE package. The runner requires explicit DAC decoder mode and
motion duration; RVC duration must be at least motion+12 seconds
and <=60 seconds. Current gate bounds may fail if warmup is slow;
failed runs are not successful qualification. Evidence on Windows:
AI-Storage/benchmarks/lll-triple-20261205, including all logs,
retired worker traces, joined timing, sampled memory and SHA256
receipts. No installation or push.


## Same-source audio chaining follow-up

See [native DAC44/RVC chain qualification](dac44-rvc-native-chain.md)
for the fresh combined Sound module, both actual filter orders, exact
930 ms combined dry delay and complete overlapping native worker traces.
Sight was not included in this same-process audio chain test.
