# Experimental MeanVC2 qualification

The existing Linux experimental bridge remains a separately registered
effect. The sidecar uses an externally built audio.cpp C ABI runtime;
the OBS module itself does not link that runtime.

Use local, authorized source and reference speech, and a checkpoint you
are entitled to use. No model or runtime is automatically downloaded.

## Reproduce

Build a compatible audio.cpp checkout (qualified revision 26b8927)
with CMake and these settings:

    -DAUDIOCPP_BUILD_C_API=ON
    -DAUDIOCPP_MODEL_SET=custom
    -DAUDIOCPP_MODELS=meanvc2
    -DAUDIOCPP_DEPLOYMENT_BUILD=ON
    -DENGINE_ENABLE_CUDA=OFF
    -DENGINE_ENABLE_NATIVE_CPU=ON

Build the shared C API library and supply explicit paths:

    export AUDIOCPP_ROOT=/path/to/audio.cpp
    export AUDIOCPP_LIBRARY=/path/to/build/bin/libaudiocpp.so
    export MEANVC2_GGUF=/path/to/meanvc2-120ms-40ms-q4_k.gguf
    export MEANVC2_SOURCE_WAV=/path/to/source.wav
    export MEANVC2_REFERENCE_WAV=/path/to/reference.wav
    tests/verify-meanvc2-sidecar-obs.sh

The test requires libobs development headers, a C/C++ toolchain, CMake,
Ninja, FFmpeg and Xvfb. It builds and stages an isolated experimental
module and does not edit or launch the installed OBS profile.

For the path-only CLI regression:

    python3 tests/verify-meanvc2-voice-cli.py

## Local evidence

Checkpoint: meanvc2-120ms-40ms-q4_k.gguf (342368032 bytes);
SHA-256: 29e0b2f519c96242a72632a471eb18f3f3a0f82d699274a40a2974fb196538aa.

- Existing stem-only runtime: refused unsupported MeanVC2 family.
- Dedicated CPU runtime: built successfully.
- Experimental module registration, absent-sidecar silence and refusal
  to remove an occupied socket path: passed.
- Real GGUF inference through sidecar, Unix socket and OBS source:
  285600 input frames, 281280 converted frames at 48 kHz (5.86 seconds),
  RMS 0.130621, peak 0.937957; integration test exit 0.

This verifies the recorded-fixture conversion path on one Linux machine,
not live microphone latency, voice fidelity, CUDA execution, or a complete
Sound release. The baseline remains unchanged.

## Distribution

The original Sound project code and its qualification tooling remain
under the repository license (GPL-3.0-or-later). The tested external
audio.cpp checkout carries Apache-2.0 terms. Model and speech-fixture
rights are separate; the checkpoint, runtime binary and recordings are
not included in this port, and no redistribution authorization is implied.
