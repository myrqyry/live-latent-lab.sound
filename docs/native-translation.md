# Native local translation

The optional translation stage belongs to the existing **lll.sound STT**
filter, not a separate plugin or service. It translates completed text
phrases while preserving the original transcript and caption output.
Enable Local translation, choose a local converted M2M-100 model
directory or optional Hy-MT3 GGUF file, select CPU or required CUDA and source/target language codes
(e.g. en, es, ja, fr), and optionally select a distinct OBS text source.
Source language describes the transcript (including English if Whisper
audio-to-English translation is enabled). No automatic language detection
is implemented by this stage.

The model picker uses Sound's existing shared model folder preference.
Choose a trusted local CTranslate2 directory with model.bin, config.json,
shared_vocabulary.json and sentencepiece.bpe.model. Model weights are not
bundled. The tested INT8 conversion is
[gn64/M2M100_418M_CTranslate2](https://huggingface.co/gn64/M2M100_418M_CTranslate2/tree/18e406c615ef2991fa74d53734bf66b0a6b10cb4),
based on [facebook/m2m100_418M](https://huggingface.co/facebook/m2m100_418M)
(MIT). Validate rights and provenance of other converted checkpoints.
No Polyglot implementation was copied.

## Runtime

CTranslate2 4.8.5 and SentencePiece 0.2.0 are used through native C++
APIs. The single module-wide worker owns one resident model and serially
handles translation requests for STT filters. Same model/device requests
reuse the session; switching model/device reloads it. The bounded FIFO
accepts eight queued requests globally and four pending results per
filter; overflow is counted. Model unload follows 30 seconds idle.
Inference is never executed or awaited on an audio/video callback or
the recognition worker. The STT worker polls pending futures at most
every 20 ms when otherwise idle; caption expiry uses its deadline.
Cancellation suppresses queued and obsolete results, but does not
preempt a CTranslate2 decoding call already executing. Settings changes,
disable/detach and audio discontinuities invalidate old results. A
separate native UI task routes translation to the selected text source.
No networking, Python, worker process or implicit CUDA-to-CPU fallback.

For a compatible native Linux SDK, supply
`-DSOUND_TRANSLATION_SDK_ROOT=/path/to/sdk` when configuring the existing
STT profile. The SDK contains matched CT2 and SentencePiece headers in
include/, lib/libctranslate2.so.4, lib/libsentencepiece.so.0, and license
notices under licenses/. The libraries stage beside the OBS module.
The locally tested CUDA build targets SM75 with CUDA 12.9, Ruy and compiler
OpenMP. It requires the compatible CUDA libraries on the host, including
when CPU compute is selected. A separate CPU-only portable build and
other GPU architectures/platforms are not yet qualified. Technical staging
is not a redistribution approval. The default profile does not link CT2
or expose the optional stage.

Native procedure on an STT filter:
`sound_translation_read_v1(out string status, out string text, out string error, out bool available, out int sequence, out int dropped)`.
The sequence matches the corresponding original STT final. Reads do not
consume results or invoke inference; call from a control/worker path,
not the real-time audio callback. The translation output expires with
the caption hold setting. Existing raw transcript procedures are unchanged.

## Qualification

- Native CPU INT8/FP32 and CUDA INT8/FP16: en→es, es→en, en→ja,
  es→fr, unsupported language, malformed UTF-8, size bound, same-language
  identity, missing model and resident reuse.
- Native engine limits: 8192 UTF-8 input bytes, 510 SentencePiece input
  tokens (plus language prefix and EOS), 256 generated tokens,
  beam size 2. Language tokens verified against loaded vocabulary.
- Test fixtures are examples, not a comprehensive translation-quality
  benchmark. A short English greeting was mistranslated in the exploratory
  probe; higher-quality models still need qualification.
- Other models including Marian and MADLAD-400, standalone text translation,
  direct OCR, translated TTS and multilingual fanout are future integration
  work, not exposed as working modes.

## Optional Hy-MT3 GGUF backend

The same bounded worker can now select Hy-MT3 instead of M2M-100.
Select **Hy-MT3 (GGUF)** under Translation engine, browse for the model,
and select CPU or required CUDA. Each backend keeps its own saved model
path; changing backend or model cancels obsolete results without
reloading STT. Both engines share the one-model residency limit.

The tested official [Tencent Hy-MT3 1.8B Q4_K_M](https://huggingface.co/tencent/Hy-MT3-1.8B-GGUF/tree/02969629feae5b30a9c084179517a5de188f8862)
is Apache-2.0, 1,348,432,160 bytes, SHA256
`bae6e591103654ff43ef0de7d1492f6e6df1f955505f6bb2cc52e86fc399a942`
(matches the upstream LFS object). Q8_0 and larger models have not been
qualified. The current adapter maps 24 language codes to English
language names; the model's advertised 102 languages are not all exposed
yet. It uses the official single-turn chat delimiters, bounded 2048-token
context, 512-token output limit and deterministic greedy decoding.
It rejects malformed UTF-8, unsupported language codes, excess input and
incomplete output. The model does not run arbitrary tools.

Build the matched llama.cpp source at revision
`f2cc7282ce0042641df55e0e563b75e824e2b647` with shared libraries,
GGML_CUDA=ON, GGML_BACKEND_DL=OFF, and an appropriate CUDA architecture.
The local qualified build has SM75, CUDA 12.9, flash attention disabled.
Prepare the private runtime using:
```sh
tools/prepare-hymt-sdk.sh /path/to/llama.cpp /path/to/cuda-build /path/to/new-sdk
```
Then add `-DSOUND_HYMT_SDK_ROOT=/path/to/new-sdk` alongside the existing
translation SDK option. The preparation script copies (never modifies)
the existing runtime, isolates library SONAMEs and dependency names,
sets local RPATH and records hashes and licenses. A separate translation
unit keeps the incompatible GGML headers out of Whisper's compilation.
The module loads the isolated runtime locally with deep binding and
retains its mapping after releasing the model session. This prevents
ordinary SONAME collisions but is not a general isolation guarantee for
arbitrary third-party OBS plugins. No Python or external process.

Qualification: real native CPU and CUDA translation of five short
en/es/ja/fr fixtures; CUDA 33/33 layers offloaded, cold load 639 ms,
first request 147 ms, subsequent 77–96 ms. CPU 460–680 ms. Reported CUDA
model/KV/compute buffers 1281.11/128/257.98 MiB (not peak VRAM).
Actual OBS 48 kHz speech->Hy-MT3 Spanish caption lifecycle passed.
44.1 kHz test switched Hy-MT3 to M2M-100 with both model paths preserved,
raw STT unchanged, new translated identity output, mute/disable cleanup
and missing recognition-model recovery. This is not a broad translation
quality benchmark or simultaneous GPU-load qualification. CT2-only and
ordinary nontranslation builds compile; other platforms remain untested.
