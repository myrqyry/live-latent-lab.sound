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
