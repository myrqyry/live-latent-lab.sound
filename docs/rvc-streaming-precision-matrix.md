# RVC mixed precision: multi-rate and upstream qualification

2026-12-05. Follow-up to [mixed-precision decoder](rvc-streaming-decoder-precision.md).
Existing CUDA runtime (ORT 1.23.2, RTX 2070 SUPER, cuDNN 9.10.2).
No new dependencies, model downloads, runtime fallback or production
model changes.

## Decoder matrix

Same isolated CUDA benchmark and eight seeded latent/pitch cases,
original FP32 excitation graph preserved. Soothsayer 32 kHz and
Mabel 48 kHz use their existing qualified static120 FCPE packages.
Both exact seeded reference repeats passed and all 16 additional
numerical comparisons passed, for 24 cases including prior Miku.
No inspected heavy CPU operator events; 4032 heavy CUDA events per
model in each new benchmark (40 measured calls, eight initial cases,
profiling overhead included).

| Native voice | FP32 median ms | Candidate median ms | Worst relative L2 | Worst abs error |
| --- | ---: | ---: | ---: | ---: |
| Soothsayer 32 kHz | 12.654 | 5.302 | 0.002303 | 0.001316 |
| Miku 40 kHz (prior) | 16.794 | 6.914 | 0.005705 | 0.001069 |
| Mabel 48 kHz | 17.538 | 7.116 | 0.002937 | 0.001255 |

Separate unseeded packages link the original pinned shared graphs,
encoder and candidate decoder, using updated regular voice manifests
with the actual candidate digest. Original decoder hash checked
against both source manifest and qualification report. Indexed Miku
uses the unchanged original index and encoder, with retrieval manifest
rebound to the candidate decoder; original index digest and old
binding checked first. Native offline verification passed all three.
The external drive does not support symlinks (initial package
creation attempt failed); packages created on the local Linux
filesystem instead. These were manual qualification packages, not
new import UI integration or a generic packaging tool.

Actual isolated OBS: Soothsayer on 44.1 kHz host, Mabel on 48 kHz
host, both 66 reported hops, last-hop processing 23.6/24.0 ms,
nonempty mono wet output, exact 19845/21600 sample dry alignment,
no queue/gap faults. Indexed Miku at 48 kHz: live retrieval setting
ack 5050 -> 8180 -> 0, generation 1 unchanged, valid wet tails,
zero retries/queue faults. Exact 21600-sample dry delay. These
three trials had 1000/1000/1500 observed callbacks, respective
p99 12.514/14.979/15.099 us; no observed allocation/free/lock/wait
or >10 ms. No claim of perceptual quality or subjective voice parity.

## Actual simultaneous Sight workload

Same native FCPE worker, Miku 40 kHz, 48 kHz host, 15 seconds
stress, adaptive enabled, original FP32 and previous unseeded
candidate. Starting free VRAM 5925 MiB each. Both passed 100 stress
hops, 148 paired stage/transport records, 146 accepted wet writes,
no missing traces, four Sight CUDA sessions, actual matte and pixel
changes and 15 overlapping samples. No CPU warp, denials, pressure
cap, retries or queue/gap faults.

| Metric | FP32 | Candidate |
| --- | ---: | ---: |
| Stress p50 ms | 34.588 | 24.802 |
| p95 ms | 41.639 | 34.248 |
| p99 ms | 43.897 | 54.142 |
| Max ms | 64.834 | 63.932 |
| Decoder median ms (146 writes) | 16.323 | 6.777 |
| Decoder max ms | 21.372 | 10.268 |
| Peak total GPU MiB | 3556 | 3489 |
| Callback p99 us | 17.673 | 17.714 |

4400 observed callbacks, no alloc/free/lock/wait or >10 ms.
Median improvement 28.3%; p99 increased in the candidate run.
Neither causal tail attribution nor repeatability under severe
contention established. Fixed 450 ms delay unchanged.

## Upstream stage screening

New tests/benchmark-rvc-upstream-precision.py and
tests/rvc_upstream_precision.py screen the existing shared ContentVec
and Miku fixed-context encoder. Seven feeds: silence, five rolling
speech windows, low-amplitude Gaussian noise; original ContentVec
features expanded to 120 encoder frames with last-frame repetition,
coarse pitches spanning 1-255 and seeded latent noise. Compare finite
same-shape/dtype outputs, feature relative L2 <=2% and absolute
error <=0.1, exact auxiliary output (encoder mask). Require no
inspected heavy CPU ops and some heavy CUDA activity on both models.
These are screening bounds, not end-to-end waveform/quality gates.
40 timed calls with profiling, sequential sessions.

Rejected broad conversions: full and linear/conv block-list FP16
ContentVec both fail cuDNN frontend heuristic query for grouped
positional convolution. Both encoder graph conversions fail
topological sort (not a DAG). Preserve the errors, do not enable
CPU fallback or modify the pinned models.

Explicit matrix islands (--islands-only): ONNX shape inference
identifies FP32-only MatMul/Gemm, converts those inputs and constant
weights to FP16, casts output back to FP32, leaves all other nodes
and public outputs unchanged. Unique names; preserve overridable
initializer inputs rather than freezing their values. Unused
original initializers pruned; ONNX checker. RED missing helper,
GREEN deterministic metric/shape/dtype/mask, boundary and override
tests. Does not claim support for arbitrary control-flow graphs.

| Stage | FP32 median ms | Island median ms | Worst relative L2 | Worst abs error |
| --- | ---: | ---: | ---: | ---: |
| ContentVec (97 MatMul) | 7.714 | 6.775 | 0.001345 | 0.006861 |
| Encoder (25 MatMul/Gemm) | 6.726 | 6.491 | 0.000226 | 0.003197 |

Seven cases each passed; encoder mask exactly unchanged. Inspected
CUDA events 4935/4606, zero inspected heavy CPU events for reference
and candidate. Candidate bytes 207048969/53556430. Modest isolated
median reductions ~12.2%/3.5%, not enough to infer an end-to-end
win. Actual native worker still pins original ContentVec hash and
has not run these upstream candidates. No retrieval neighbor
parity or combined waveform validation. Keep original graphs.
Final override handling and report provenance tightening tested
synthetically after actual screening; the original local graphs
have no overridable weight inputs (check below).

## Evidence and next gates

External AI-Library/Audio/rvc-precision-matrix.ybiUjx: two decoder
reports, complete mixed traces and logs, three actual OBS logs,
upstream and upstream-islands reports/profiles and failure logs.
Local package root recorded in packages-path.
No installation, publication, production selection, subjective
listening, extended endurance, or full combined suite. Next:
reproducible candidate package preparation and explicit local
selection; upstream combined waveform and retrieval parity before
changing any shared hash. Preserve original intermittent timing
failure.

## Preparation integration follow-up

[Precision import](rvc-streaming-precision-import.md) now consumes
a versioned per-decoder qualification report through native OBS
preparation. Actual indexed Soothsayer import and explicit
activation passed; upstream candidates remain screening-only.
