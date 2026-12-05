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
