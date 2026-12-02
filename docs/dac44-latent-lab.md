# DAC44 Latent Lab — offline native neural audio workbench

This is a separate Linux command-line tool and reusable C++17 backend, not
an OBS real-time filter. It leaves the existing 24 kHz codec.cpp speech DAC
filter and all OBS source IDs and installations unchanged. It runs locally
with CPU by default or explicitly selected CUDA ONNX Runtime, without PyTorch
or a cloud service. The separate [native OBS DAC44 filter](native-dac44-filter.md) uses this backend.

## Model and architecture

- [Descript DAC](https://github.com/descriptinc/descript-audio-codec), MIT
  code and model weights; [44.1 kHz ONNX export](https://huggingface.co/onnx-community/dac_44khz-ONNX).
- Pinned model revision c831ed0363c5e97ab0026399fe0ecb01f7a392bd, FP32.
  The preparation script verifies the two exact source sizes and SHA256s,
  rejects external tensor data and checks the nine projected RVQ sums.
  It extracts the actual graph at /Add_8_output_0 (the input of the first
  decoder convolution) using ONNX Extractor, and records derived SHA256s.
  It does not train a model, change weights, or download automatically.
  Use only trusted prepared models; the runtime geometry checks are not a
  substitute for verifying model provenance.
- Mono 44.1 kHz, 512-sample hops, nine codebooks of 1,024 categorical
  entries; continuous summed latent shape [1,1024,T]. Input is padded to
  a whole hop and output cropped to the original sample count.
- Fractional quality interpolates adjacent cumulative RVQ sums, e.g.
  2.5 = first two codebooks plus half of the third residual contribution.
  This is decoder-side quality/character, not reduced encoder compute
  or fractional bits in the stored token file.
- Morph uses a constant or linearly time-varying mix of two actual
  projected latent tensors of equal frame count, before decoding.
  The clips must have equal sample counts; endpoints preserve the
  individual reconstructions. It is not semantic disentanglement,
  source separation or guaranteed perceptually smooth interpolation.
- Freeze repeats a selected phrase of the continuous latent tensor.
  Frame indices are zero-based; a hop is about 11.61 ms. The decoder
  still uses surrounding context; this does not claim exact sample loops.
- SDAC44 token file v1 is a new model-specific format, not compatible
  with upstream .dac. Little-endian fixed 20-byte header (8-byte magic
  SDAC44TK, u32 version, u32 original sample count, u32 frame count);
  codebook-major 10-bit indices packed LSB first; zero padding required.
  Exact lengths, geometry and index bounds checked before inference.
  No pickle, arbitrary code loading, or dynamic metadata. It includes
  all nine books, regardless of quality selected for decoding.
  No integrity checksum, authentication or entropy coding.
- All clip operations bounded to eight seconds. PCM is explicit mono
  little-endian float32 in [-1,1], no implicit resampling/normalization.
  Input lengths/finite values checked; output must be finite.
  Exclusive output creation refuses to overwrite existing paths.

## Reproduce

Use a trusted local Python environment with onnx (tested 1.14.1) and a
local ONNX Runtime SDK (tested CPU 1.17.1). The model files stay outside
the repository. For a new model directory:

```sh
root="$HOME/loam/.cache/dac44-onnx-c831ed0"
rev=c831ed0363c5e97ab0026399fe0ecb01f7a392bd
mkdir -p "$root"
# Omit these downloads if the verified files already exist.
for part in encoder decoder; do
  curl --fail --location --output "$root/${part}_model.onnx" \
    "https://huggingface.co/onnx-community/dac_44khz-ONNX/resolve/$rev/onnx/${part}_model.onnx"
done
python3 tools/prepare-dac44-onnx.py "$root"
```

Preparation refuses to replace an existing split-v1 directory. Reuse the
verified directory or prepare a new one. FP32 encoder and original decoder
occupy ~294 MiB, derived parts another ~208 MiB. No weights redistributed.

```sh
ort="$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1"
cmake -S tools/dac44 -B "$root/lab-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSOUND_DAC44_ORT_DIR="$ort" -DSOUND_DAC44_MODEL_DIR="$root" \
  -DSOUND_DAC44_SPEECH="$HOME/loam/.cache/codec-cpp-v010-qualification/dac-input.wav"
cmake --build "$root/lab-build" -j2
ctest --test-dir "$root/lab-build" --output-on-failure
"$root/lab-build/benchmark-dac44" "$root"
```

Run from terminal with a prepared model directory. The command accepts
raw files so the sample-rate/channel contract is explicit. For example:

```sh
ffmpeg -i input.wav -t 8 -ar 44100 -ac 1 -f f32le input.f32
sound-dac44-lab reconstruct "$root" input.f32 reconstructed.f32 9
sound-dac44-lab encode "$root" input.f32 input.sdac44
sound-dac44-lab decode "$root" input.sdac44 coarse.f32 2.5
sound-dac44-lab freeze "$root" input.f32 frozen.f32 4 3 9
# Equal-length mono inputs (pad/trim explicitly with ffmpeg if required).
sound-dac44-lab morph "$root" input.f32 other.f32 morph.f32 0 1 9
ffmpeg -f f32le -ar 44100 -ac 1 -i morph.f32 morph.wav
```

## Local evidence (2026-12-02)

All three isolated CTests passed: token packing (all 690 frame sizes,
malformed headers/lengths/padding rejected), real continuous latent
verification (32 frames, 1,024 features, exact original decoder parity,
exact morph endpoints, non-PCM midpoint, fractional quality and freeze),
and actual native CLI (1.5 s prerecorded synthetic speech and generated
polyphonic music with percussion; archive decode exactly matched direct
reconstruction). The 66,150-sample speech clip produced 1,483-byte token
file (89.21:1 compared with raw 16-bit mono PCM, including header/padding).
Unaligned time-domain reconstruction SNR: 11.224 dB speech, 17.898 dB
generated music, 22.356 dB short harmonic tone. No listening/MOS claim.

Four threads, Ryzen 7 7700 CPU, ORT 1.17.1, FP32; one prewarm per shape,
five measurements, same resident model:

| Input window | Encode median | RVQ + decode median | Total median / max |
| --- | --- | --- | --- |
| 185.76 ms | 45.26 ms | 89.65 ms | 135.05 / 162.91 ms |
| 371.52 ms | 79.48 ms | 175.51 ms | 272.25 / 288.00 ms |
| 743.04 ms | 159.31 ms | 357.22 ms | 516.53 / 548.45 ms |
| 1486.08 ms | 351.14 ms | 779.88 ms | 1131.02 / 1178.81 ms |

CLI 1.5 s reconstruction 1121 ms processing plus ~437 ms initialization.
Faster than the length of a complete offline clip does not imply real-time
contextual streaming. The existing 24 kHz filter emits every 106.667 ms;
even the smallest above window exceeds that deadline. No OBS callback or
streaming stability claim for DAC44.

Initial NVIDIA driver/library mismatch on this machine: loaded kernel 615.71.09,
NVML 620.73, nvidia-smi failed, Vulkan enumeration exposed AMD iGPU
and llvmpipe only. No GPU inference was attempted through a silent
fallback or driver changes. Next: restore NVIDIA runtime coherency,
qualify explicit GPU provider (FP32 and separately INT8), benchmark
contextual overlap/seams and deadlines with actual audio, then adopt
the existing bounded worker protocol with explicit delay/dry fallback.
No GPU real-time claim, no live filter registration, no cloud use.
The following checkpoint supersedes the initial GPU availability limitation.

## CUDA and contextual reconstruction checkpoint (2026-12-02)

After the owner's reboot, both kernel and userspace reported NVIDIA
620.73.04; RTX 2070 SUPER was visible to CUDA and Vulkan. Native C++
uses the already cached ONNX Runtime GPU 1.23.2 wheel's shared library
and the 1.17.1 C API headers; the compatible API was exercised in actual
tests. cuDNN 9.10.2.21 (CUDA 12) was provisioned into a private directory,
not system-installed. The wheel lacked the libonnxruntime.so.1 SONAME
symlink, so a private runtime directory links the existing wheel files
and supplies that name. No shared library cache or system driver changes.

CPU remains default. Explicit --cuda rejects a CPU-only SDK and reports
provider initialization failure rather than retrying a CPU-only session.
CUDA options: device 0, heuristic convolution search, TF32 disabled,
2 GiB arena limit per session (not a total device-memory cap). The actual
provider profile establishes CUDA execution on this pinned graph, not
on all future models. Small encoder shape nodes intentionally execute
on CPU. The GPU build's opt-in placement test verifies actual events
for encoder/RVQ/decoder/reference and rejects CPU heavy convolution or
matrix kernels.

Real model parity: 288/288 identical token IDs for the harmonic fixture;
same-code projected latent MSE 0, decoded CPU/CUDA MSE 5.04e-15,
split-vs-original CUDA decoder MSE 0. CPU/CUDA CLI tests additionally
reconstruct 1.5 s speech/music, verify exact archive roundtrip within
each provider, fractional codebook controls, freeze and morph.

Warm FP32 reconstruction, 5 runs per shape, one prewarm, RTX 2070 SUPER:

| Input duration | CPU median | CUDA median / max |
| --- | --- | --- |
| 185.76 ms | 135.05 ms | 29.28 / 33.84 ms |
| 371.52 ms | 272.25 ms | 44.63 / 46.35 ms |
| 743.04 ms | 516.53 ms | 78.22 / 79.94 ms |
| 1486.08 ms | 1131.02 ms | 144.11 / 146.25 ms |

The new offline stream command reconstructs absolute-time fixed windows
of 36 codec frames: 12 left context, 8 emitted, 4 overlap, 12 right
context. Smoothstep stitching blends the retained previous tail at the
same sample indices. End padding and final crop preserve exact input
length, including partial codec hops. Identity converter checks cover
short inputs, partial hops and multiple blocks. It does not expose live
morph/freeze, packet transport, resampling, or OBS callback functionality.

Real CUDA contextual qualification (1.5 s each, 17 windows per clip,
prewarmed exact window shape):

| Fixture | Independent chunk MSE vs full decode | Contextual MSE | Median / max |
| --- | --- | --- | --- |
| Synthetic speech | .000382188 | .0000049917 | 48.34 / 51.58 ms |
| Generated music | .000204222 | .0000229436 | 49.54 / 56.26 ms |

Identity MSE 0. Errors are relative to the full neural reconstruction,
not to the original audio or a subjective perceptual rating. These
34 measured windows meet the nominal 92.88 ms emitted-hop deadline,
but the separate cold offline CLI run had a 239.41 ms maximum; prewarm
the precise window and quality/control configurations before any
live use. Each window needs 185.76 ms future context beyond its emitted
interval and the first window consumes 278.64 ms of input before
inference. Actual streaming latency includes processing and buffering.
No sustained concurrent GPU load or real OBS callback test here.

### Reproduce and use

Local SDK and model paths are the earlier section's `ort` and `root`.
Existing GPU wheel directory on this machine:

```sh
rt="$HOME/loam/.cache/sound-onnx-gpu-20261122/target/onnxruntime/capi"
# If needed, install the CUDA 12 cuDNN dependency only into this workbench.
uv pip install --python 3.12 --target "$root/cuda-deps" --no-deps 'nvidia-cudnn-cu12==9.10.2.21'
mkdir -p "$root/cuda-runtime"
for f in "$rt"/libonnxruntime.so.1.23.2 "$rt"/libonnxruntime_providers_shared.so "$rt"/libonnxruntime_providers_cuda.so; do
  ln -s "$f" "$root/cuda-runtime/$(basename "$f")"
done
ln -s libonnxruntime.so.1.23.2 "$root/cuda-runtime/libonnxruntime.so.1"
# Run in a dedicated shell; do not export this in system or login config.
export LD_LIBRARY_PATH="$root/cuda-runtime:$root/cuda-deps/nvidia/cudnn/lib"
cmake -S tools/dac44 -B "$root/cuda-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSOUND_DAC44_ORT_DIR="$ort" -DORT_LIBRARY="$rt/libonnxruntime.so.1.23.2" \
  -DSOUND_DAC44_MODEL_DIR="$root" -DSOUND_DAC44_CUDA_TESTS=ON \
  -DSOUND_DAC44_SPEECH="$HOME/loam/.cache/codec-cpp-v010-qualification/dac-input.wav"
cmake --build "$root/cuda-build" -j2
ctest --test-dir "$root/cuda-build" --output-on-failure
"$root/cuda-build/benchmark-dac44" "$root" cuda
"$root/cuda-build/sound-dac44-lab" --cuda stream "$root" input.f32 streamed.f32 9
```

Local installed commands: `sound-dac44-lab` (CPU), and
`sound-dac44-lab-cuda` (explicit CUDA with scoped runtime search).
Same subcommands and file geometry. The CUDA command's libraries depend
on the above cached runtime directories; deleting them breaks the
launcher and should not be treated as an implicit CPU fallback.

The subsequent native OBS checkpoint (see linked filter documentation) isolates this backend in the worker process. Original planned qualification:
use a continuous 48 kHz <-> 44.1 kHz resampler with preserved rational
sample-clock phase (do not independently round each host hop), prewarm,
bound queues, align delayed dry, expose worker telemetry and latency,
and test underrun, discontinuity, resource contention, recovery and
actual host output. No 44.1 kHz-only restriction disguised as 48 kHz
support. INT8 remains unqualified. Existing speech DAC and OBS binaries
were not modified by this offline upgrade; see the separate filter checkpoint for the later combined build.
