# Experimental mixed-precision NSF decoder

2026-12-05. Follow-up to [native stage timing](rvc-streaming-stage-timing.md).
The measured voice decoder is the largest stage in FCPE streaming.
NVIDIA skill finder consulted the live catalog (523 entries); no
directly applicable installed optimization skill selected. Context7
ONNX Runtime /microsoft/onnxruntime v1.23.2 documentation consulted
for FP16/mixed precision. Existing CUDA EP only, no TensorRT install,
new model download, kernel/scheduler policy change or runtime fallback.

## Method and rejection history

Known split Miku 40 kHz decoder, original SHA256
37ab6fdf649e6355cbc44146b4f3d848fa6ac9affc10810e45a394dacaebd848.
Original graph has 79 Conv and four ConvTranspose nodes, with
stochastic excitation. Initial keep_io_types conversion produced
unsorted nodes; topological sort required. Full FP16 failed seeded
waveform parity (worst relative L2 1.3524); convolution-focused and
source-node block-list conversions also failed (0.3852 worst).
Blocking source nodes alone leaves FP16 round trips in the harmonic
path, including the input pitch. These failures are preserved.

The experimental recipe in tests/rvc_decoder_precision.py retains
the original FP32 ancestor closure of /dec/Transpose_output_0
(358 nodes for this export), with independent names and original
initializers/attributes. It splices the source into the FP16 synthesis
tail (217 reachable nodes) using one FP32-to-FP16 boundary cast.
Original public FP32/int64 I/O preserved. This is an export-specific
experiment, not a general ONNX mixed-precision converter or a
replacement for the package import path. It refuses unfamiliar
input names, missing source boundary, nonflat or unnamed graphs.
Topology and ONNX checker verified. The actual native candidate is
unseeded, preserving the source random operators' attributes.
Diagnostic copies alone assign a fixed random seed for paired tests.

## Reproducible isolated CUDA qualification

tests/verify-rvc-decoder-precision.py checks closure traversal and
numerical rejection. RED missing helper module, GREEN. Run
tests/benchmark-rvc-decoder-precision.py --decoder <trusted local
voice.dec.onnx> --output <new scratch directory> with the qualified
local Python ORT GPU environment. The script makes separate seeded
copies, compares eight deterministic synthetic latent/pitch cases
(including silence-pitch, 110/220/440/880 Hz, ramps and mixed voiced/
unvoiced pitch), requires exact seeded FP32 repeat and finite same-
shape output, relative L2 <=2% and max absolute error <=0.02.
These are candidate engineering thresholds, not perceptual quality
criteria. Profile heavy-op set Conv/ConvTranspose/MatMul/Gemm and
their listed fused variants must show CUDA activity and no CPU.
Unseeded candidate is only a scratch graph; inspect report.pass
before creating a separate experimental package. No model or
profile files committed.

ORT 1.23.2, RTX 2070 SUPER, fixed batch=1/time=29, HEURISTIC,
kSameAsRequested, 40 timed calls per model with profiling enabled,
eight first calls used for numerical comparison. Sequential sessions,
shared machine, not an exclusive GPU benchmark.

| Metric | FP32 | FP32 source + FP16 tail |
| --- | ---: | ---: |
| Decoder median ms | 16.794 | 6.914 |
| Maximum ms | 19.660 | 10.698 |
| Model bytes (unseeded) | 58135345 | 29131383 |
| Inspected heavy CUDA events | 4032 | 4032 |
| Inspected heavy CPU events | 0 | 0 |

All eight paired cases passed; worst relative L2 0.005705 and
worst absolute difference 0.0010693 (different cases). Existing
ScatterND warning remains. No claim of bitwise equality between
precisions, GPU-only execution of every shape operation, or
audible quality equivalence.

## Actual native OBS streaming qualification

A separate local scratch package was created with links to the
unchanged encoder, ContentVec and FCPE graphs, the unseeded
candidate, and updated decoder digest in a regular voice manifest.
Native --verify-package passed. Candidate SHA256
b979d80173fba8e7abacb0f57945b051fcb378cbb200131df0c78691ac78b073.
No production package modified or selected.

Actual libobs, same stage-instrumented native FCPE helper and speech
fixture, 48 kHz host, audio-only 15 seconds each, adaptive enabled
(no pressure events). Starting free GPU memory 5876/5919 MiB.

| Metric | FP32 | Mixed precision |
| --- | ---: | ---: |
| Stress hop p50 ms | 34.052 | 24.582 |
| p95 ms | 36.348 | 28.684 |
| p99 ms | 42.426 | 33.903 |
| Maximum ms | 63.970 | 34.965 |
| Decoder stage median ms (146 accepted writes) | 16.365 | 6.669 |
| Decoder stage maximum ms | 18.577 | 9.564 |
| Peak total GPU MiB | 2948 | 2948 |
| Callback p99 us | 13.967 | 32.041 |

Each passed 100 stress hops, 148 matched conversion records
(including two warmups), 146 accepted writes, no missing/partial
trace, nonempty mono wet output, zero queue faults/retries. Both
2200 callbacks, no observed allocation/free/lock/wait or >10 ms.
Candidate had one mostly-off-CPU slow wall callback (109.490 us).
Median full hop reduction ~27.8%; this does not reduce the fixed
450 ms transport delay. No measured whole-device peak memory saving.
No listening test, actual mixed Sight run, extended natural contention,
other voice/rate, retrieval pairing, or full combined suite in this
pass. Keep the existing FP32 path as default; this is an experimental
local candidate only. Original intermittent timing failure unresolved.

Evidence: external AI-Library/Audio/rvc-decoder-precision.ulQVAz
(probe.log, source32.log, island.log, final/report.json, profiling
JSONs, obs-fp32 and obs-island trace/summary/log copies). Scratch
package path recorded in package-path
under that evidence directory (~/loam/.cache/rvc-decoder-candidate.DQ2ZxZ).

## Multi-rate and upstream follow-up

[Precision matrix](rvc-streaming-precision-matrix.md) qualifies
32/48 kHz voice candidates, live indexed Miku controls and actual
simultaneous Sight CUDA. Mixed stress median improved but p99
worsened in the single candidate trial. Upstream matrix-only
islands passed isolated feature screening; no runtime promotion.
