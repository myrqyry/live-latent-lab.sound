# DAC44 encoder specialization and overlap reuse — research

2026-12-04. Follow-up to the qualified live decoder crop. No
production encoder, decoder, worker, protocol or default change.

## Fixed shape experiment

The actual encoder graph has 47 Conv nodes, 42 Shape nodes and
nine sequential residual quantizer ArgMax stages. The live worker
always receives 18,432 model-rate PCM samples, yielding 36 latent
frames and nine code indices per frame. Test whether specifying
the fixed input/output shapes lets the existing runtime avoid
enough dynamic shape work to improve throughput.

The research generator changes only declared input/output shapes
from the original symbolic contract to [1,1,18432] and [1,9,36].
It refuses unexpected tensor names, types or dimensions. Original
node graph and weights are preserved. Three unit tests passed:
contract/no mutation, wrong input rejection, wrong output rejection.
The first test failed before implementation. Real source and
generated candidate pass ONNX checker.

RTX 2070 SUPER, actual Sound ORT 1.23.2 CUDA runtime, TF32 disabled,
HEURISTIC cuDNN search, extended optimization, four intra-op threads,
2 GiB CUDA arena limit (same as the live Codec). Benchmark constructs
72 live windows through the actual rational resampling LiveWindow:
12 successive windows each of speech, silence, positive impulses,
sine, deterministic noise and chirp. Four warm windows per mode;
two alternating-order rounds, 144 timed synchronous encoder calls
per mode with output shape/type/index validation and host copy.

| Mode | Median ms | p95 ms | Max ms |
| --- | ---: | ---: | ---: |
| Original dynamic | 16.551 | 18.251 | 20.406 |
| Fixed shape | 16.475 | 18.410 | 20.284 |

46,656 categorical index comparisons, zero mismatches. Median
improvement about 0.46%, no meaningful speedup; p95 slightly worse.
This is not a case for integrating the fixed-shape candidate.
CPU shape nodes may be assigned by the runtime; no optimized node
count, kernel attribution or causal explanation measured.

## Receptive-field-safe code reuse

The original encoder backbone starts with kernel-7 Conv, four
residual blocks (three residual units with kernel-7 dilation 1/3/9
and pointwise kernel-1 Conv, then strided downsampling Conv), and
ends with kernel-3 Conv. On the longest residual path, propagating
the receptive field using actual dilation, left padding, kernel and
stride attributes gives the following support offsets in original
PCM coordinates, relative to output frame index multiplied by the
cumulative stride:

| Stage | Stride | Inclusive offsets |
| --- | ---: | --- |
| Downsample 1 | 2 | -43, +44 |
| Downsample 2 | 8 | -125, +132 |
| Downsample 3 | 64 | -469, +532 |
| Downsample 4 | 512 | -3221, +3732 |
| Final Conv | 512 | -3733, +4244 |

Thus the backbone receptive field width is 7978 samples. The
quantizer is frame-local in the inspected graph (channel projection,
per-frame normalization and codebook search, residual subtraction).
A live hop shifts the 36-frame window by 8 frames (4096 samples).
Of the 28 overlapping frame positions, current indices 8 through
19 inclusive have the entire input support within both windows.
Their previous-window indices are 16 through 27. This is a
conservative interior region; boundary positions are not covered
by the guarantee. Mathematical locality does not itself guarantee
bitwise equality after changing convolution geometry or kernel
algorithms, especially at categorical decision boundaries.

The benchmark compares the original dynamic encoder codes from
consecutive windows, only when the actual shifted PCM overlap is
bitwise equal. All 66 adjacent same-fixture pairs met that PCM
condition. Across those pairs:

- Receptive-field-safe interior: 7128 / 7128 indices exactly equal
  (12 frames x 9 codebooks x 66 pairs).
- Entire 28-frame overlap: 12962 / 16632 indices equal (77.9%).

This supports a narrow stateful research direction, not a cache
implementation. Simply copying overlapping codes or cropping the
whole encoder to the latest hop is unsafe. Even reuse of the
12 interior frames must preserve exact PCM overlap, full padding
and stride phase, revision/epoch resets and all codebooks needed
by edits. The present encoder still computes all 36 frames; merely
copying the 12 codes would not accelerate it. Next derive a
dependency-aware split for the remaining left/right output ranges
and measure actual graph work, categorical parity and end-to-end
latency before any runtime integration. A layer-level activation
cache could offer more savings but increases state complexity.

## Evidence and reproduction

Windows drive:
`/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-static-encoder-20261204/`
holds fixed ONNX, native benchmark log and SHA256 receipts. Original
encoder unchanged. Native-only research, no concurrent benchmark
for this candidate and no production integration.

```sh
r="$HOME/loam/.cache/dac44-onnx-c831ed0"
p=/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-static-encoder-20261204
py="$HOME/loam/comfyui/.venv/bin/python"
"$py" tests/test_dac44_static_encoder.py
"$py" tests/dac44_static_encoder.py "$r/encoder_model.onnx" "$p/encoder-fixed.onnx"
g++ -std=c++20 -O3 -DNDEBUG -Isrc \
  -I"$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1/include" \
  tests/benchmark-dac44-static-encoder.cpp "$r/cuda-runtime/libonnxruntime.so.1" \
  -Wl,-rpath,"$r/cuda-runtime" -o /tmp/benchmark-dac44-static-encoder
export LD_LIBRARY_PATH="$r/cuda-deps/nvidia/cudnn/lib:$r/cuda-runtime:/usr/local/cuda-12.9/lib64"
# Check at least 4096 MiB free; do not interrupt unrelated workloads.
nvidia-smi --query-gpu=memory.free --format=csv,noheader
/tmp/benchmark-dac44-static-encoder "$r/encoder_model.onnx" "$p/encoder-fixed.onnx" "$r/speech48.f32"
```

## Stateful partial backbone experiment

2026-12-04/05 follow-up. Rather than caching the final 12 safe code
frames, cut the backbone at
`/encoder/block.3/res_unit1/snake1/Reshape_output_0`, immediately after
the stride-64 downsampler. The pinned source graph's longest path
support at this cut is [64*j-469,64*j+532] inclusive. The cut tensor
is [1,512,288]. Each 4096-sample hop shifts its positions by 64.
For a bitwise-identical shifted PCM overlap, current positions
[8,216) equal the previous positions [72,280) in real arithmetic.
These cover 208/288 (72.2%) positions per channel; the rest need
boundary-dependent recalculation.

The candidate generator verifies the original encoder SHA256, splits
the actual ONNX graph at that named tensor, and constructs two
prefix branches sharing weights. Left PCM [0,1024) produces the
first eight features; right PCM [13312,18432) produces local
positions [8,80). Both input starts are stride-aligned and the
retained output receptive fields preserve original padding.
The cached middle and fresh boundaries concatenate into the
original cut tensor. All remaining backbone layers and all nine
quantizers run normally; no codebooks are discarded. Early backbone
input extent is 6144 vs 18432 samples, not a measured total FLOP
reduction. The seed graph exposes the same cut in addition to
the full codes. Both derived models pass ONNX checker.
The geometry unit tests passed (initial missing implementation
failed, then green).

Native standalone benchmark uses the same actual CUDA provider
options as the existing encoder, and actual LiveWindow capture
on six deterministic fixtures. Seed and partial graphs are
separate sessions; intermediate [1,512,288] float cache is copied
via CPU memory every request (589824 bytes per tensor). No
device-resident state. Each completed call validates geometry,
finite features and all code indices. Fixture/round boundaries
reseed; bitwise comparison of the actual 14336-sample shifted PCM
overlap gates reuse. The long run deliberately changes an interior
sample in a speech window, forcing two consecutive reseeds.
The timing includes synchronous Run, output validation/copy and
cache replacement; long run also includes overlap comparison and
copying the previous PCM. Baseline is ordinary dynamic encoder
on the same reuse-eligible windows.

| Run | Eligible paired calls | Full p50/p95/max ms | Partial p50/p95/max ms | Seed p50 ms |
| --- | ---: | --- | --- | ---: |
| 12 windows/fixture, four rounds | 264 | 17.231 / 18.919 / 22.948 | 13.121 / 14.541 / 20.462 | 17.571 |
| 150 windows/fixture, one round | 892 | 16.585 / 18.496 / 23.590 | 12.578 / 14.371 / 18.863 | 17.111 |

First run: 264 reuse, 24 seed calls, 93312 index comparisons,
zero mismatches. Extended run: 892 reuse, 8 seed calls (six
initial plus two overlap invalidations), 291600 code comparisons,
zero mismatches, all six fixtures. Total 384912 comparisons,
1156 reuse calls. Extended run spans all rational clock phases;
observed median reduction 24.2%, approximately 1.32x speedup
for eligible encoder calls. Initial timing omitted the overlap
check from the timed interval; corrected extended measurement
includes it. Different run lengths and external GPU load are
not a controlled statistical replicate. Exact code parity on
these fixtures is not a universal floating-point proof.

This is not yet a live-worker feature. It adds a separate seed
and partial session and a host-owned cache; memory/startup costs,
failure retirement, model/config revision identity, explicit
stream epoch/sequence continuity and device-resident cache
alternatives must be qualified. Identical PCM alone does not
authorize reuse across an epoch reset. No production changes,
mixed Sight test, full regression suite, installation or push.

Evidence:
`/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-partial-encoder-20261204/`
contains seed/partial ONNX graphs, plan.json, initial and extended
logs, hashes of the source, candidates, fixture and final native
probe. Original source unchanged.

Reproduce from Sound repo:

```sh
r="$HOME/loam/.cache/dac44-onnx-c831ed0"
p=/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-partial-encoder-20261204
py="$HOME/loam/comfyui/.venv/bin/python"
"$py" tests/test_dac44_partial_encoder.py
"$py" tests/dac44_partial_encoder.py "$r/encoder_model.onnx" "$p"
g++ -std=c++20 -O3 -DNDEBUG -Isrc \
  -I"$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1/include" \
  tests/benchmark-dac44-partial-encoder.cpp "$r/cuda-runtime/libonnxruntime.so.1" \
  -Wl,-rpath,"$r/cuda-runtime" -o /tmp/benchmark-dac44-partial-encoder
export LD_LIBRARY_PATH="$r/cuda-deps/nvidia/cudnn/lib:$r/cuda-runtime:/usr/local/cuda-12.9/lib64"
# Check >=4096 MiB free before launching; never evict unrelated workloads.
nvidia-smi --query-gpu=memory.free --format=csv,noheader
/tmp/benchmark-dac44-partial-encoder "$r/encoder_model.onnx" \
  "$p/encoder-seed.onnx" "$p/encoder-partial.onnx" "$r/speech48.f32" 150 1
```

## GPU-resident cache and opt-in live integration (2026-12-05)

The actual live implementation, `src/engines/dac44-live-encoder.hpp`,
uses the qualified seed and partial ONNX graphs with two persistent
ORT CUDA allocations of shape [1,512,288] (589824 bytes each).
The seed allocator and both sessions outlive the buffers. I/O binding
uses ordinary CPU PCM and categorical output, but binds the previous
and next feature tensors directly on device 0. Distinct ping-pong
allocations prevent aliasing. Input/output synchronization precedes
history publication; failed inference invalidates history. The worker
validates PCM, output indices and all downstream latent/PCM values.
It does not download or independently scan the entire cached feature
tensor for nonfinite values. This avoids the previous per-hop host
cache transfer; it is not a claim of no internal ORT device copies.
GPU profiling of these transfers was not performed.

The `LiveEncoderHistory` contract requires a contiguous nonzero request
sequence and bitwise equality of the shifted PCM overlap. Any mismatch,
gap, reset or first request reseeds with the full seed graph. Each
isolated worker owns its entire model/config epoch and cache; worker
retirement destroys it. No state shared across processes or model
revisions. Existing warmup runs the seed path; an opt-in shifted-window
warmup also exercises partial inference before readiness, checks
non-silent output, and retains the existing 75-ms warm performance
gate. The first real capture generally does not match warmup PCM,
and reseeds. No protocol, 480-ms fixed delay, 85-ms live deadline,
latent editing or dry fallback policy change.

### Native device-resident benchmark

Actual `LiveEncoder` implementation vs original dynamic encoder on
RTX 2070 SUPER, same 900-window six-fixture test as the host cache
experiment, including a changed overlap sample and two reseeds.
All 291600 categorical comparisons exact, 892 reuse and eight seed
calls (six initial plus two invalidations). Device-resident cache
and host history checks are included in the timed interval.

| Mode | Eligible calls | p50/p95/max ms |
| --- | ---: | --- |
| Full encoder | 892 | 16.400 / 18.509 / 23.303 |
| Device partial encoder | 892 | 12.430 / 14.073 / 20.194 |

Seed median 16.675 ms. The roughly 24.2% encoder reduction is
primarily from less computation; the separate host-cache run's
12.578 ms median is too close and was not a same-run comparison
to establish a material further speedup from device residency.

### Explicit package and real worker validation

`SOUND_DAC44_LIVE_ENCODER=1` selects the separately prepared
`split-v1/live-encoder-v1` package; default remains the original full
encoder. Independent of `SOUND_DAC44_LIVE_CROP=1`. The preparation
utility checks the original encoder SHA256 and both candidate hashes,
copies into a new directory, and refuses an existing package.
The native helper checks the exact manifest, both file lengths
and SHA256 digests and loads those same verified bytes into ORT.
The source encoder is not independently rehashed at runtime, because
it is not used by the partial path. RVQ and decoder retain their
existing package contracts. No offline decoder/encoder call is
redirected to the live-only graph. Missing or invalid explicitly
selected package fails startup; existing worker error/dry policy
applies. No silent substitution.

Actual helper socket comparison held crop decoder constant, used 36
overlapping mixed speech/tone/noise windows with quality 9/2.5/1 and
Freeze/amount changes, and intentionally changed a single overlapping
sample. The trace proved exactly 33 reuses and three reseeds (initial,
changed window, next window), matching expected sequence positions.
All 663552 reply PCM samples compared equal, including unused zero
regions; bit-identical to crop-only for this fixture, not a guarantee
for arbitrary input/hardware. Original versus crop itself is still
not bit-identical, as documented in the decoder report. Missing
manifest, wrong file length, and same-length corrupt candidate were
rejected. Package preparation and refusal to replace an existing
package verified on a separate temporary model root.

All eight configured DAC44 CTests passed (the complete test list in
this build), four Python trace analysis tests passed. These are not
the full plugin suite. Child trace extended format only for partial
mode adds a versioned per-request reuse bitset, published after
successful encode, retaining original row layout. Legacy full trace
format remains readable. Parser validates the extended size, version,
bounds and completed encoder checkpoint. Existing fault trace
retirement contract preserved.

### Real concurrent OBS qualification

Same real module/helper, dual XL Sight motion with CUDA warp and
resident input off, software OpenGL, 20 seconds of video motion and
26 seconds audio, partial/full/full/partial order, cropped decoder
constant throughout. All four trials passed 1248000 audio frames
and 277 completed live hops each, no natural transport/pipeline
faults, complete zero-drop traces. Same six executable hashes.
Actual trace confirms selected encoder and decoder mode and
427 of 429 partial motion requests reused cached activations.
No unrelated GPU workload terminated.

| Trial | Encoder | Motion hops | Reuses | CUDA warps A/B | Whole-hop p50/p95/p99/max ms |
| --- | --- | ---: | ---: | ---: | --- |
| mcije96q | partial | 215 | 214 | 68/123 | 24.565 / 30.280 / 31.576 / 34.658 |
| tckt99g8 | full | 216 | 0 | 69/127 | 29.113 / 36.849 / 38.071 / 40.650 |
| p5zqrym3 | full | 214 | 0 | 69/131 | 28.753 / 35.194 / 37.065 / 43.810 |
| _q7dw1s5 | partial | 214 | 213 | 70/124 | 23.318 / 29.001 / 30.761 / 32.905 |

Pooled nearest-rank completed motion-window distributions:

| Measurement | Crop-only (430 hops) p50/p95/p99/max ms | Combined (429 hops) p50/p95/p99/max ms |
| --- | --- | --- |
| Total live hop | 28.920 / 35.948 / 37.947 / 43.810 | 23.944 / 29.496 / 31.576 / 34.658 |
| Encoder | 16.974 / 20.895 / 23.597 / 26.076 | 12.242 / 15.767 / 17.396 / 18.461 |
| Decoder | 10.094 / 13.967 / 15.428 / 18.900 | 10.449 / 13.138 / 14.770 / 15.682 |
| Child compute | 28.207 / 35.169 / 37.200 / 43.165 | 23.266 / 28.598 / 30.356 / 33.595 |
| Reply header wait | 28.251 / 35.161 / 37.241 / 43.193 | 23.311 / 28.637 / 30.392 / 33.649 |

Incremental median live hop reduction 17.2%; encoder median
reduction 27.9%. Extra session weight/arena cost is nonzero:
global sampled baseline/peak VRAM MiB for combined 1690/3944
and 1859/3798, control 1697/3605 and 1827/3757. These are
whole-device observations, not process-specific allocation deltas.
Video warps are comparable, not identical; external GPU utilization
not controlled. No natural failure in either mode, so no comparative
reliability claim. Whole-hop duration is not audio end-to-end delay.

Actual combined fault injection: isolated helper SIGSTOP caused
reply-header deadline at 85.532 ms; helper termination caused
peer_closed/request_header at 0.005 ms. Both passed sample-aligned
dry fallback, unchanged transport behavior. These injected failures
do not explain earlier spontaneous misses.

### Reproduction

Windows evidence directory:
`/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-combined-20261205/`
contains four logs, binary child traces, request joins, pooled
summary, checksum receipts, actual wire and fault logs. Standalone
device benchmark log is in the earlier partial-encoder benchmark
directory. Candidate files remain on Windows. A separate temporary
test model root is recorded in stage-path.txt. No production model
files replaced.

```sh
# Explicitly prepare against a separately configured model root.
python3 tools/prepare-dac44-live-encoder.py "$model_root" "$candidate_directory"
# Crop package must also be prepared to enable both:
SOUND_DAC44_LIVE_ENCODER=1 SOUND_DAC44_LIVE_CROP=1 obs

# With rebuilt helper/module and current probe, check GPU headroom
# >=4096 MiB first. Compare with --dac-encoder full.
python3 tests/verify-sight-sound-contention.py \
  --workspace "$HOME/loam" --dac-probe /tmp/lll-hop-trace-probe \
  --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" \
  --phase mixed --resident-canvas off --motion-seconds 20 --audio-seconds 26 \
  --dac-decoder crop --dac-encoder partial --dac-model-root "$model_root" \
  --evidence-dir "$evidence"
```

No installation, push, default change, full plugin suite, broad
recorded music corpus or multi-hour soak. The partial encoder uses
two model sessions and a GPU cache, so keep it opt-in until memory
and startup costs on lower-end GPUs are separately qualified.

### All-optimized extended motion: first attempt

With both DAC44 specializations and Sight resident canvas enabled,
the 72-second audio / 60-second motion attempt `36frkn1n` completed
all 772 audio hops, with no transport or pipeline faults, 645/646
motion-window cache reuses. Audio p50/p95/p99/max during motion:
24.966 / 35.302 / 47.075 / 63.967 ms. However, the overall
qualification FAILED: Sight reported 180/309 GPU warps and
181/309 resident pairs, motion pass=0, subsequent video output
and survivor gate did not pass. The smoke acceptance predicate
requires sufficient cycles/warps/pairs, successful rendering and
zero CPU warps / warp-memory denials. It does not require equality
of resident pairs and GPU warp counts; they count different
events. The original summary omitted the CPU-warp/denial counters,
so the specific failed condition cannot be determined from
the saved output. A larger resident pair count is not by itself
proof of fallback. This failed result and raw evidence are
preserved; it is not a successful all-optimized qualification.

The repeat `k31dkkdp` rebuilt only the Sight smoke executable to
include the previously omitted counter deltas. Both production
modules, CUDA sidecar, DAC helper and audio probe hashes remained
unchanged; all six hashes matched before/after the repeat. It
passed the full 72-second audio / 60-second motion workload:
772 live audio hops, 645 motion-window hops, 644 observed cache
reuses; 211/337 CUDA warps and 211/337 resident pairs, zero CPU
warps and warp-memory denials, rendered=1, gate released=1.
Both video output and survivor gates passed. Audio motion
p50/p95/p99/max: 22.562 / 28.175 / 29.897 / 31.961 ms.
Baseline/peak global GPU memory 1759/3755 MiB. Earlier failure
remains unexplained and uncorrected; repeat success is not proof
of a fix. Across all six mixed trials, 2652 audio hops completed
without natural transport/pipeline faults; five overall passes
and one video qualification failure. No multi-hour soak or
reliability guarantee. All logs and checksums preserved.
