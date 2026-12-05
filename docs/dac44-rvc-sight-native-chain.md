# Same-process DAC44/RVC chain and dual XL Sight — 2026-12-05

The manual native chain probe now has an explicit test-only
SOUND_CHAIN_WITH_SIGHT build. It loads the actual Sight and combined
Sound modules into one libobs process, creates two real image sources
with independent XL matte/flow filters, and runs the original DAC44/RVC
audio chain on a separate paced dispatch path. The two audio helpers
remain isolated processes. A dedicated graphics pump stages real
readbacks and alternates the original and translated image on both
sources; queued test UI tasks are drained outside the graphics lock.
This is an isolated libobs fixture with software OpenGL and actual
CUDA model inference, not a desktop OBS frontend or physical GL test.

The original 48 kHz stereo dry impulse, wet frame coverage, callback
order, no-pipeline-fault and RVC recovery checks are retained. Both
Sight warm matte snapshots must be valid, nonconstant and the expected
320x192 geometry; the source dimensions are 1280x768. Opposite motion
must move each centroid in the expected direction and produce actual
resident CUDA warp counts. During the timed wet interval, require at
least one render cycle, GPU warp and resident pair per second for
each source and zero CPU warp, warp memory denial or resident memory
denial deltas. The probe stops the video pump and releases both Sight
sources before normal audio cleanup.

Retired trace validation also requires both complete Sight motion
traces and actual intersection of their union with DAC44 IPC and RVC
processing intervals, using the original audio chain hop window.
This demonstrates overlapping host processing, not simultaneous
CUDA kernels or all four workers simultaneously executing.
The ordinary audio-only build and validator remain compatible.
The new extension deliberately rejects lifecycle mode: same-process
dynamic audio replacement with active video is not qualified here.

## Final pinned runs

Linux Mint, RTX 2070 SUPER, ORT 1.23.2, actual CUDA, DAC44
crop/partial/compact/shared, fixed-shape FCPE RVC and resident XL
Sight with short-gap scratch retention and bounded lease retry.
Audio-priority and adaptive cadence disabled. The prior qualified
combined Sound module and helpers were unchanged; the current Sight
module and CUDA sidecar were copied into a private directory and
verified against the source binaries before use. All seven binary
checksums matched after both runs. The source checkout reported
78015f0 with unrelated concurrent changes, so the binary receipt,
not that revision label, defines the tested Sight build.

| Metric | DAC44 then RVC | RVC then DAC44 |
| --- | ---: | ---: |
| Wet stress seconds / frames | 12 / 576,000 | 12 / 576,000 |
| Exact combined dry delay | 44,640 samples | 44,640 samples |
| DAC44 / RVC stress hops | 129 / 80 | 129 / 80 |
| Sight motion cycles | 41 | 40 |
| CUDA warps / resident pairs A/B | 41/83 | 41/80 |
| CPU warps / memory denials | 0 / 0 | 0 / 0 |
| DAC44 whole hop p50/p95/p99/max ms | 25.791/41.098/45.953/49.262 | 25.076/38.933/43.185/46.496 |
| RVC whole hop p50/p95/p99/max ms | 42.533/65.641/68.305/68.305 | 40.859/59.290/62.013/62.013 |
| DAC44 encoder reuse | 129/129 | 129/129 |
| Three-workload host overlap ms | 293.223 | 159.229 |
| RVC hops touching triple overlap | 14 | 8 |
| Dispatch p99 / max us | 63.168 / 348.512 | 56.967 / 548.746 |
| Dispatch order checks | 1,650 | 1,650 |
| Order errors / budget misses | 0 / 0 | 0 / 0 |

Both pinned trials passed, 418 total audio stress hops and 245
CUDA motion warps, no audio pipeline faults, RVC automatic retries,
CPU warps or memory denials in the measured windows. No intercepted
callback allocations, frees, locks or waits. One mostly-off-CPU
callback outlier per run stayed below 127 us and the 10-ms budget.
No hard real-time guarantee. The observed audio processing times
are compatible with the existing 85/300-ms live exchange deadlines
in these runs, not direct measurements of end-to-end latency.
Dry delay is sample-exact, not a perceptual wet-delay claim.

The first exploratory 12-s run passed its stress checks but its
warmup erroneously treated an unavailable second matte (-1) as a
valid moved centroid. That run is rejected by the stricter validator.
Two corrected 15-s runs passed functional checks, but a concurrent
Sight module rebuild changed its checksum. Those are preserved as
observations, not a same-binary comparison; the pinned repeats above
supersede them. Five corrupted-evidence checks were rejected
(unavailable/wrong moved matte, failed stress, dropped trace,
reversed interval). Both four-test Python trace suites and the
previous combined build's eight CTests passed. The audio-only probe
compiled and its earlier actual trace still passed validation.
No fresh full current-revision plugin build, install or push.

## Reproduce

Build the manual probe in the Sound checkout with the sibling
Sight ABI header (no production cross-project dependency):

```sh
g++ -std=c++20 -O2 -pthread -rdynamic -DSOUND_CHAIN_WITH_SIGHT \
  -I/usr/local/include/obs -I"$sight/src/core" \
  tests/verify-dac44-rvc-chain.cpp -lobs -ldl -o "$probe"
```

Use trusted prepared models and explicit binaries from the earlier
[native audio chain](dac44-rvc-native-chain.md). Copy the Sight module
and sidecar into the same private Unix test stage, verify original
and copied hashes, and hash all seven executable/module files before
and after the series. Use set -o pipefail for the hash-check pipeline.
Do not run against a concurrently rewritten build directory.
Set the existing audio flags and private config/lease/trace paths
described in that guide, and these additional variables:

```sh
unset SOUND_CHAIN_LIFECYCLE
export SOUND_CHAIN_SIGHT_MODULE="$pinned_sight/live-latent-lab-sight.so"
export SOUND_CHAIN_SIGHT_DATA="$sight/data"
export SOUND_CHAIN_SIGHT_IMAGE_MODULE=/usr/local/lib/obs-plugins/image-source.so
export SOUND_CHAIN_SIGHT_MODEL="$model_root/longpipe-tiers-20261126/xl-landscape-fp16-io32.onnx"
export SOUND_CHAIN_SIGHT_FLOW="$model_root/flow-qualification-20261126/xl-flow-landscape.onnx"
export SOUND_CHAIN_SIGHT_ORIGINAL="$model_root/longpipe-tiers-20261126/xl-fixture.png"
export SOUND_CHAIN_SIGHT_MOVED="$model_root/flow-qualification-20261126/xl-moved.png"
export SIGHT_ONNX_DEVICE=cuda SIGHT_LONGPIPE_CUDA_WARP=1
export SIGHT_LONGPIPE_RESIDENT_CANVAS=1 SIGHT_LONGPIPE_KEEP_WARP_ON_GAP=1
export SIGHT_LONGPIPE_WARP_LEASE_RETRY=1 SIGHT_LONGPIPE_WARP_FALLBACK_TRACE=1
export SIGHT_LONGPIPE_MOTION_TRACE=1
export LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2
# LD_LIBRARY_PATH must include the qualified Sight ORT and CUDA/cuDNN runtime.
# Require at least 5500 MiB free before each trial; leave other jobs alone.
timeout 100 xvfb-run -a "$probe" "$sound_module" "$PWD/data" \
  "$dac_helper" "$dac_model_root" "$fcpe_worker" "$fcpe_model_root" \
  "$speech48" dac-rvc 12 >"$evidence/chain.log" 2>&1
python3 tests/verify-dac44-rvc-chain-trace.py "$evidence/chain.log" \
  "$private"/dac44-child-*-compact-shared-partial-crop.bin --sight
```

Repeat with rvc-dac and fresh private directory. The test does not
sample per-helper VRAM in this mode. Longer-duration, lower-VRAM
hardware, full current-revision binaries, live edit during video,
perceptual voice quality, hardware GL and desktop frontend remain open.
All raw observations, failed warm gate, unpinned checksum mismatch,
pinned logs, retired child traces and binary receipts are stored on
Windows at AI-Storage/benchmarks/sound-sight-same-process-20261205.
