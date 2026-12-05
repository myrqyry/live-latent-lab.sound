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
