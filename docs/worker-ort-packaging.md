# Isolated ONNX worker runtime package

The Linux x86_64 CPU candidate for CREPE and Neural Resonator uses the
official [ONNX Runtime 1.17.1 CPU SDK](https://github.com/microsoft/onnxruntime/releases/tag/v1.17.1).
The builder supplies its extracted root; users supply model files only.
The installed workers each have their own pinned SONAME library next to
the executable with a relative $ORIGIN runpath. This deliberately keeps
ORT out of the OBS process and avoids dependency collisions between
workers. The library, upstream LICENSE, ThirdPartyNotices.txt and
Privacy.md are SHA-256 checked at configuration and in the staged test.
The official privacy notice describes platform telemetry (implemented
only on Windows at the time of this distribution); no network behavior
audit was performed.

Build candidate:

    cmake -S . -B build -G Ninja \
      -DSOUND_EFFECTS='crepe;neural_resonator' -DSOUND_EXPERIMENTAL=ON \
      -DSOUND_WORKER_ORT_CPU_ROOT=/builder/onnxruntime-linux-x64-1.17.1 \
      -DOBS_PLUGIN_DESTINATION=bin/64bit -DOBS_DATA_DESTINATION=data
    cmake --build build
    bash tests/verify-staged-ort-workers.sh build /models/crepe.onnx both /models/resonator

The acceptance script requires existing local real model files, libobs
development headers and Xvfb. It clears LD_LIBRARY_PATH and uses a fresh
home/config/cache, checks installed library resolution and notices, then
runs real OBS pitch and resonator tests without helper overrides. It
rejects any staged ONNX model. The CPU package does not advertise CUDA.
Existing explicit saved device/helper settings are not silently changed;
a conflicting developer SDK configuration fails configuration. The
original explicit SDK options still support developer testing.

Local evidence: real CREPE tiny at 44.1 and 48 kHz yielded 220.64,
440.111 and 878.512 Hz; silence unvoiced, stereo dry passthrough,
expiry, disable and recovery passed. Pinned upstream Neural Resonator
weights were exported using the maintained exporter (Torch 2.6.0,
ONNX 1.17.0, ORT 1.22.1); 12 parity cases passed, max error
2.265e-6. The installed 1.17.1 runtime passed actual coefficient-bank
changes, independent stereo, strike, zero-mix dry output and invalid
geometry bypass.

This is a CPU package qualification on one Linux host, not a complete
Sound release. CI acquisition, archive/header provenance, independent
host validation, GPU providers, additional platforms and all other
workers remain separate work. No model weights or runtime binaries
are added to version control.
