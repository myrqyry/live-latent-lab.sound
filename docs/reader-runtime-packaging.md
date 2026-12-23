# Packaged local speech reader

The Linux x86_64 CPU candidate supplies a relocatable CPython 3.12.13
interpreter and exact, hash-locked wheel dependencies. The builder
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
arbitrary Piper voices. For sanoTTS, the separate pinned voice folders live under sanotts/ as described in [voice setup](sanotts.md). The package stages current project-owned worker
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

## OBS-managed shared reader

Select Kokoro, Piper, [sanoTTS](sanotts.md), packaged Soprano, native Kokoro, native Turbo, explicitly provisioned Moshi or Zonos3 and set **Local model directory** to the directory
containing the engine's existing model layout above. OBS automatically
starts the installed CPU reader in a private owner-only socket directory.
The standard package needs a local model directory, and does not fall
back to an external socket when the directory or helper is missing. No cloud fallback is introduced.

Synthesis and lease threads share one child for each canonical model
directory. The process stays owned while a source retains the session;
existing model lease/TTL policies control model residency. A directory
change invalidates outstanding speech and releases leases on the old
route. Destroying the last participating source releases and reaps the
child. A parent-process watcher avoids tying a shared reader's lifetime
to the first source's spawning thread. If the child exits unexpectedly,
the shared session is invalidated and active sources reacquire one new
worker. Abrupt host-exit cleanup remains a separate qualification gate.

    SOUND_TEST_MANAGED_READER=1 bash tests/verify-staged-reader-runtime.sh build /models/reader

The installed acceptance runs both engine orders, creates a second
source using the other engine, requires exactly one startup marker and
matching child PIDs, speaks through both sources, removes one and
verifies the survivor still speaks, then verifies the last child is
reaped. The blank-directory external mode also passes the original
real speech acceptance. The model-free CI recovery test terminates a
test-owned shared child, verifies both sources observe the replacement PID,
requires additional nonzero audio, and verifies that the children are reaped.
An opt-in real Piper test uses the same OBS probe and the local production
worker with an existing compatible Python environment and model directory:

    bash tests/verify-tts-managed-recovery.sh /path/to/TTS-enabled-module.so \
      /path/to/python /models/reader

The real test verifies CPU provider selection before and after restart
and uses a temporary isolated model alias and OBS configuration. It does
not provision a runtime, download models, or test the full installed package.
Live model-directory switching, unexpected worker death with other actual
inference engines, and full Sound regression coverage remain unqualified.

The optional [Soprano CPU runtime pack](native-codec-cpp.md#packaged-cpu-reader) adds the pinned codec.cpp release to the same reader.

## Native GGUF speech runtime candidates

The optional native packs preserve separate audio.cpp processes.
Configure the existing reader build with:

    -DSOUND_READER_AUDIOCPP_SOURCE=/builder/audio.cpp
    -DSOUND_READER_NATIVE_TURBO_LIBRARY=/builder/turbo/libaudiocpp.so.0.1.0
    -DSOUND_READER_NATIVE_KOKORO_LIBRARY=/builder/kokoro/libaudiocpp.so.0.1.0
    -DSOUND_READER_NATIVE_CUDA_ROOT=/builder/cuda-12.9

The source repository must contain db1869d0d53c7839b79cf7c1a16d36cc20102307;
the configure step extracts the dependency license files directly from
that revision. The two exact previously qualified library digests are
checked. Turbo is CPU-only; Kokoro is CUDA SM75 (Turing) and stages the
three pinned CUDA userspace libraries and their EULA, not the driver.
Turbo may be packaged independently without any CUDA toolkit.
These are builder inputs, never runtime settings. Rebuilding or expanding
the supported architecture set requires separate qualification.

In the same user-owned model directory, use these layouts:

    native-kokoro/kokoro-82m-q8_0.gguf
    native-turbo/chatterbox-turbo-q8_0.gguf

Only configured runtime packs with the corresponding model present
are enabled by the reader. The existing model size/checksum validation
remains in force; missing models do not block other engines. Explicit
legacy runtime arguments are not mixed with packaged configuration.
Native child library resolution uses its own runtime directory. No
native audio.cpp or GGML library is loaded into OBS or the shared Python
reader. Blank model directory preserves the external reader contract.

    SOUND_TEST_MANAGED_READER=1 SOUND_TEST_MANAGED_NATIVE_SPEECH=1 bash tests/verify-staged-reader-runtime.sh build /models/reader

The candidate retains the upstream source notices and CUDA EULA,
but redistribution review (including GPL compatibility and any
additional transitive notices) remains a gate. Source rebuild, GPU
architectures other than SM75, alternate models, real-time Turbo
performance and abrupt nested child cleanup are not established.

The optional [Zonos3 native CUDA pack](zonos3-tts.md#managed-runtime-package) uses the same model directory and shared reader, with separately qualified GGML libraries.

The optional [Bark CUDA-hybrid pack](native-bark.md#managed-runtime-package)
uses the same packaged interpreter and model directory, but a dedicated
service shared by Bark sources only. Its resident child and 30-second
idle eviction remain independent of reader model leases.

Optional [Scylla V2 and V4 runtime packs](scylla-tts.md#relocatable-runtime-package-candidate) reuse the private interpreter with separate dependency trees. A configured Scylla source owns its generation-specific service; Voice Explorer selects that source to share its managed route.

The [Spectral local-only runtime candidate](spectral-tts.md#local-only-managed-runtime-candidate)
shares a dedicated service between the speech and Vocal Synth sources.
The optional builder source input is rejected in CI because renderer
redistribution rights have not been established.

The [independent Nano CUDA runtime](nano-runtime-packaging.md) has
a separate private interpreter and optional large CUDA dependency pack.
It does not require the CPU reader runtime.

## Remaining release gates

All wheel license files, third-party notices and CPython LICENSE are
retained in the candidate. This is not a complete redistribution audit:
review corresponding-source obligations for Piper, phonemizer, eSpeak,
soundfile and their native components, the exact standalone Python build
artifact provenance and transitive source notices. The eSpeak loader
wheel does not expose a distinct LICENSE in its metadata. No release or
redistribution is approved. A second clean host, full loader closure,
GPU providers, other TTS engines and platforms, and hosted CI acquisition
are not qualified here. No binary or model weights enter version control.

## Local-only Moshi candidate

See [Moshi qualification](native-moshi-preflight.md#sound-reader-integration).
The current reader can launch a separately provisioned patched Moshi
executable without adding GGML to OBS or the Python process. This is
not an automatically distributed runtime pack. Use the qualified
executable and adjacent libmoshi-loam.so in reader-runtime/moshi-native/,
with the qualified upstream library directory at moshi-native/runtime/.
The user's selected model directory must contain moshi/ with the
pinned model tree (Codes4Fun/ and kyutai/). Explicit external-reader
arguments remain supported. Ordinary native worker residency is capped at
four requests or 20 seconds idle, even with Keep warm selected. The
explicit paired Q4 route permits 16 requests with its updated worker.
Whole-utterance playback remains the default. The optional streaming
setting requires the updated native worker and reader; see the
[Moshi streaming qualification](native-moshi-preflight.md#incremental-pcm-playback).

### Explicit paired Moshi reader

See [paired OBS STT/TTS](native-moshi-preflight.md#paired-obs-stt-and-tts).
A locally staged reader can be selected in paired mode with the exact
qualified transformer-only TTS Q4 derivative at moshi/tts-q4-transformer.gguf
inside the selected reader assets directory. The managed reader and the
STT filter share one pressure lease, not a new service. The paired
reader is dedicated to Moshi and is separate from the ordinary reader
pool. Use the matched reader and native worker supporting the explicit
--pair-extended flag; an older paired worker refuses the new invocation
rather than silently ending after four requests. The 20-second idle and
39-second request deadlines, cold asset checks and admission are unchanged.
This is an experimental manual provisioning route, not a
redistributed or automatically downloaded model/runtime package.
