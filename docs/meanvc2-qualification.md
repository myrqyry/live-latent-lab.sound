# Experimental MeanVC2 qualification

The existing Linux experimental bridge remains a separately registered
effect. The packaged sidecar uses a dedicated builder-provisioned audio.cpp C ABI runtime;
the OBS module itself does not link that runtime.

Use local, authorized source and reference speech, and a checkpoint you
are entitled to use. No model is automatically downloaded. Runtime provisioning is a package build responsibility.

## Runtime packaging

The Linux experimental MeanVC2 effect now requires a builder-provisioned
runtime unless explicitly configured with the developer-only
`SOUND_MEANVC2_EXTERNAL_ONLY=ON` option. Use the pinned source checkout
and the build helper:

    bash tools/build-meanvc2-runtime.sh /path/to/audio.cpp /path/to/runtime-build

Pass its reported SOUND_MEANVC2_AUDIOCPP_ROOT and
SOUND_MEANVC2_AUDIOCPP_LIBRARY as CMake cache inputs when selecting
meanvc2_bridge. The install includes sound-meanvc2-native, libaudiocpp.so.0
and the upstream dependency notices under data/meanvc2-native. The
helper resolves the private library using $ORIGIN; OBS does not load it
in-process. The dedicated CPU build disables host-native compilation;
the tested x86_64 build still requires AVX2, FMA and F16C.
The installed-package regression deliberately clears LD_LIBRARY_PATH
and verifies the actual staged binary, real speech conversion and safe
missing-sidecar behavior. No model or audio files ship.

The source and build are builder inputs, not user installation steps.
The installed source now manages the packaged helper automatically.
Select an input audio source, a compatible GGUF checkpoint and a local
reference recording (PCM16 mono/stereo WAV, 8–48 kHz, up to 120 seconds).
Leave the external socket override empty. The helper reads, mixes and
resamples the WAV to 16 kHz in its own process; no decoder executable,
temporary PCM recording or Python runtime is required. The reference
must be non-silent and used with appropriate authorization. The original
audio source is unchanged; configure OBS mixer routing independently.

The worker owns a private Unix socket and child PID, drops queued audio
at cold-start completion, and reaps the child on changes or removal.
Startup is cancellable and bounded to 60 seconds. Failed startup and
disconnects remain silent without automatic restart storms. Linux
parent-death handling kills the child if the spawning thread dies;
temporary directory cleanup after abrupt host termination is not
qualified. Existing explicitly configured sockets retain the legacy
external-service behavior. The status procedure exposes idle/loading/
ready/unavailable and the managed child PID for diagnostics.

The real installed-package test verifies normal managed conversion,
invalid reference rejection, startup cancellation, process reaping and
the legacy external path. CPU latency on live microphones, natural
voice fidelity, additional recording formats and broader architectures
remain unqualified. The source still requires OBS audio at 48 kHz.
Hosted CI acquisition and second-host validation are pending. The
upstream notices are preserved; complete source-origin and redistribution
review remains independent.

## Reproduce

Build a compatible audio.cpp checkout (qualified revision 26b8927)
with CMake and these settings:

    -DAUDIOCPP_BUILD_C_API=ON
    -DAUDIOCPP_MODEL_SET=custom
    -DAUDIOCPP_MODELS=meanvc2
    -DAUDIOCPP_DEPLOYMENT_BUILD=ON
    -DENGINE_ENABLE_CUDA=OFF
    -DENGINE_ENABLE_NATIVE_CPU=OFF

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
