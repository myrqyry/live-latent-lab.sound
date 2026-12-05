# Fixed-context RVC encoder specialization — 2026-12-04

Opt-in local model preparation; no worker, OBS callback, wire geometry, precision, delay, or provider changes. The RVS1 worker always uses batch 1, 120 feature frames, lengths=[120]. Dynamic relative-position attention helpers emit shape/control branches and host-side shape operations even though our worker never changes those dimensions.

## Evidence and implementation

Actual prior Miku device-bridge ORT encoder profile (25 calls, no diagnostic duplicate reference calls) had 8450 CPU node executions (mostly Concat, Unsqueeze, Gather, Reshape, Slice and arithmetic on shape tensors), 150 MemcpyFromHost and 1200 MemcpyToHost events. Profiled output sizes sum to 1200 and 19500 bytes, respectively: primarily tiny shape tensors, not bulk audio/features. These counts are internal profiled events, not a complete measurement of PCIe transfers.

`tests/prepare-rvc-static-encoder.py` validates the trusted local dynamic v2 F0 split encoder tensor contract, specializes batch/time and replaces top-level length dependencies with a constant [120]. Retains the public lengths input for RVS1 ABI compatibility; **its value is no longer dynamic**. Rejects unexpected nested lengths dependencies, symbol collisions, external tensor data, other geometry, unsupported metadata, existing output. Uses explicit offline CPU ORT BASIC graph folding, checks the optimized ONNX model, six seeded latent/mask parity cases and invalid-context rejection before publishing the staged export. Original graph untouched, decoder copied byte-for-byte, report includes input/output hashes and ORT version. This is not an arbitrary-length export, general ONNX compiler, or security sandbox. Use only trusted local voices. Prepare with the existing Python ORT 1.30.0 environment; actual worker tested with existing ORT CUDA 1.23.2 runtime.

All three dynamic profiles 2861 nodes -> 810 (71.69% reduction), 36 If nodes -> zero. RED missing preparer, GREEN reproducible Miku encoder SHA256 a0bda4129f76e4984eaa70792cb1dfa86b8abe85407d031e64d837153a14832c matches the actual profiled initial experiment. 18/18 CPU comparisons (including silent phone features and pitch bin extremes), exact mask agreement, max absolute latent error 1.7167e-5, max relative L2 8.307e-7. Wrong context shape rejected in all three; negative preparation tests reject preexisting output (sentinel preserved), static re-specialization and wrong symbolic geometry. No partial staged output. Original source packages preserved. New packages pass existing native integrity checks; Miku full positive/negative package gate passed.

## Actual CUDA

Miku static graph actual native worker profile: all inspected heavy operators on CUDA (counts 3275/3275/2750/2100 across ContentVec/RMVPE/encoder/decoder); **zero encoder CPU node executions and zero internal Memcpy events** over comparable 25 encoder calls. Three measured blocks p99 48.58 ms. Actual paced 20 s run: 133/133 blocks, 798000 samples, p50 48.85 ms, p95 51.01 ms, p99 54.50 ms, max 62.74 ms, zero processing/scheduled misses, max release lateness 0.114 ms, RMS 0.11408, reset wet and bad frame rejection passed. Prior same-voice host baseline 49.15 ms median, 60.92 ms p99; comparison is directional, not a controlled randomized speed benchmark. No claim of zero host transfers for entire worker or proven CUDA Graph eligibility.

Actual isolated libobs, existing experimental module and standard worker, new static encoder packages:

| Voice | Native rate | Host rate | Hops | Last processing | Dry delay samples | Callback p99 |
|---|---:|---:|---:|---:|---:|---:|
| Miku V3 | 40000 | 48000 | 66 | 44.8 ms | 21600 | 12.794 us |
| Soothsayer | 32000 | 44100 | 66 | 48.3 ms | 19845 | 8.676 us |
| Mabel | 48000 | 48000 | 66 | 45.5 ms | 21600 | 10.830 us |

All passed wet mono/dry stereo, exact 450 ms dry marker alignment, zero retries and queue fault counters, 1000 observed callbacks each with no observed allocations/frees/locks/waits or 10 ms overruns. These are one host rate per voice, not the full Cartesian matrix. Subjective audio quality and wet semantic alignment not measured. No new mixed-load qualification; prior device-resident candidate remains separate and experimental. Full Sound suite not rerun. No installation, push, model redistribution or interruption of other workloads.

## Reproduce

```sh
p="$HOME/loam/droplette-music/.venv/bin/python"
source="$HOME/loam/.cache/rvc-streaming-voices/miku-v3-40k"
shared='/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-qualification.ySTtwY'
# Choose fresh directories. Keep original dynamic export for arbitrary-length parity.
"$p" tests/prepare-rvc-static-encoder.py --voice "$source" --output /new/static/export
"$p" tests/package-rvc-streaming-voice.py --shared "$shared" --voice /new/static/export --output /new/static/package
"$p" tests/verify-rvc-static-encoder-rejections.py --voice "$source" --static /new/static/export
# Explicitly select new package in existing experimental filter; use qualified helper.
```

Evidence external `/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-static-encoder.aE8ofs/`: probe.log, profile.log, paced.log, repro-miku/soothsayer/mabel static-encoder.json and logs, red.log, rejections.log, package-gate.log, obs-*.log. Packages `~/loam/.cache/rvc-streaming-voices/{miku,soothsayer,mabel}-static120/`. Native report/WAV/profiles in Miku static package. No model assets in Git.

Next: controlled alternating dynamic/static under actual mixed Sight/Sound contention, then test device binding combined with specialized encoder; do not promote the prior failed bridge based on this result alone. Consider static ContentVec and separate RMVPE warm/steady profiles only after inspecting actual bottlenecks. Preserve dynamic export and local package integrity gates.
