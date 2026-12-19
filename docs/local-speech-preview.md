# Local speech: first caption and first voice

The `local-linux-speech` preset is a local staging candidate for Linux
x86_64 and OBS 32.2. It selects STT, the managed Piper TTS path, and the
Sound Settings tab. This is separate from the model-free public YAMNet
archive and the expanded build. No voice model, runtime redistribution,
production installation, or release is implied by this profile.

## Try it in a clean OBS profile

- **First caption:** Add a **Text (FreeType 2)** source. Add the **lll.sound STT**
  audio filter to your microphone or a known speech source. Leave the
  recognizer on Whisper/CPU, select your trusted Whisper `.bin` model, and
  choose the text source under **Caption text source**. Speak a short
  phrase, then pause so the caption can finalize. A missing model leaves
  the microphone audio unchanged; use the filter’s status and select the
  correct model rather than starting anything outside OBS.
- **First voice:** Add **lll.sound TTS**. Select the directory that contains
  `piper/en_US-amy-low.onnx` and `piper/en_US-amy-low.onnx.json` under
  **Local model directory**. Make sure the source is active,
  then click **Test voice (on source output)**. This plays into the normal
  OBS mix, so rehearse with outputs off. OBS starts the packaged CPU
  reader. With no directory selected, the candidate does not try an
  external socket or send text to the cloud.
- Set **Settings → Live Latent Lab → lll.sound → Model library** to change
  where the pickers start. This sets a folder preference, not an active
  language model or voice.

This candidate does not replace an expanded install. Use an isolated OBS
installation and profile with only this Sound module loaded. A separate
profile alone does not isolate plugin binaries.

## Build and verify a local candidate

Provide matched [Whisper CPU headers and libraries](stt-runtime-packaging.md)
with sibling library resolution and a [builder-provisioned reader](reader-runtime-packaging.md)
with the checked-in runtime lock. Acquire your own compatible model and voice
assets deliberately; do not put them in the package.

```sh
export SOUND_STT_WHISPER_INCLUDE=/builder/whisper/include
export SOUND_STT_RUNTIME_DIR=/builder/whisper-runtime
export SOUND_READER_RUNTIME_DIR=/builder/reader
cmake --preset local-linux-speech
cmake --build --preset local-linux-speech
tests/verify-local-speech-stage.sh build-local-speech \
  /model-library/whisper-model.bin /model-library/reader /fixtures/jfk.wav
```

Supply an optional fifth argument ending in `.tar.gz` to retain a
verified package at a new local path. The verifier stages once, checks
the Whisper loader closure and absence of bundled models, exercises a fresh
Sound settings panel, runs actual captions at 44.1 and 48 kHz, and then
checks managed Piper audition, playback and cleanup in disposable profiles.
A fault-injection pass forces only the test-owned reader to exit and
checks that the same packaged reader restarts and speaks again. Normal OBS
profiles are not opened and no model is fetched. It needs libobs, an
installed matching Text (FreeType 2) module, Qt development headers,
Xvfb and FFmpeg for the test fixture, not for the operator to manually
start a worker.

The verifier exercises real libobs using a speech recording, generated
silence, and a Settings fixture. It is not a second-machine installation, a microphone listening
test, or an expanded-feature qualification. Before distribution, review
the exact runtime dependencies and notices in the
[distribution inventory](distribution.md).
