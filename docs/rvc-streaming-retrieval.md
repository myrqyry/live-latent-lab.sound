# Native feature retrieval for streaming RVC

2026-12-05. Separate opt-in source candidate: fixed 50% retrieval blend,
FCPE pitch and the qualified fixed session dimensions, using the existing
split ONNX RVS1 worker and OBS adapter. The standard RMVPE helper remains
unchanged for ordinary packages. No additional neural runtime or Python
inference, no GPU bridge combination, no callback changes, no new
protocol fields, and no automatic download or fallback.

## Mechanism and bounded format

Inspected the existing local RVC real-time implementation
(`droplette-voice-lab/upstream/rvc/infer/rtrvc.py`) for its eight-neighbor
inverse squared L2-score weighting, and the local Apache-2.0 audio.cpp
checkout `26b89278100deedf4d2c54488648b9ed43b9788c` for its supported
IVF-Flat layout. Independent restricted implementation in
`src/framework/rvc_retrieval.hpp`; no external source code or model
assets bundled. The index is loaded once in the helper. Search operates
on 59 ContentVec rows at 768 dimensions before the ordinary 120-frame
expansion. CPU nearest-centroid selection and nearest eight vectors
within the selected lists, weighted blend with the original feature.
Distance is squared L2; weights are proportional to inverse square of
that score. Exact zero-distance matches share weight equally. If fewer
than eight neighbors are present in the probed lists, that individual
feature is unchanged rather than using an invalid row or a different
metric. This per-frame policy is deliberately distinct from upstream's
whole-query bypass. Ties are resolved by storage order. No claim of
bit-exact FAISS library search or original real-time crop parity.

Only trusted local little-endian trained FAISS IndexIVFFlat L2,
768-dimensional flat quantizer, no direct map, ArrayInvertedLists with
full list lengths, unique contiguous-range IDs. Bounds: 512 MiB,
4096 lists, 1–8 nprobe, 2048 rows per list, finite bounded values,
exact byte count, and at most 60 query frames. Other FAISS layouts
and 256-dimensional v1 indexes are rejected. Four local library
indexes (IBM, Miku, Soothsayer, Mabel) loaded successfully; header
inventory found thirteen 768-dimensional candidates, not a qualification
of the other nine. The 256-dimensional index is incompatible.

Explicit package pairs an existing qualified FCPE voice with an
index the caller chooses. The retrieval manifest binds encoder and
decoder SHA256 digests to the index SHA256; it is an integrity
contract, not proof of voice identity, authenticity, or permission
to use an index. The existing voice manifest is checked separately.
Do not replace the linked local assets while using a package. The
reader rejects non-regular files before opening, but concurrent
asset replacement is not hardened; trusted local files only.
A normal helper rejects a retrieval manifest instead of silently
ignoring retrieval. The retrieval helper requires its manifest.
No live blend slider, arbitrary index types, GPU search, retrieval
caching, automatic association or import UI yet.

## Build and prepare

```sh
export RVC_ORT_INCLUDE=/path/to/qualified/onnxruntime/include
export RVC_ORT_LIBRARY=/path/to/qualified/libonnxruntime.so.1
export RVC_BUILD_DIR=/tmp/rvc-retrieval-build
export LD_LIBRARY_PATH=/path/to/qualified/cuda-runtime:/path/to/cudnn/lib
tests/build-rvc-retrieval-worker.sh

python tests/prepare-rvc-retrieval-package.py \
  --voice /path/to/prepared-fcpe-voice \
  --index /path/to/matching-voice.index \
  --worker "$RVC_BUILD_DIR/rvc-retrieval-worker" \
  --output /path/to/new-retrieval-package
```

This stages linked graph/index assets and copied metadata, invokes the
retrieval-specific native verification gate, and publishes only if
verification succeeds. It refuses existing output. Select the resulting
package and the matching helper in the existing streaming filter
properties; see [OBS adapter](rvc-streaming-obs.md) and
[FCPE preparation](rvc-streaming-pitch.md). Keep source assets present.
The standard CMake target does not define RVC_RETRIEVAL.

## Actual qualification

RED missing retrieval implementation. Native probe and independent
NumPy full-sort IVF reference use actual speech-derived 59 ContentVec
features plus one exact stored vector query. Three voices, blends 0,
0.5 and 1, nine comparisons pass with maximum absolute error
2.3841858e-7; zero blend unchanged, nonzero blend changes speech
features. At 50% blend, 60/60 Miku, 60/60 Mabel, 59/60 Soothsayer
rows retrieved (one sparse neighbor set left unchanged). No FAISS
Python package present; comparison is independent NumPy, not the
FAISS library itself.

| Voice | Index rows | Lists | 60-query 50% blend time |
| --- | ---: | ---: | ---: |
| Miku | 10170 | 260 | 2.03 ms |
| Mabel | 34392 | 881 | 4.26 ms |
| Soothsayer | 64084 | 1643 | 7.13 ms |

Single local measurements, not tail latency. Negative tests cover
truncation, wrong dimension, excessive row count, duplicate IDs,
NaN vector, trailing bytes, empty file, exact duplicate matches,
sparse list bypass, wrong voice binding, wrong index digest, extra
manifest data, wrong helper, no overwrite and no partial publication.
Actual RED ordinary helper previously accepted a retrieval package;
GREEN rejects it. Actual RED standalone FIFO reader blocked; final
reader rejects before opening. Final probe and strict build rerun,
all three numerical reference tests and package/fixture gate pass.

Actual sequential 20-second native CUDA socket comparisons:

| Voice / path | p50 ms | p99 ms | max ms | Processing / scheduled misses |
| --- | ---: | ---: | ---: | ---: |
| Miku retrieval first | 33.27 | 42.43 | 48.00 | 0 / 0 |
| Miku FCPE no retrieval | 30.58 | 35.68 | 54.11 | 0 / 0 |
| Miku FCPE retrieval repeat | 32.17 | 36.82 | 38.10 | 0 / 0 |
| Soothsayer FCPE retrieval | 34.28 | 45.85 | 48.50 | 0 / 0 |

All 133/133 blocks, 798000 finite PCM samples, wet reset and bad
frame rejection. Sequential, different GPU conditions, not an isolated
measurement of overhead or proof of a speed improvement.

Actual isolated OBS using retrieval helper and existing experimental
adapter:

| Voice / native Hz | Host Hz | Hops | Last hop ms | Callback p99 us |
| --- | ---: | ---: | ---: | ---: |
| Miku / 40000 | 48000 | 66 | 32.2 | 9.417 |
| Soothsayer / 32000 | 44100 | 66 | 35.4 | 9.738 |
| Mabel / 48000 | 48000 | 66 | 37.8 | 9.668 |
| Soothsayer / 32000, final hardened helper | 48000 | 66 | 35.2 | 9.247 |

All four passed exact 450 ms dry marker delay (19845/21600 samples),
wet mono/dry stereo, zero retries/queue fault counters, 4000 observed
callbacks, no observed alloc/free/lock/wait or 10 ms overrun. Final
hardened helper also passed real Soothsayer three-block profile p99
43.67 ms, all four inspected heavy neural operator groups on CUDA
(counts 3275/725/2750/2100), no inspected heavy CPU operators. CPU
feature retrieval and FCPE STFT are intentional, not neural fallback.
Standard worker build, geometry, voice manifest and native-rate
regressions pass.

Actual 25-second Soothsayer/Sight overlap with pre-FIFO-hardening
retrieval helper: 167 hops, zero retries and all four counters zero,
25 overlapping wet samples, four Sight CUDA sessions, warp GPU
2/3/2, zero CPU warp/denials, actual matte and pixel change. Sampled
last-hop median 35.8 ms (range 32.1–48.5); peak total device memory
3935 MiB. 3200 callbacks p99 15.318 us, maximum 1527.566 us
(two mostly off-CPU slow wall callbacks, maximum CPU 21.230 us);
zero observed alloc/free/lock/wait/over-budget callbacks. This is
not a full per-hop distribution or isolated VRAM measurement.
The final change only hardens file opening and staging; final
profile/OBS passed as above, no repeat of full mixed test after it.

Evidence external `AI-Library/Audio/rvc-retrieval.4VeYzL/`:
reference, gate, paced, profile, OBS logs and mixed-evidence/
summary/audio/video logs. Local packages `miku-retrieval`,
`soothsayer-retrieval`, `mabel-retrieval` under the existing
RVC cache. Raw audio/model/index files stay local.

No subjective listening or target similarity metric; feature-level
parity and nonempty wet audio do not prove perceptual improvement.
No complete host/native-rate matrix, endurance suite, actual neural
hot swap, live retrieval control, arbitrary index compatibility,
full combined Sound suite or production installation. Next: selectable
blend with versioned settings/transport, optional voiced protection
and actual perceptual/semantic wet alignment qualification.

## Live control follow-up

The [live retrieval controls](rvc-streaming-retrieval-controls.md) extend this qualified retrieval helper with adjustable strength and unvoiced feature protection. Default-disabled host mode and default 50%/0% worker settings preserve the behavior measured above. Earlier fixed-blend results remain historical evidence.

## OBS preparation follow-up

See [Prepare a local voice inside OBS](rvc-streaming-import-obs.md) for the integrated offline preparation job, optional index pairing and explicit activation. Earlier evidence above remains historical.

## Compact vector storage follow-up

[Lossless compact FP16 retrieval](rvc-compact-retrieval.md) is
an automatically selected native worker representation for indexes whose stored
vectors round-trip exactly through binary16. Three real indexes
halve vector payload with identical observed retrieval results;
incompatible indexes retain FP32 without precision loss. No on-disk format changes.
