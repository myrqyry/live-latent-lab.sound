# Streaming RVC pitch alternatives and local preparation

2026-12-05. Experimental source-only qualification. The standard
`sound-rvc-streaming-native` helper continues to use RMVPE. The alternative
FCPE helper uses the same RVS1 protocol, speaker 0, 150 ms hops, 120-frame
content context, native 32/40/48 kHz voice models, 40 kHz wire audio and
450 ms OBS dry transport delay. No Python in the live helper.

## Pitch model provenance and measured trade-offs

Local, separately provisioned models; no model downloads from the build
or live worker. These public assets were fetched for the qualification,
not bundled or committed.

- [FCPE upstream](https://github.com/CNChTu/FCPE), MIT per the upstream
  license and [unofficial ONNX export card](https://huggingface.co/gzivdo/fcpe-onnx).
  Export revision `5800a2b1944967f55bb0bfeb9718cb749f809310`,
  `fcpe.onnx` SHA256
  `b7e4f3871b10641869b7ac5a2d56ed94deb37552c0336d77e17ad6e66760adf0`.
  Unofficial torchfcpe 0.0.4 export; not a claim of independent checkpoint
  conversion parity. Input raw 16 kHz mono [1,N,1], output Hz [1,N/160+1,1].
- [SwiftF0](https://github.com/lars76/swift-f0), repository MIT license,
  revision `d1ba77fe5331310b778ebe126b6cb3656d41d24f`,
  `swift_f0/model.onnx` SHA256
  `6385e8c2ebc3872e82c9ff5946228de44cd3be77a750ea53698b7dbfe94b0a22`.
  16 ms grid, confidence output and upstream silence gate. Benchmark only,
  not integrated into the native worker. Upstream describes 10-frame
  streaming lookahead; the comparison below uses RVC's shorter existing
  context/delay, not a fully qualified SwiftF0 streaming configuration.
- RMVPE uses the existing pinned common graph.

`tests/benchmark-rvc-pitch.py` compares rolling warm/steady-state windows,
synthetic harmonic pitch/silence/noise and a local speech fixture. Known
synthetic targets exclude transition edges; real speech uses RMVPE as a
reference, not ground truth. Timing includes preprocessing, model call
and pitch output adaptation, on ORT 1.23.2 with explicit CPU or CUDA
provider. Separate sequential runs, not a randomized timing experiment.

| Pitch model | File bytes | CUDA p50/p99 ms | CPU p50/p99 ms | Synthetic voiced within 50 cents | Speech recall vs RMVPE | Speech within 50 cents vs RMVPE voiced |
| --- | ---: | --- | --- | ---: | ---: | ---: |
| RMVPE | 361688040 | 16.74 / 48.19 | 29.53 / 37.33 | 100% | 100% | 100% |
| FCPE | 43612026 | 2.12 / 7.43 | 9.21 / 10.80 | 100% | 96.48% | 93.75% |
| SwiftF0 | 135090 | 1.41 / 7.13 | 2.66 / 3.59 | 100% | 79.49% | 77.73% |

Synthetic unvoiced false positives zero for all three on this fixture.
FCPE speech false-positive voicing 3.47% relative to RMVPE; median joint
voiced error 4.45 cents. SwiftF0 speech false-positive voicing 0.29%;
median joint voiced error 6.09 cents. These do not establish broad speech,
singing, noisy input, or perceptual quality equivalence. FCPE produced
1003 CUDA / 972 CPU NaN pitch frames in these rolling comparisons.
The pinned export documents NaN for some unvoiced frames. The native
adapter explicitly maps only NaN pitch values to unvoiced zero; rejects
infinity, negative/out-of-range pitch and wrong frame geometry, including
the discarded final centre frame. Other neural tensors and PCM retain
strict finite checks. FCPE STFT runs on CPU; inspected heavy neural
operators on CUDA. No implicit session-level CPU retry.

## Explicit helper build and qualification

```sh
export RVC_ORT_INCLUDE=/path/to/qualified/onnxruntime/include
export RVC_ORT_LIBRARY=/path/to/qualified/libonnxruntime.so.1
export RVC_BUILD_DIR=/tmp/rvc-pitch-build
export LD_LIBRARY_PATH=/path/to/qualified/cuda-runtime:/path/to/cudnn/lib
tests/build-rvc-fcpe-worker.sh
```

Builds separate `rvc-rmvpe-worker` and `rvc-fcpe-worker` helpers
with the qualified [fixed session dimensions](rvc-streaming-session-shapes.md).
FCPE is compile-time opt-in (`RVC_FCPE_PITCH`), not an automatic fallback.
Its package must include the pinned FCPE graph; the standard worker
requires pinned RMVPE. Both verify common ContentVec and voice manifest
digests. Missing/wrong pitch-model package rejected with exit 22.
The existing streaming OBS filter's explicit helper and model directory
controls select this pair. No dedicated pitch picker or import UI yet.
Set the OBS module's private runtime search path to the corresponding
qualified CUDA libraries as described in [OBS adapter](rvc-streaming-obs.md).

Actual unit test RED missing FCPE adapter, GREEN geometry, NaN and range
checks; strict builds and reproducible wrapper passed. Actual Miku native
socket profiling: all four inspected heavy operator groups on CUDA; no
inspected heavy neural CPU assignments. Sequential paced 20-second trials:

| Worker | p50 ms | p99 ms | max ms | Misses |
| --- | ---: | ---: | ---: | ---: |
| RMVPE | 46.66 | 52.23 | 52.58 | 0 |
| FCPE | 34.49 | 79.03 | 79.43 | 0 |

Both 133/133 blocks, 798000 finite samples, wet reset and malformed frame
rejection. FCPE median 26.1% lower, tail worse; cause not isolated.
Three measured FCPE profile blocks p99 75.83 ms vs RMVPE 46.59 ms.
GPU availability varied, so do not claim a guaranteed latency reduction.

Actual isolated OBS, same 450 ms dry marker and existing streaming adapter:

| Voice | Native rate | Host rate | Hops | Last processing ms | Callback p99 us |
| --- | ---: | ---: | ---: | ---: | ---: |
| Miku | 40000 | 48000 | 66 | 28.7 | 11.160 |
| Soothsayer | 32000 | 44100 | 66 | 26.2 | 9.187 |
| Mabel | 48000 | 48000 | 66 | 31.1 | 10.258 |

All pass wet mono/dry stereo, exact dry delay, zero queue faults, and
3000 observed callbacks with no observed allocation/free/lock/wait or
10 ms overrun. Two earlier preflights skipped OBS/mixed testing due to
insufficient free VRAM; no competing workload was interrupted.

## One-command checkpoint preparation

Use a trusted local v2 F0 checkpoint, exact pinned template profile(s),
and existing qualified shared RMVPE/ContentVec directory. The helper
and model files must be supplied explicitly; no downloads.

```sh
python tests/prepare-rvc-streaming-package.py \
  --shared /path/to/shared-models \
  --template /path/to/pinned-32k-template \
  --template /path/to/pinned-40k-template \
  --template /path/to/pinned-48k-template \
  --checkpoint /path/to/voice.pth \
  --worker /tmp/rvc-pitch-build/rvc-fcpe-worker \
  --pitch fcpe --fcpe-model /path/to/fcpe.onnx \
  --output /path/to/new-voice-package
```

For RMVPE omit `--pitch fcpe --fcpe-model ...` and use the RMVPE
helper. The existing shared packager checks both common graphs before
the FCPE replacement; the shared RMVPE graph is therefore still needed
for preparation, but not for FCPE live inference. Preparation uses
Python/torch weights-only loading/ONNX/ORT CPU; chooses the unique pinned
template for the checkpoint rate, imports weights, specializes the
encoder, runs six parity checks, packs, verifies using the selected
native helper, and publishes a staged directory. The resulting voice
graphs and metadata are regular owned files; common graph links refer
to the supplied local library. Preserve the shared assets. Provenance
and timings are recorded in preparation.json and static-encoder.json.
Existing output is refused. Not a sandbox for hostile inputs, native
checkpoint reader, arbitrary architecture converter, cache eviction
system or UI. Output publication does not establish live quality.

Actual RED missing CLI; GREEN Miku 40k FCPE, Soothsayer 32k RMVPE and
Mabel 48k FCPE. All three reproduced previously qualified optimized
encoder, decoder and metadata bytes exactly and passed native package
verification. Preparation work (excluding process startup) 3.23, 3.76,
3.56 seconds respectively. Existing destination preserved, invalid
FCPE graph rejected, no partially published package. The Miku and
Mabel one-command packages passed the isolated OBS checks above.

Reproduce pitch timing with `tests/benchmark-rvc-pitch.py --models DIR
--candidates DIR --speech FILE --provider cuda --output REPORT.json`
(candidate directory contains fcpe.onnx and swift.onnx); use
`--provider cpu` for explicit offline CPU measurement. Native profile
checks take `--pitch-model fcpe` when profiling the alternative helper.
Keep distinct output directories and labels.

Evidence retained locally in the external
`AI-Library/Audio/rvc-pitch-qualification.HlrGqe/` directory: upstream
metadata/licenses, cpu.json, cuda.json and per-stage profiles, paced and
profile logs, preparation logs, isolated OBS logs. Actual native WAVs
and reports in the local model package directories. No model assets,
speech recordings, or raw evidence in Git. Subjective quality, complete
host/native-rate matrix, real neural model swap, wet alignment, retrieval,
UI-driven importing, and broader checkpoint families remain open.

## Mixed FCPE/Sight follow-up

After two preflight skips, actual isolated OBS + Sight mixed test
passed at 6028 MiB initially free. The prepared Miku FCPE package
produced 167 hops in 25 seconds, zero retries and all four queue/gap
counters zero; every sampled second had nonempty mono wet audio.
Four Sight CUDA sessions, actual subject matte and changed pixels,
three successful GPU warp probes (2/3/1, no CPU warp or denials).
Peak whole-device VRAM 3552 MiB; 25 once-per-second last-hop samples
median 31.4 ms, range 28.0–37.4 ms. The earlier RMVPE session-shape
mixed trial sampled median 46.9 ms, peak 3749 MiB. Separate runs, not
an isolated memory or full per-hop benchmark. 3200 observed audio
callbacks p99 14.737 us, maximum 248.999 us (two mostly-off-CPU slow
wall callbacks, maximum CPU 20.148 us), zero observed allocations,
frees, locks, waits or 10 ms overruns. Logs preserved in mixed-evidence/
alongside the pitch qualification. FCPE remains opt-in because pitch
decisions differ, the initial paced tail was worse and longer/noisy/
singing/subjective qualification remains outstanding. No production
installation or expanded distribution qualification.

## Native retrieval follow-up

The [separate native retrieval helper](rvc-streaming-retrieval.md) uses this FCPE architecture and explicitly paired local IVF-Flat indexes. Fixed 50% blend, three actual voice rates and mixed Sight qualification passed; original pitch measurements remain historical evidence.

## OBS preparation follow-up

See [Prepare a local voice inside OBS](rvc-streaming-import-obs.md) for the integrated offline preparation job, optional index pairing and explicit activation. Earlier evidence above remains historical.
