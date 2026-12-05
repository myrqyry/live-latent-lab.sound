# Streaming RVC native model rates — 2026-12-04

**Experimental implementation, actual native C++ CPU-reference qualification passed. CUDA/OBS qualification for alternate models remains open.** Builds on [local voice packages](rvc-streaming-voice-packages.md). RVS1 wire input/output, OBS adapter and configured 450 ms delay are unchanged. The production socket worker still requires CUDA; the explicit CPU reference is a separate qualification executable, not a fallback or a selectable OBS backend.

## Rate contract

- Manifest `RVS1-VOICE-V1` accepts 32000, 40000 or 48000 native Hz, v2 F0, 192 latent channels, 768 content features and speaker 0. Original manifest-free IBM package keeps its existing pinned hashes and 40 kHz default. Unsupported rates (including 44100 native checkpoint rate) rejected; 44.1 kHz OBS host capture remains supported.
- Local packager validates native rate, config agreement and upsampling product (320/400/480), graph names/types/shapes, ONNX checker, no external tensor data and common graph pins. Voice hashes are integrity checks, not authenticity or model-quality signatures. A manually falsified supported rate can pass hash checking but fails actual decoder output shape at inference.
- Generate and stitch in the voice model's native rate: 4800/6000/7200 samples per 150 ms, 30 ms overlap and 10 ms search, all at native rate. Then stateful 48-tap rational FIR converts to exactly 6000 wire samples at 40 kHz. For 32/48 kHz, the additional causal delay is 25 input samples (about 0.78/0.52 ms); reset clears history. 40 kHz is an exact bypass with unchanged original synthesis geometry. This is not a new measured wet latency; existing host transport still applies.
- Shared FIR implementation extracted unchanged from host bridge. No changes to source IDs, wire ABI, audio callback operations, cold admission, retries, memory guards or runtime precision. Native worker explicitly supplies the verified manifest rate; no new CPU option exposed by its CLI. UI description updated, not rebuilt in OBS this pass.

## Actual evidence

Exports from already local trusted v2 F0 checkpoints: 32 kHz Soothsayer and 48 kHz Mabel. Existing 40 kHz IBM 7094 and Hatsune Miku V3 packages retained. No downloads, model files in Git, weight redistribution or package installations. External output directory:
`/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-multirate.GIySKU/`.
New voice packages (links to external graphs):
`~/loam/.cache/rvc-streaming-voices/qualification-32000/` and `qualification-48000/`.

- RED missing VoiceRate/rate field; GREEN native geometry, manifest and all three voice-rate tests. Continuous sine phase, DC, reset silence, invalid rate and wrong block length tested. Exact original host bridge tests also passed at 44100 and 48000. Build with -Wall -Wextra -Werror passed, including separate native reference binary. Logs /tmp/rvc-rate-red.log, /tmp/rvc-rate-manifest-red.log, /tmp/rvc-multirate-final-build.log.
- Actual worker --verify-package accepted original and both new packages; rejected undeclared alternate, wrong hash, unsupported rate, path entry, oversize and mismatched graph pair. Reports package-32000.log and package-48000.log in external directory. Deliberately running actual 48 kHz graphs with 32 kHz geometry in native CPU reference rejected with `RVC output shape` (wrong-rate.log). This is a separate execution guard, not a claim that manifest-only verification detects semantic mismatches.
- Original CPU checkpoint versus CPU ORT, actual voiced input, 100/120/200 frame contexts: 32 kHz 15/15, 48 kHz 15/15. Encoder relative RMSE <=4.08e-7 and <=3.69e-7 respectively; decoder averaged log-mel spectral correlation >=0.99997265 and >=0.99998727. Reports under 32000/ and 48000/ checkpoint-parity.json and logs. Stochastic decoder spectral comparison is not exact waveform parity or subjective listening.
- Separate native C++ CPU reference (same engine, explicit CPU provider path, no socket/runtime fallback): all four actual graphs per voice, 30 calls including 8 warmup, 22 retained blocks = 132000 samples / 3.3 seconds each at 40 kHz. Exact sizes, finite samples, nonempty bounded output, reset executes with correct fresh shape. The test is offline and unpaced; no deadline/OBS claims.

| Model | Native rate | Native reference RMS | Peak |
|---|---:|---:|---:|
| Soothsayer | 32000 | 0.117948 | 0.774652 |
| IBM 7094 | 40000 | 0.126017 | 0.730996 |
| Miku V3 | 40000 | 0.109981 | 0.707329 |
| Mabel | 48000 | 0.091434 | 0.702168 |

Audition files `reference-32000.wav`, `reference-40000.wav`, `reference-miku.wav`, `reference-48000.wav`; same source speech, no listener assessment. Native raw files and per-model logs saved alongside them.

GPU was busy during this pass (initial free 1885 MiB, 98% utilization; final free 1356 MiB); no new native CUDA/actual OBS voice tests attempted below the existing 4000 MiB startup guard. Prior actual IBM CUDA qualification remains historical evidence, not a rerun of this revision. No full Sound suite, install, push or GPU process interruption. Keep opt-in quarantine.

## Reproduce

Use existing pinned graph/runtime assets. No need to redownload the shared networks. Build as in [voice packages](rvc-streaming-voice-packages.md), but set RVC_BUILD_DIR=/tmp/rvc-multirate-build. The wrapper builds the separate reference executable as well.

```sh
root='/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-multirate.GIySKU'
package="$HOME/loam/.cache/rvc-streaming-voices/qualification-32000"
tests/build-rvc-streaming-worker.sh
python3 tests/verify-rvc-streaming-packages.py --worker "$RVC_BUILD_DIR/rvc-streaming-worker" --legacy '/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-qualification.ySTtwY' --alternate "$package"
# Explicit offline CPU reference only (choose fresh output path).
"$RVC_BUILD_DIR/reference" "$package" 32000 "$root/fixture-16k.f32" /tmp/rvc-32k-reference.f32
# Actual CUDA profiling when headroom permits:
# "$p" tests/verify-rvc-streaming-native.py --worker "$RVC_BUILD_DIR/rvc-streaming-worker" --models "$package" --speech "$speech" --profile
```

Next gate: actual new native CUDA provider placement, paced 150 ms tests for all three alternate voice models, actual libobs at both host rates and model revision changes; subjective quality and wet alignment. No silent CPU/legacy substitution. Broader v1/non-F0 and retrieval still unsupported.

## Follow-up — actual CUDA and OBS alternate voice qualification

Rebuilt the explicit experimental module and worker from 79c9e6d (CMake/Ninja target live-latent-lab-sound + sound-rvc-streaming-native). Both streaming and legacy sources registered in isolated OBS. No install. Initial preflight skipped all three while other GPU tests were active; later observed 6104/5999/6088 MiB free before each alternate native profiling run. All actual provider profiles passed: heavy operator CUDA counts 3275/3275/2750/2100 for ContentVec/RMVPE/encoder-flow/decoder; zero CPU execution in inspected heavy operator set. CPU shape/control operations remain permitted.

| Voice | Profile p99 (3 measured blocks) | Paced p50 | Paced p99 | Paced max | Scheduled misses | Strict paced result |
|---|---:|---:|---:|---:|---:|---|
| Miku 40 kHz, first run | 64.94 ms | 54.93 ms | 131.54 ms | 136.76 ms | 0 | Fail 100 ms headroom target |
| Soothsayer 32 kHz | 52.29 ms | 47.54 ms | 62.36 ms | 70.57 ms | 0 | Pass |
| Mabel 48 kHz | 59.92 ms | 50.89 ms | 61.87 ms | 63.28 ms | 0 | Pass |

Each paced trial: 133 blocks/798000 output samples, nonempty finite bounded output, reset and wet recovery, malformed frame rejection. The first Miku test completed all scheduled blocks but did not pass the stricter headroom requirement; do not discard the failure or attribute it to a specific competing process without evidence. Profiles are instrumented three-block samples, not endurance runs.

Actual isolated libobs with rebuilt CUDA child (not fixtures):

| Voice | Host | Hops | Last processing | Wet RMS | Dry marker delay | RT callback p99 |
|---|---:|---:|---:|---:|---:|---:|
| Soothsayer | 44100 | 66 | 49.5 ms | 0.15111 | 19845 samples | 10.219 us |
| Mabel | 48000 | 66 | 50.2 ms | 0.09544 | 21600 samples | 10.049 us |
| Miku | 48000 | 66 | 53.0 ms | 0.11542 | 21600 samples | 10.640 us |

All passed actual wet mono/dry stereo, exact 450 ms dry marker alignment, zero retries, all transport counters zero, 1000 observed callbacks each with no observed allocations/frees/locks/waits or over-10-ms callbacks. This is one host rate per alternate, not a complete Cartesian host/voice-rate matrix. Real microphone-to-speaker/wet semantic latency and subjective quality still not measured.

Separate deterministic model revision test: two explicitly named model directories return distinct positive and negative constant wet markers over RVS1. Real libobs source update entered Loading then Ready, new marker tail correct, old marker absent in latter half of capture, zero retries/queue faults, 1300 callbacks, callback p99 11.352 us, zero observed alloc/free/lock/wait. This qualifies lifecycle/transport, not actual neural voice identity or real CUDA hot swap. Included in standard wrapper, full wrapper and full Sound suite not rerun. Evidence /tmp/rvc-multirate-swap.log; current build /tmp/rvc-multirate-obs-build.log. Actual per-model logs in external multirate directory; JSON, WAV and ORT profiles in local voice package dirs (native-*-multirate.*). No weights committed. No GPU workload interrupted.

Miku repeat at 5968 MiB initially free passed strict paced target: 133/133 blocks, p50 50.63 ms, p95 55.45 ms, p99 61.60 ms, max 73.19 ms, zero processing/scheduled misses, reset wet and malformed frame rejection passed. Earlier 131.54 ms p99 remains a real failed trial. All three alternates now have a passing strict native run and a successful actual OBS run at the host rate recorded above. Not evidence of universal contention reliability. Repeat log external `miku-v3-40k-paced-repeat.log`, WAV and JSON in package `native-paced-multirate-repeat.*`. Next prioritize actual neural model switching, full cross-rate coverage, audible quality/wet alignment, and longer mixed workload qualification before promotion. No deployment or push.

## Template import follow-up

[Split ONNX template importer](rvc-streaming-template-import.md) now reproduces independent full exports exactly across all three qualified profiles without graph tracing. Native reader and live import integration remain open.

## Current preparation workflow

See [streaming pitch alternatives and one-command checkpoint preparation](rvc-streaming-pitch.md) for the integrated local importer, explicit FCPE helper and latest qualification. Earlier measurements above remain historical evidence.
