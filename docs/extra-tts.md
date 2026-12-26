# Kitten TTS 2 and MOSS TTS Nano

Both are optional local-only Linux x86_64 experimental backends in **lll.sound
TTS**. They use the same local speech input, queue, test voice, Speak, Stop,
voice selector and OBS mix as the other Sound engines. No new source,
network listener, user-started helper, automatic model download or fallback.

## User setup

1. Install a Sound build with the optional local extra speech runtime pack.
   Builds without it list the engines as unavailable.
2. Set **Local model directory** to the parent of the qualified model folders.
   The model directory can contain links to the existing local models:

   ```
   TTS/
     kitten2/
       config.json
       cpp/model-tq2_1.gguf
       cpp/student_w4/decoder.pt
       cpp/student_w4/voices.json
     moss/
       MOSS-TTS-Nano-100M-ONNX/
       MOSS-Audio-Tokenizer-Nano-ONNX/
   ```

   The qualified Kitten tree is the upstream [KittenML Kitten TTS 2](https://huggingface.co/KittenML/kitten-tts-2)
   native cache root, with the student_w4 decoder. MOSS uses the paired
   [TTS graph](https://huggingface.co/OpenMOSS-Team/MOSS-TTS-Nano-100M-ONNX)
   and [audio tokenizer](https://huggingface.co/OpenMOSS-Team/MOSS-Audio-Tokenizer-Nano-ONNX).
   See the exact sizes and SHA-256 pins in
   [model-pins.json](../tools/extra-tts/model-pins.json). Incompatible or
   missing files fail closed rather than switching a voice or provider.
3. Choose **Kitten TTS 2 (local CPU, experimental)** or **MOSS TTS Nano
   (local ONNX CPU, experimental)**. Select a voice, type a short phrase,
   and press **Test voice (on source output)**. The shared model root is
   reused if already configured. Test speech is audible in the normal
   OBS mix, not a private preview.

Kitten exposes Bruno, Bella, Jasper, Luna, Rosie, Hugo, Kiki and Leo, a
stable/expressive sampling preset, and a bounded generation seed. MOSS
exposes Ava, Bella, Adam and Nathan and a bounded seed. The whole utterance
is generated before it is played. The reader splits at 128 UTF-8 bytes,
checks exact model identities once per unchanged artifact, and bounds model
generation and payloads. This is not a low-latency streaming or reference
voice-cloning feature. Kitten runs a native child per chunk; retention only
keeps validated artifact identities, not a resident neural model. MOSS
reuses the CPU ONNX sessions via the existing retention policy.

## Reproduce the builder-provisioned runtime

With a previously built, qualified Linux Kitten C++ checkout and a MOSS
checkout with its local Python environment containing SentencePiece 0.2.2:

```sh
python3 tools/build-extra-tts-pack.py /path/to/kitten-tts-2-cpp /path/to/MOSS-TTS-Nano /new/extra-tts-pack
```

The offline builder pins the upstream Kitten main source and MOSS ONNX
runtime source. It recompiles the Kitten CLI with a bounded private-file
input option (not the text on the process command line), copies only the
already compiled dependency closure and grammar data, rewrites library
search paths for relocation and includes upstream license metadata.
No original checkout or model cache is modified. MOSS uses the upstream
CPU-only ONNX graph runtime directly, avoiding an unnecessary Torch/CUDA
dependency; SentencePiece is staged alongside it. The completed local pack
contains no voice/model weights. It has a full content hash inventory.
Configure Sound with the usual builder-provisioned reader:

```sh
cmake -S . -B build -DSOUND_EFFECTS=tts \
    -DSOUND_READER_RUNTIME_DIR=/qualified/reader-runtime \
    -DSOUND_READER_EXTRA_TTS_PACK=/new/extra-tts-pack
cmake --build build
```

A full Sound build may enable the same option. The plugin-owned private
reader launches automatically with the selected assets, off the audio
thread. The extra pack is deliberately local-only and CMake refuses it
under hosted CI pending independent build, license and redistribution
review for all dependencies. Model terms remain separate from software
terms, and users should use models for which they have the necessary rights.

## Acceptance

Run `python3 tests/verify-extra-tts.py` for settings, missing pack,
voice/text limits and pinned-artifact corruption checks. The production
OBS test `tests/verify-tts-obs.cpp` accepts `kitten2 Luna` and
`moss Ava` with `SOUND_TEST_MANAGED_READER_ASSETS` set to the actual
qualified assets. It checks the real property pickers, shared automatically
started worker, finite timestamped audio, voice switch, stop during
generation, subsequent successful speech and worker reaping. Observed
results apply to the individually exercised CPU paths, not all voice
identities or real-time throughput.

### Local qualification (2026-12-26)

- All eight Kitten and four MOSS built-in voices produced finite, audible
  mono PCM through the actual installed reader. Short-phrase wall time
  on the Ryzen 7 host: Kitten 6.16–15.92 seconds; MOSS 0.76–3.85 seconds.
  These are cold/warm mixed-host observations, not real-time guarantees.
- Both engines passed the full installed libobs playback test, including
  source properties, voice change, cancellation, speech after cancellation,
  forced failure of the fixture-owned reader, automatic restart, speech
  after restart, and final reaping. Four completed requests, zero failed
  requests and zero invalid samples per engine. The source captured
  126,688 Kitten frames and 119,040 MOSS frames on the first request at
  48 kHz.
- The 17-effect build retained all 20 registered source/filter IDs.
  The parallel CTest pass initially missed the existing DAC44 live
  warm-up threshold (87.936 ms vs 75 ms); its unchanged isolated retry
  passed. All 20 cases therefore passed at least once; no latency
  acceptance threshold was relaxed. All four sanoTTS regression voices
  and existing retention/device tests passed.
- Package contents verified against 102 local runtime hashes, weights
  linked rather than copied. Installed module SHA-256
  `fd176db6c9536138c173f18c1892d47c15c6ebba8cb61f655a8a46946a4921ab`.
  Tested in a disposable isolated OBS instance; no production scene or
  active-profile speech was changed. The host's previous module and
  worker sources are preserved in a local rollback directory.
