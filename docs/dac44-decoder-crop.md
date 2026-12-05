# DAC44 live decoder receptive-field specialization (research)

2026-12-04. Real decoder from the existing split-v1 package, upstream
revision c831ed0363c5e97ab0026399fe0ecb01f7a392bd. No live filter,
helper protocol, model manifest, installed package or default changed.

## Geometry

The live decoder processes 36 latent frames (18,432 model PCM samples),
advances 8 frames per hop, uses 12 frames of context on each side and
retains 4 frames for overlap blending. The existing rational resampler
consumes the 8-frame output and 4-frame saved tail plus its 32-tap
support. A conservative half-open output interval is [6128,12304),
6,176 samples. The test checks the support bounds for all 147 distinct
rational host clock phases. The original full latent input is preserved.

The actual graph has 26 Conv, 4 ConvTranspose, 29 Sin, 29 Pow, 58 Mul,
41 Add and one Tanh. Upsampling strides 8,8,4,2 yield 512 samples per
latent frame. Each of four residual blocks has kernel-7 convolutions
with dilation 1,3,9, plus pointwise operations and residual branches.
No temporal normalization, attention, or other nonlocal operation was
observed in this graph.

For desired output interval [a,b), stride s, left pad p, effective
kernel extent e=d*(k-1), backward dependencies are:
- Conv: [a*s-p,(b-1)*s-p+e+1).
- ConvTranspose: [ceil((a+p-e)/s),floor((b-1+p)/s)+1).
- Pointwise: unchanged temporal range. Union at shared producers,
  clip dependencies to the original tensor domain.

The final requested samples depend on latent frames [2,34) (32 of 36).
Simply shortening the latent sequence has limited potential; moreover,
recreating padding at intermediate boundaries without tracking global
coordinates can change the answer. The specialization instead propagates
the required region through the DAG, slices each consumer input, adjusts
ordinary convolution padding and computes transposed convolution without
local padding followed by a coordinate-aligned slice. Residual branches
are aligned to the same original coordinates. It rejects unsupported
operators and temporal broadcast constants. This is a research generator
for this restricted family, not a general-purpose ONNX optimizer.

An analytical convolution MAC estimate (kernel weight elements times
output length for Conv, times input length for ConvTranspose, group 1
in this graph) changes from 28,946,792,448 to 11,373,499,392,
approximately 60.7% lower. This counts nominal convolution work, not
actual issued instructions, memory operations or elapsed GPU time.

## Native real-model qualification

RTX 2070 SUPER, same local ORT 1.23.2 CUDA runtime and provider settings
as the current worker (four intra-op threads, extended optimization,
HEURISTIC convolution search, TF32 disabled, 2 GiB arena limit).
16 live windows built with the actual LiveWindow, Codec and LiveEdit
from the existing speech48.f32 fixture. First eight ordinary quality-9
windows, next eight quality-2.5 freeze/morph windows (50%, then 100%).
Each decoder warmed on four windows, four alternating-order rounds
over all 16, 64 timed calls per decoder per trial. Timed native
synchronous decoder Run and output copy/validation only; excludes
encoder, RVQ, host audio pipeline and OBS. Exact capture sequence
replayed through two independent actual LiveWindow renderers,
including clipping, resampling and crossfade. Cropped values placed at
their original coordinates in a zero-filled original-size buffer for
the research renderer; omitted values are outside its proved support.

| Run | Full median/p95/max ms | Crop median/p95/max ms |
| --- | --- | --- |
| First | 31.352 / 33.103 / 33.904 | 9.180 / 10.825 / 11.326 |
| Repeat | 32.287 / 35.696 / 36.797 | 10.062 / 11.573 / 11.934 |

Both runs passed the research numeric gate (absolute maximum error
below 1e-4). Both report identical error metrics:
- Raw retained sample max difference 4.73111868e-7; 381760 unequal
  scalar comparisons across repeated executions.
- Rendered max difference 4.73111868e-7, RMS difference 5.5874289e-8,
  signal-to-error ratio 119.504 dB, 285324 rendered samples per run
  (repeated fixture, not that many independent observations).

The graph is mathematically equivalent over its retained receptive
field but NOT bitwise identical on the tested CUDA runtime. The observed
differences are consistent with changed floating-point execution geometry;
the exact source of rounding variation was not separately traced.
No subjective listening test, broad audio corpus, stress/fault run with
the cropped graph, or end-to-end live latency result yet. Do not replace
the installed decoder or claim exact numerical parity. The 3.21-3.42x
measured decoder improvement is substantially larger than the prior
1.53x theoretical target, but whole-worker timing and deadline reliability
still require actual integration qualification.

Adjacent shifted windows matched exactly in 279552 of 430080 overlapping
latent scalar comparisons (~65.0%) across the mixed edit sequence.
This includes edit transitions and frozen latents, is not a percentage
of fully reusable frames, and is not a representative corpus estimate.
Unconditional activation reuse is invalid; a later cache must validate
actual dependencies and handle changed encoder codes and edit revisions.
Spatial/temporal graph cropping avoids that cache-coherence problem.

## Reproduction and evidence

The candidate and per-node interval report are kept off the Linux
system disk, on the Windows drive:
`/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-decoder-crop-20261204/`.
Includes generated ONNX, two passing native logs, original runtime-load
failure log (missing cuDNN library path, fixed below), and SHA256
receipts for source, derived model, fixture, and native binary.

From Sound repo:

```sh
r="$HOME/loam/.cache/dac44-onnx-c831ed0"
p=/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-decoder-crop-20261204
py="$HOME/loam/comfyui/.venv/bin/python"
"$py" tests/test_dac44_decoder_crop.py
"$py" tests/dac44_decoder_crop.py "$r/split-v1/latent_decoder.onnx" "$p/latent-decoder-crop.onnx"
g++ -std=c++20 -O3 -DNDEBUG -Isrc \
  -I"$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1/include" \
  tests/benchmark-dac44-decoder-crop.cpp "$r/cuda-runtime/libonnxruntime.so.1" \
  -Wl,-rpath,"$r/cuda-runtime" -o /tmp/benchmark-dac44-decoder-crop
export LD_LIBRARY_PATH="$r/cuda-deps/nvidia/cudnn/lib:$r/cuda-runtime:/usr/local/cuda-12.9/lib64"
# Check at least 4096 MiB free first; do not evict unrelated workloads.
nvidia-smi --query-gpu=memory.free --format=csv,noheader
/tmp/benchmark-dac44-decoder-crop "$r" "$p/latent-decoder-crop.onnx" "$r/speech48.f32"
```

Four Python tests passed: interior and boundary ConvTranspose crops,
residual branch alignment, all rational resampler phases, rejection
of a nonlocal operator. Test first failed on missing implementation.
Two actual native CUDA runs passed. Original model hashes unchanged.
Next: broader audio/edit qualification, then explicit derived-model
manifest and opt-in live worker integration with default full decoder
and unchanged timing/fallback policy. Do not silently weaken parity
requirements.

## Opt-in live worker integration

2026-12-04 follow-up. The same qualified candidate is now supported by
the actual isolated native worker. Full decoder remains the default.
Only the literal environment flag `SOUND_DAC44_LIVE_CROP=1` selects
the experimental live-only decoder. No OBS callback, 480 ms delay,
85 ms live transport deadline, wire structure, edit order, clipping,
worker scheduling, or failure/recovery policy changed.

The separate package is `split-v1/live-crop-v1/{manifest.txt,decoder.onnx}`.
Preparation verifies the pinned full split decoder hash and the pinned
crop hash, copies the candidate into a new directory and refuses an
existing package. Runtime verifies the exact manifest bytes, candidate
length and SHA256 before creating the ORT session from the verified
bytes. Only the candidate decoder is independently verified at runtime;
the encoder and RVQ retain the original prepared-package contract.
The cropped session is loaded instead of the full decoder, not in
addition to it. The ordinary/offline decode method rejects a cropped
session; only the fixed 36-frame live entry point can use it.
The live result retains the existing full-window wire size; the 6176
samples are placed at their proved coordinates and unused locations
zero-filled. A missing/invalid explicitly selected crop fails startup
rather than silently substituting the full decoder. Existing error/dry
fallback applies; unset the opt-in to use the original decoder.

The actual tested candidate is not bitwise identical to the original.
Five additional deterministic fixtures (silence, impulses, harmonic
tones, uniform noise and chirp) passed the existing numeric gate
through the native CUDA decoder and actual LiveWindow rendering,
including the original quality and edit sequence. Full-decoder
medians 31.56–34.34 ms, cropped 9.17–10.03 ms; maximum rendered
absolute error over these fixtures 5.96046448e-6 (noise), maximum
raw retained error 7.92741776e-6. Lowest signal-to-error ratio was
83.49 dB on silence (ratio depends on reference energy), and
110.11 dB among nonsilent synthetic fixtures. No subjective listening
test or diverse recorded music/speech corpus.

The actual helper socket test compared 12 requests (speech, silence,
sine, noise, quality 9/2.5/1, freeze length/amount changes). Both modes
retained exact reply geometry; max retained sample error 3.6098063e-6.
Missing manifest, incorrect file length, and same-length incorrect
digest were rejected. The package preparation tool passed copy/hash
and existing-package rejection tests. The crop contract test and all
six other configured DAC44 CTests passed.

### Live OBS stress comparison

Same rebuilt helper, actual codec_dac44 OBS module and probe, RTX 2070
SUPER, software OpenGL, ordinary quality-9 audio, alternating full/crop/
crop/full, 16 seconds each. The isolated model root linked to the
original prepared models and the exact candidate on the Windows drive;
no original model files modified. Four runs passed all 768000 frames
and 169 completed live hops each, no natural transport or queue faults,
complete zero-drop parent and child traces. No concurrent Sight test in
this checkpoint. Nearest-rank pooled distributions, 338 hops per mode:

| Measurement | Full p50 / p95 / p99 / max ms | Crop p50 / p95 / p99 / max ms |
| --- | --- | --- |
| Total live hop processing | 49.356 / 53.693 / 55.250 / 56.851 | 27.364 / 30.367 / 35.702 / 45.674 |
| Child compute | 48.736 / 52.984 / 54.715 / 56.211 | 26.664 / 29.662 / 34.950 / 44.925 |
| Decoder | 31.884 / 35.281 / 36.730 / 40.476 | 9.710 / 11.149 / 12.694 / 15.224 |

Median full hop reduction 44.56%; median decoder speedup 3.28x.
The whole-hop interval is worker processing time, not end-to-end
audio delay. External GPU load was not controlled. No natural failures
in either mode, hence no demonstrated failure-rate improvement.

Separate crop-enabled actual OBS fault injections passed sample-aligned
dry fallback: stopped isolated helper caused reply-header deadline
85.549 ms; terminated isolated helper caused peer_closed/request_header
0.004 ms. Neither changes the existing recovery semantics; no spontaneous
defect was reproduced.

Evidence is in the Windows benchmark directory listed above:
broad-*.log, synthetic fixture PCM, live-wire.log, obs-mode-* folders
with binary child traces and full hop logs, live-summary.json,
crop-fault-*.log, live-sha256.txt, and live-stage-path.txt (temporary
local test root). Model package preparation is explicit:

```sh
# A separately prepared model root; do not replace the original graph.
python3 tools/prepare-dac44-live-crop.py "$model_root" "$candidate"
# With the rebuilt helper and this model root configured in the filter:
SOUND_DAC44_LIVE_CROP=1 obs
```

No production install, push, default change, full plugin suite,
concurrent Sight qualification or longer soak performed. Next:
qualify the cropped worker under the prior mixed Sight/Sound
workload and compare latency tails with the full worker before
considering a default change.

### Mixed XL Sight / DAC44 qualification (2026-12-04)

The runner now explicitly selects full or crop, supplies a separately
prepared model root, and verifies a mode-tagged child trace filename
created only after the selected Codec session loads. Binary trace
layout and wire protocol are unchanged. Complete parent/child
transport joins and motion-window coverage are required; any recorded
audio fault fails the comparison. Startup failure is detected promptly
when a probe exits, with failure JSON and available trace preserved.

Actual dual XL OBS motion, four CUDA ONNX sessions, software OpenGL,
20 seconds of alternating image motion and 26 seconds of audio.
Resident canvas off, warp CUDA enabled, no adaptive cadence or
audio priority. The first full trial (xqioh9vs) failed the existing
75-ms warm processing check while a separate RVC CUDA qualification
was active. It never entered the motion interval. Its raw logs are
retained, but its child trace was not retained by the old cleanup.
No cause is established. After the unrelated workload retired,
the remaining crop/crop/full trials passed, and an additional full
replacement passed. Completed order is therefore crop/crop/full/full,
not a clean ABBA. No other processes were interrupted.

| Trial | Mode | Motion hops | CUDA warps A/B | Hop p50/p95/p99/max ms | Decoder p50/p95/p99/max ms |
| --- | --- | ---: | ---: | --- | --- |
| p5d6w5p0 | crop | 214 | 70/126 | 28.199 / 35.432 / 37.716 / 41.378 | 9.993 / 13.554 / 14.974 / 16.007 |
| ktm_kpbu | crop | 215 | 69/126 | 28.109 / 35.228 / 37.944 / 39.342 | 9.957 / 13.995 / 16.720 / 17.950 |
| vz1af8le | full | 214 | 70/123 | 53.287 / 61.562 / 63.697 / 65.018 | 34.989 / 41.288 / 42.302 / 43.325 |
| w99gm3a_ | full | 215 | 70/122 | 53.849 / 61.536 / 64.987 / 65.658 | 35.139 / 40.825 / 42.514 / 44.115 |

All four completed runs processed 1,248,000 audio frames, 277
live hops per run, zero trace drops, no natural transport or pipeline
faults, all video output and survivor checks. Same six executable
hashes before and after the series and replacement. Two modes
executed similar but not identical video workloads.

Pooled motion-window completed hops (nearest-rank percentiles):

| Metric | Full p50/p95/p99/max ms | Crop p50/p95/p99/max ms |
| --- | --- | --- |
| total_ms | 53.715 / 61.536 / 64.798 / 65.658 | 28.180 / 35.228 / 37.944 / 41.378 |
| decode_ms | 35.076 / 40.868 / 42.514 / 44.115 | 9.989 / 13.768 / 16.007 / 17.950 |
| child_compute_ms | 52.900 / 60.879 / 63.981 / 64.918 | 27.500 / 34.585 / 37.276 / 40.734 |
| header_wait_ms | 52.927 / 60.904 / 64.023 / 64.955 | 27.531 / 34.608 / 37.320 / 40.755 |

429 full and 429 cropped motion-window
hops; 1108 total completed live hops. Median hop improvement
47.5%.
This is actual worker elapsed time, not total audio delay. The
deadline remains 85 ms; the fixed delay remains 480 ms. No
spontaneous live deadline failure in the completed trials, so
failure-rate improvement is not established. Startup-confounded
first attempt is not a clean comparison. External GPU load varied,
no physical GL throughput measurement, long soak, full regression
suite, installation or push. Keep opt-in.

Evidence: `/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-crop-mixed-20261204/`.
Includes first failed startup logs, four passing logs and JSON,
mode-tagged child traces, joined motion requests, pooled-summary.json,
series/replacement logs and binary checksum receipts. Seven focused
DAC44 CTests passed. New trace mode naming test failed before
implementation and passed after rebuild. Unrelated RVC work preserved.

Reproduce in the Sound repo (use explicit prepared model root,
check >=4096 MiB free before each launch; this is advisory):

```sh
python3 tests/verify-sight-sound-contention.py \
  --workspace "$HOME/loam" --dac-probe /tmp/lll-hop-trace-probe \
  --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" \
  --phase mixed --resident-canvas off --motion-seconds 20 --audio-seconds 26 \
  --dac-decoder crop --dac-model-root "$model_root" --evidence-dir "$evidence"
```

Repeat with `--dac-decoder full` using the same model root.

### Extended mixed-workload qualification

Two further actual mixed trials, crop then full, with 72 seconds of
audio and 60 seconds of dual-XL alternating source motion. Same
six executable hashes before and after, same staged model root,
resident canvas off, no audio priority or adaptive cadence. Both
passed all 3,456,000 audio frames and 772 live hops, complete
zero-drop traces, no transport or pipeline faults, actual CUDA
warps, output and survivor assertions.

| Mode | Motion hops | CUDA warps A/B | Hop p50/p95/p99/max ms | Decoder p50/p95/p99/max ms |
| --- | ---: | ---: | --- | --- |
| Crop | 645 | 208/368 | 28.298 / 34.710 / 37.236 / 40.989 | 10.132 / 13.418 / 15.204 / 16.370 |
| Full | 646 | 211/384 | 52.316 / 62.627 / 64.845 / 66.862 | 34.111 / 41.652 / 43.625 / 48.071 |

Median hop reduction 45.9%; observed worst whole-hop processing
40.989 ms with crop, versus 66.862 ms full. These are worker
processing durations, not end-to-end audio latency or transport
deadline guarantees. Existing 480-ms delay and 85-ms transport
deadline unchanged. Global sampled baseline/peak VRAM MiB
3163/3714 crop, 1697/3473 full; external workloads differ and
video warp counts are similar rather than identical. One trial
per mode, not a controlled multi-hour soak. Neither had a natural
fault, so no comparative failure rate established.

Evidence: `/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-crop-soak-20261204/`,
including both complete child/parent logs and joined requests,
JSON, GPU samples, binary receipts and series log. Reuse the
mixed runner reproduction above with `--motion-seconds 60
--audio-seconds 72`. No default, installation or push change.
