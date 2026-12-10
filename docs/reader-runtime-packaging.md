# Packaged local Kokoro/Piper reader

The Linux x86_64 CPU candidate supplies a relocatable CPython 3.12.13
interpreter and 18 exact, hash-locked wheel dependencies. The builder
uses uv and the checked-in requirements lock. No model download, pip
installation, virtual environment, or user Python is required for
synthesis from the staged runtime.

Build and qualify:

    bash tools/build-reader-runtime.sh /builder/new-reader-pack
    cmake -S . -B build -G Ninja \
      -DSOUND_EFFECTS=tts -DSOUND_EXPERIMENTAL=ON \
      -DSOUND_READER_RUNTIME_DIR=/builder/new-reader-pack \
      -DOBS_PLUGIN_DESTINATION=bin/64bit -DOBS_DATA_DESTINATION=data
    cmake --build build
    bash tests/verify-staged-reader-runtime.sh build /models/reader

The model directory remains user-owned, with the existing layout:
kokoro/kokoro-v1.0.fp16.onnx, kokoro/voices-v1.0.bin,
piper/en_US-amy-low.onnx and piper/en_US-amy-low.onnx.json.
This is the existing English reader model contract, not support for
arbitrary Piper voices. The package stages current project-owned worker
sources, not stale copies of those sources in a provisioning cache.
It excludes ONNX examples and optional Hebrew/Arabic pronunciation
models from upstream wheels and does not package speech checkpoints.
The launcher resolves its own directory, clears Python and library
overrides, starts isolated Python with bytecode generation disabled,
and explicitly selects CPU. No cloud fallback is introduced.

The staged acceptance uses a fresh home and runtime directory, checks
that Python and the imported engines resolve inside the relocated
package, starts the installed helper in an owner-only socket directory,
and runs real OBS speech tests. Kokoro passed with 80864 audio frames
and Piper with 111312 frames; clocked playback, deduplication,
second utterance and cancellation passed. Both reported CPU execution.
The local provisioning tree is about 292 MiB before install exclusions.

## Remaining release gates

OBS currently still uses the existing reader socket contract. The test
starts the packaged reader explicitly; automatic service ownership and
user-facing model directory selection in OBS are not implemented by this
checkpoint. Keep external worker compatibility while integrating a
shared managed reader, so multiple speech sources retain their model
lease behavior.

All wheel license files, third-party notices and CPython LICENSE are
retained in the candidate. This is not a complete redistribution audit:
review corresponding-source obligations for Piper, phonemizer, eSpeak,
soundfile and their native components, the exact standalone Python build
artifact provenance and transitive source notices. The eSpeak loader
wheel does not expose a distinct LICENSE in its metadata. No release or
redistribution is approved. A second clean host, full loader closure,
GPU providers, other TTS engines and platforms, and hosted CI acquisition
are not qualified here. No binary or model weights enter version control.
