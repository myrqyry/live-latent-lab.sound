# DAC44 Latent Lab — offline native neural audio workbench

This is a separate Linux command-line tool and reusable C++17 backend, not
an OBS real-time filter. It leaves the existing 24 kHz codec.cpp speech DAC
filter and all OBS source IDs and installations unchanged. It runs locally
on an explicitly selected CPU ONNX Runtime SDK, without PyTorch or a cloud
service. GPU qualification and a native OBS editor/worker are future steps.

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

NVIDIA driver/library mismatch on this machine: loaded kernel 615.71.09,
NVML 620.73, nvidia-smi failed, Vulkan enumeration exposed AMD iGPU
and llvmpipe only. No GPU inference was attempted through a silent
fallback or driver changes. Next: restore NVIDIA runtime coherency,
qualify explicit GPU provider (FP32 and separately INT8), benchmark
contextual overlap/seams and deadlines with actual audio, then adopt
the existing bounded worker protocol with explicit delay/dry fallback.
No GPU real-time claim, no live filter registration, no cloud use.
