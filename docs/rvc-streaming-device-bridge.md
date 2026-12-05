# Streaming RVC device-resident bridge — experimental

**Correctness candidate, not a performance promotion.** Separate explicit build with `RVC_DEVICE_BRIDGE`; default CMake worker does not define it. No change to the RVS1 socket ABI, host callback or configured delay. Existing host-transfer path remains the default. No CUDA Graph replay claimed. Inspired by persistent tensor binding research, implemented independently with local ORT/CUDA APIs.

## Mechanism

Persistent device allocations and Ort::Value views for ContentVec output, expanded phone features, full encoder latent and cropped decoder latent. Persistent per-session Ort::IoBinding objects with pre-bound outputs. Bind host audio and other CPU-generated inputs per call; synchronize inputs and outputs explicitly. Device kernels expand 59x768 features to 120x768, and crop 192x120 latent to 192x29. Both validate every element of the source (including cropped-out latent values); a scalar flag is copied to host before consuming the result. Decoder output explicitly bound to CPU; host readers check memory device type before dereferencing. Pitch, mel, random noise, SOLA and final sample-rate bridge unchanged. No silent fallback. CPU reference explicitly remains on host path.

Intermediate payloads avoided by design per hop: 181248 + 368640 + 92160 + 22272 = 664320 bytes (648.75 KiB, approximately 4.43 MB/s at 150 ms). This is geometry accounting, not a measured PCIe throughput saving. Two scalar validation reads remain, along with other host inputs, audio output and internal graph transfers. ORT encoder profile still reported 150 MemcpyFromHost and 1200 MemcpyToHost events over 25 calls, identical counts to historical host profile. Do not conflate intermediate boundary residency with eliminating internal graph copies.

## Actual results

- RED missing bridge header, GREEN actual CUDA kernel test: every expanded and cropped sample exact, NaN and infinity rejected (including outside retained crop), recovery of valid next block. Strict host/device C++ builds pass; CUDA 12.8 nvcc, sm_75 (RTX 2070 Super). Separate local build wrapper `tests/build-rvc-device-bridge.sh`, no downloads or installation.
- Actual Miku worker with diagnostic `SOUND_RVC_DEVICE_BRIDGE_VERIFY=1` runs additional ordinary ORT host-returned ContentVec/encoder calls for per-element comparisons; feature absolute difference below 1e-5, cropped latent below 1e-4 throughout warmup, three measured blocks and reset recovery. All four heavy operator groups executed on CUDA in inspected profile; no heavy CPU assignments. This checks intermediate parity, not exact stochastic final waveform identity. Diagnostic profile p99 82.44 ms (extra reference calls; not a speed benchmark).
- Ordinary device profile without comparisons passed three-block p99 56.11 ms, all four heavy operator groups on CUDA, reset wet.
- Same Miku package and speech, sequential paced 20-second actual socket tests:

| Path | Initial free VRAM | p50 | p99 | max | Processing misses | Scheduled misses | Strict result |
|---|---:|---:|---:|---:|---:|---:|---|
| Host | 6017 MiB | 49.15 ms | 60.92 ms | 63.65 ms | 0 | 0 | Pass |
| Device | 5506 MiB | 52.11 ms | 241.61 ms | 261.85 ms | 5 | 9 | FAIL |

Both returned 133 blocks, 798000 samples, finite nonempty output and passed reset and malformed frame rejection. Device run's max release lateness 444.68 ms; other workloads and free VRAM fluctuated. Cause of timing regression not established, no speedup demonstrated, do not lower timing gates. Subsequent preflights at 4834 and 4205 MiB skipped repeat and actual OBS test (qualification threshold 5000 MiB, runtime guard 4000 unchanged). No other workload interrupted.

Final change added host-memory assertion; final strict builds and device kernel test passed, standard build wrapper geometry/manifest/voice-rate tests passed, actual native CPU reference Miku 22 retained blocks/132000 samples, RMS 0.110001, peak 0.699915, pass. Final revision's GPU neural/OBS runs still pending. Full Sound suite not run. Concurrent DAC44 changes excluded. No install or push.

Evidence: /tmp/rvc-device-red.log, /tmp/rvc-device-bridge-build/{parity,host-paced,device-paced,device-profile,final-build}.log, /tmp/rvc-device-standard-check.log. Native JSON/WAV and ORT profiles under the existing Miku package, labels device-parity and bridge-host/device. Internal encoder copy counts from historical 22:22 and new 23:24 profile.

## Reproduce

```sh
d="$HOME/loam/.cache/dac44-onnx-c831ed0"
export RVC_ORT_INCLUDE="$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1/include"
export RVC_ORT_LIBRARY="$d/cuda-runtime/libonnxruntime.so.1"
export RVC_BUILD_DIR=/tmp/rvc-device-bridge-build
export RVC_CUDA_ROOT=/usr/local/cuda-12.8 RVC_CUDA_ARCH=sm_75
export LD_LIBRARY_PATH="$d/cuda-runtime:$d/cuda-deps/nvidia/cudnn/lib:$RVC_CUDA_ROOT/lib64"
tests/build-rvc-device-bridge.sh
"$RVC_BUILD_DIR/bridge-test"
p="$HOME/loam/droplette-music/.venv/bin/python"
models="$HOME/loam/.cache/rvc-streaming-voices/miku-v3-40k"
speech="$HOME/loam/.cache/sound-rvc-native.oJtHXm/fixture.wav"
# Run only with sufficient GPU headroom; unique labels preserve evidence.
"$p" tests/verify-rvc-streaming-native.py --worker "$RVC_BUILD_DIR/rvc-host-worker" --models "$models" --speech "$speech" --seconds 20 --label host-new
"$p" tests/verify-rvc-streaming-native.py --worker "$RVC_BUILD_DIR/rvc-device-worker" --models "$models" --speech "$speech" --seconds 20 --label device-new
```

Next: controlled alternating host/device tests and full stage timing, inspect encoder CPU shape partitions, investigate synchronization overhead and contention separately, then real OBS/mixed workload before considering promotion. Persistent bindings do not imply CUDA graph capture eligibility.

## Fixed encoder follow-up

[Static encoder specialization](rvc-streaming-static-encoder.md) eliminates profiled internal encoder shape/control transfers without changing the native worker or enabling this bridge. Actual paced Miku and isolated OBS across three model rates passed. Combined bridge plus static graph still unqualified.

## Mixed static encoder follow-up

Combined the opt-in device bridge with the [fixed-context encoder](rvc-streaming-static-encoder.md#mixed-sightsound-comparison--follow-up). Actual 25-second Sight/OBS overlap passed 167 hops, zero retries and faults, peak whole-device 3762 MiB, sampled last-hop median 49.1 ms. Both ordinary static-host comparison runs also passed (47.8/48.9 ms sampled medians), so no latency advantage established for the bridge. Earlier dynamic-bridge timing failure remains recorded. No default promotion.
