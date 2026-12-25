# Standalone native speech recognition runtime

Linux x86_64 Sound package builders can set
`SOUND_STT_MEDIAPIPE_WHEEL` to the official pinned MediaPipe 1.2.3
wheel. The same original project-owned acquisition helper used by Sight
verifies the whole archive, C runtime, LICENSE and NOTICE before staging
them in bin/64bit/stt-runtime/mediapipe. Python is required only at build
time, not for recognition. No model is staged.

A fresh Sound installation discovers its packaged MediaPipe library
without installing Sight or configuring a library path. If the original
sibling Sight runtime exists it retains precedence, preserving the
previous shared-library behavior. Explicit saved runtime paths are
preserved as developer overrides. A configured [shared MediaPipe path](plugin-settings.md#shared-runtime-dependencies)
takes precedence for Parakeet and YAMNet on their next source update or
creation, without overwriting scene settings. Simultaneous independent copies and
mixed-version Sight/Sound installations have not been qualified.

The existing Whisper runtime directory and matched headers are still
builder inputs. The staged test checks that Whisper and its GGML
dependencies resolve within the package without LD_LIBRARY_PATH, and
then exercises actual 48 kHz Parakeet-to-Whisper-to-Parakeet recognition
in an isolated configuration with no sibling Sight package. The local
test reused the previously qualified Whisper CPU runtime; a new source
build and automated hosted acquisition are not part of this checkpoint.

    cmake -S . -B build -G Ninja \
      -DSOUND_EFFECTS=stt -DSOUND_EXPERIMENTAL=ON \
      -DSOUND_STT_WHISPER_INCLUDE=/builder/whisper/include \
      -DSOUND_STT_RUNTIME_DIR=/builder/whisper-runtime \
      -DSOUND_STT_MEDIAPIPE_WHEEL=/builder/mediapipe-1.2.3-py3-none-manylinux_2_28_x86_64.whl \
      -DOBS_PLUGIN_DESTINATION=bin/64bit -DOBS_DATA_DESTINATION=data
    cmake --build build
    bash tests/verify-staged-stt-runtime.sh build /models/whisper.bin /models/parakeet.litertlm /fixtures/jfk.wav

The acquisition helper rejects changed archive or member digests and
unexpected existing pack inventory. The staged test verifies runtime
and notice hashes, loader closure, actual speech, caption routing,
silence, hot updates, disabled and missing model behavior, and switching
backends while retaining both model selections. Local CPU cold Parakeet
load was 18.819 s (functional deadline 20 s, missed 10 s target);
subsequent model loads were 526 and 349 ms, and Whisper loaded in
7.034 s. Actual Parakeet inference reported 755 ms.

The publisher's Apache 2.0 LICENSE and NOTICE ship intact. The NOTICE
discloses usage/performance metrics and consent responsibilities; privacy
review and distribution approval remain necessary. No zero-telemetry
claim is made. This is a local Linux CPU package qualification only,
not a release authorization. GPU, mixed Sight/Sound runtime versions,
other platforms, hosted CI, Nemotron, Zipformer and synthesis packaging
remain separate qualifications.

## Explicit local Moshi recognition

The [experimental Moshi STT backend](native-moshi-preflight.md#obs-stt-filter-integration)
uses a separately built native executable and private inherited socket.
The OBS plugin does not link its GGML runtime. Select the local model
root, qualified STT executable and release library directory in the
STT filter. The current standalone package does not bundle or download
these artifacts. CUDA0 only, no fallback; disable the filter to unload.
Ordinary workers retain exclusive GPU admission. The explicitly selected
[paired Q4 mode](native-moshi-preflight.md#paired-obs-stt-and-tts) shares
one reservation with a paired managed reader. Do not claim PersonaPlex
or conversational duplex support from this recognizer.

## VibeASR / BitNet CPU recognition

The [VibeASR runtime](vibeasr.md) is a plugin-owned process using a private framed socket and anonymous PCM memory. A builder can stage its qualified executable and provenance with `SOUND_STT_VIBEASR_RUNTIME_DIR`; the STT engine is part of the ordinary Linux filter either way. Without a bundled worker, select the matching runtime in the shared Settings page. No user-managed service or automatic model download is required.
