# Native local translation

The optional translation stage belongs to the existing **lll.sound STT**
filter, not a separate plugin or service. It translates completed text
phrases while preserving the original transcript and caption output.
Enable Local translation, choose a local converted M2M-100 model
directory, select CPU or required CUDA and source/target language codes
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
