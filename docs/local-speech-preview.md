# Local speech: first caption and first voice

Use the standard Sound installation for captions, voice, stems and
classification. It includes CPU speech runtimes but not model weights.
These steps use Linux x86_64 and OBS 32.2. Use trusted model files.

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

## Build and verify

Provide matched [Whisper CPU headers and libraries](stt-runtime-packaging.md)
with sibling library resolution and a [builder-provisioned reader](reader-runtime-packaging.md)
with the checked-in runtime lock. Acquire your own compatible model and voice
assets deliberately; do not put them in the package.

```sh
export SOUND_STT_WHISPER_INCLUDE=/builder/whisper/include
export SOUND_STT_RUNTIME_DIR=/builder/whisper-runtime
export SOUND_READER_RUNTIME_DIR=/builder/reader
cmake --preset public-linux
cmake --build --preset public-linux
tests/verify-local-speech-stage.sh build-public \
  /model-library/whisper-model.bin /model-library/reader /fixtures/jfk.wav
```

With the pinned MediaPipe wheel built into the module, set SOUND_YAMNET_MODEL to\nyour local YAMNet model to check automatic classifier setup in the same staging\nrun.\n\nSupply a fifth argument ending in `.tar.gz` to retain a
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
test, or qualification of every engine. Before distribution, review
the exact runtime dependencies and notices in the
[distribution inventory](distribution.md).
