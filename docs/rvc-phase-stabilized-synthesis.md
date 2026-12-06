# Phase-stabilized synthesis experiment (2026-12-06)

Follow-up to [native source divergence](rvc-mobile-decoder-experiments.md).
This is a separate experimental synthesis variant, not equivalent
mixed precision or a replacement for the current voice package.
No production runtime or installed files changed.

## Method

The known flat FP32 source (also its prefixed mixed-precision
source island) has a final sample-domain CumSum fed by Add_8.
Replace this single named forward inclusive accumulator with
Cast to FP64, CumSum, Floor, Sub to wrap phase into [0,1),
and Cast to FP32 before the original angle multiplication.
Preserve existing stochastic inputs, upstream phase corrections,
learned projection, and all synthesis weights. This deliberately
changes the waveform by reducing phase rounding, but avoids the
separate native oscillator's new RNG and phase state.
No cross-hop phase locking is introduced. The converter refuses
unfamiliar accumulator/consumer geometry and name collisions.
It is only for trusted known decoder exports.

RED missing module; GREEN synthetic CPU ORT regression against
FP64 ideal phase, original graph unchanged, reverse/unknown
accumulator rejected. The intentionally pathological synthetic
increment sequence exhibits original peak sine error 0.842776,
stabilized 5.4052e-7. This is a unit stress fixture, not a voice
quality measure.

Reproduce with local NumPy, ONNX and ONNX Runtime:
```sh
python tests/verify-rvc-phase-stable.py
python tests/benchmark-rvc-phase-stable.py --decoder /path/voice.dec.onnx \
  --rate 32000 --output /absolute/new/scratch
```

## Actual CUDA screen

RTX 2070 SUPER, ORT 1.23.2, 29 frames, eight pitch cases,
same seeded diagnostic noise and latent inputs. Inspect extracted
phase increments and output versus FP64 integration and ideal phase.
Candidate graph saved unseeded. Full decoder reference/candidate/
candidate repeat, 40 timed calls each, profiling enabled.
All 32 phase cases satisfy <0.001 cycle error against ideal phase.
All four seeded candidate repeats bit exact. All five inserted
phase operators observed on CUDA; 4032 inspected heavy CUDA
events per session, zero inspected heavy CPU events.

| Decoder | Original max ideal phase error (cycles) | Stabilized max (cycles) | Original median ms | Stabilized median ms | Stable repeat ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Soothsayer native FP32 32k | .01536621 | .000007827 | 13.753 | 15.278 | 14.191 |
| Miku FP32 40k | .03495483 | .000006399 | 16.348 | 17.822 | 16.588 |
| Mabel FP32 48k | .03608398 | .000014185 | 16.368 | 20.145 | 20.712 |
| Soothsayer native mixed 32k | .01536621 | .000007827 | 5.128 | 5.973 | 6.230 |

Maximum stabilized wrapped error against FP64 accumulation of
actual increments 2.981e-8 cycle. The source stays numerically
accurate without forcing original waveform parity. Largest
relative waveform change (interrupted pitch): 5.576%, 19.066%,
29.741%, 5.588% respectively. Silence exactly matches.
This is not a performance optimization: FP64 has a measurable
cost, especially at 48 kHz. No perceptual superiority established.

## Actual paced streaming and listening material

Separate private Linux scratch packages link the existing Miku
FP32 encoder, ContentVec and FCPE; decoder manifests bind exact
original/stabilized graph digests. Native --verify-package passed
both. External evidence filesystem does not support symlinks,
so package links were created in /tmp instead; reports and WAVs
copied to external storage. No changes to the original package
or library, no precision qualification report issued.

Actual 15-second paced private socket tests of the resident native
FCPE worker, same speech fixture, 100 stress hops per run, output
600000 finite bounded samples at 40 kHz. Both resident resets
resumed wet output; both malformed-frame rejection checks passed.
No processing or scheduled misses. Free VRAM 5935/5197 MiB,
uncontrolled system workloads. Not a matched-headroom performance
comparison.

| Miku | p50 ms | p95 ms | p99 ms | Max ms | RMS |
| --- | ---: | ---: | ---: | ---: | ---: |
| Original | 32.835 | 57.560 | 81.115 | 81.163 | .113819 |
| Stabilized | 34.372 | 72.799 | 83.637 | 87.421 | .113906 |

Both unseeded listening WAVs (native-paced-phase.wav under
stream-original and stream-stabilized), native manifests, reports
and logs preserved. These are not a controlled identical-noise
listening pair; no subjective listening undertaken. Native socket
path includes overlap/crop and reset, but no OBS callback, mixed
Sight or extended streaming qualification this pass. No production
installation, public release or full combined suite.

Next: evaluate actual listening and overlap phase continuity
before offering an opt-in synthesis variant; pursue compact FP16
retrieval and formant shifting independently rather than promoting
the more costly FP64 graph by default.

Evidence: `/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-phase-stable.6o5in3`.
