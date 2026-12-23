# sanoTTS local speech

The existing **Text to Speech** source includes **sanoTTS (local CPU)**.
It shares the automatically started packaged reader, input modes, speech
queue, model retention, generation invalidation, and Stop action with other
local speech backends. The shared reader lazily caches each of the four
qualified voices, with the existing backend lease controlling eviction. No internet connection, separately launched server,
GPU, or user Python installation is required to speak. The Linux x86_64
managed reader package includes the inference runtime.

Select **Local model directory** (the same parent directory used by Piper
or Kokoro) and choose the installed voice:

| Voice | Folder inside model directory | Inference |
| --- | --- | --- |
| HFC Tiny · 26K native | `sanotts/en-hfc-26k/` | C99, 53,254-byte checkpoint |
| HFC Nano · English | `sanotts/en-hfc-nano/` | NumPy DSP, 110K-class |
| Heart Nano · English | `sanotts/heartnano-f16/` | NumPy DSP, 104K-class |
| Heart · English | `sanotts/heart-dsp/` | NumPy DSP, 888K-class |

Acquire each selected folder from the [publisher's pinned model revision](https://huggingface.co/ampixa/sanoTTS/tree/7c78916f93f05b7c2252dd540a5354d0d96fcfa5).
Keep all files in its folder, including metadata, the phoneme configuration
where present, decoder and offsets files. The reader validates exact byte
counts and SHA-256 hashes for the qualified release. Missing, incompatible,
or corrupt files fail closed. Models are not fetched or bundled by Sound;
the publisher identifies their license as GPL-3.0. Users should review the
model card and applicable terms. The runtime is pinned to sanoTTS 0.7.1.
The Tiny C runtime is MIT-licensed, with its source and notice in
`third_party/sanotts/`. Nano/Heart use the pinned Python implementation,
rather than claiming the Tiny native runtime supports their graph.

**Phoneme length scale** is 0.5–2.0 (1.0 uses the learned timing). A lower
value speaks faster. Every voice returns 24 kHz mono PCM; the existing
speech source clocks playback. HFC uses the packaged Piper 1.8
phonemizer; Heart uses the local English lexicon and OOV G2P. The source
splits long text into bounded chunks, and the worker rejects malformed,
silent, or oversized output. Tiny synthesizes through a callback with a
bounded arena; all voices cancel when the request owner disconnects and
the source discards stale output when stopped.

For builders, use the ordinary [managed reader packaging workflow](reader-runtime-packaging.md).
The hash-lock installs the inference wheel; CMake compiles and stages the
MIT C inference library with the worker. The runtime wheel includes its
English G2P data; separate speech voice checkpoints do not ship in the package.

Real packaged verification (with all four voice folders in the selected library):

    SOUND_TEST_MANAGED_READER=1 SOUND_TEST_MANAGED_SANOTTS=1 \
      bash tests/verify-staged-reader-runtime.sh build /models/reader

The test exercises real audible PCM, length-scale changes, malformed and
missing files, Stop, source sharing, local plugin tickets, worker failure
recovery and reaping the owned process.
