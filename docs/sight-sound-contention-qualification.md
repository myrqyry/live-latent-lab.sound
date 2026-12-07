# Sight/Sound contention qualification — 2026-12-04

Tested real CUDA Longpipe XL subject/flow models (1280x768, two active
filters during the video smoke) and native CUDA DAC44 audio at 48 kHz in
separate isolated libobs processes on one RTX 2070 SUPER. Software OpenGL
under Xvfb, same private shared-admission inode, existing local models and
runtime; no live OBS profile, model download or installation. Sound was
warmed and ready before Sight was launched. The audio stress-only test
feeds 10 ms packets for 22 seconds, samples the last completed hop once
per second, and verifies wet output, mono reconstruction and hop count.
The 92.9 ms hop interval is not the 85 ms socket deadline; these are
sampled successful-hop times, not complete distributions or failed-hop
latency. Device occupancy sampled with nvidia-smi at approximately 250 ms
intervals includes unrelated workloads; these are sampled peaks, not
per-plugin allocations or precise maximum memory.

| Phase | Baseline / peak device MiB | Audio frames | Hops | Sampled median / max ms | Result |
| --- | ---: | ---: | ---: | ---: | --- |
| Sound only, existing desktop/benchmark load | 2960 / 4118 | 1056000 | 234 | 48.685 / 52.807 | pass |
| Sight only, existing desktop/benchmark load | 2941 / 3773 | — | — | — | pass |
| Mixed, existing desktop/benchmark load | 2944 / 4121 | 96000 | 9 | 54.319 / 54.319 | **audio failure** |
| Mixed repeat, unrelated benchmark no longer observed | 1681 / 3958 | 1056000 | 234 | 49.711 / 61.732 | pass |

In the failed run, Sound logged "DAC worker failed or exceeded deadline"
after nine hops. Sight had already opened both CUDA sessions, but its
first completed matte was logged after the audio failure. Sight finished
all checks with GPU warps and zero reported memory denials. Another
llama-bench process was observed during the first series; it was not
stopped or modified. The repeat had 16 one-second audio samples overlapping
the video process, with first real matte and actual GPU warp activity
during that interval. Both mixed runs completed four CUDA model sessions
and the video motion/survivor/render checks. The repeat does not prove
the other benchmark caused the failure, nor guarantee long-running
mixed-load safety. No evidence of exhausted VRAM in sampled occupancy.
No inference degradation policy or production code change in this pass.

The failed run's preliminary collector returned zero even though the audio
probe returned nine; the checked-in runner explicitly gates its process
exit on all selected probe results and overlap evidence. The repeat
validated the corrected runner's success path.

Evidence: `/tmp/lll-mixed-workload.7li22_pn` (three phases, timestamped logs and device samples),
`/tmp/lll-mixed-workload.yfciee1j` (mixed repeat). These are local temporary evidence
directories; archive if needed. Artifacts in use at documentation time
(SHA-256; builds may contain other development changes):

- `lll-mixed-dac44-probe` (tmp): `cbb2ffc0549c18e456550705ce731c8c1d340f5f1e0c120a660c1d66ea05ca92`
- `live-latent-lab-sound.so` (obs-build): `5ae6f1dc40a108510730645c069a40c5d51d20120ab8228d9617dd2cbbb9507c`
- `sound-dac44-native` (obs-build): `9e5454870976d4b4e597d0e80af1eb4acca524e44ce6f32051cbaaf7d63176ed`
- `live-latent-lab-sight.so` (build-verified): `246a2b58e6ee558afd4cce92d1209c4c3d34d0d88186c34c040a5e7444e3ecd6`
- `libsight-longpipe-cuda-warp.so` (build-verified): `44117495f5712c6a066ff45c088b75ef278c85ac14cfc03194b199090d9981ba`

## Reproduce

Using the existing local development workspace layout and compiled CUDA
artifacts (not a release/portable test):

```sh
g++ -std=c++20 -O2 -I/usr/local/include/obs tests/verify-dac44-obs.cpp \
  -o /tmp/lll-mixed-dac44-probe -lobs -lpthread -ldl
python3 tests/verify-sight-sound-contention.py --workspace "$HOME/loam" \
  --dac-probe /tmp/lll-mixed-dac44-probe \
  --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit"
```

Use `--phase mixed` for a repeat. The runner prints its evidence path.
The test is intentionally strict about real CUDA warps, successful audio
output and concurrent activity; a failed run is useful evidence, not an
instruction to relax deadlines. For attribution, repeat on a controlled
GPU with per-hop timing, same-process OBS tests, and separate model
startup/steady-state windows. A future cooperative real-time admission
policy should protect audio deadlines without hiding dry fallback or
forcing unexpected CPU model switches.


## Opt-in audio-priority admission follow-up

With `LLL_GPU_AUDIO_PRIORITY=1`, the updated DAC44 worker retains its
shared initialization lease until child retirement. Updated Longpipe
workers defer new CUDA/Auto model loading, without changing providers or
blocking rendering. This is a conservative cold-start exclusion, not
runtime GPU priority. The protected probe verifies the actual Sound
lease, the waiting Sight properties, exact passthrough, cancellation
of a second waiting filter, and CUDA model/warp resumption after audio
completes.

The old Sound binary failed the new lease-retention assertion
(`DAC_AUDIO_PRIORITY held=0 PASS=0`, exit 24). The new binaries passed
the protected phase:

| Audio frames | Hops | Median / max sample ms | Device baseline / peak MiB |
| ---: | ---: | ---: | ---: |
| 1056000 | 234 | 49.798 / 55.032 | 1652 / 3331 |

All four Sight CUDA sessions and dual-filter checks passed after Sound
finished. While audio was active, Sight rendered unchanged passthrough.
The timestamped logs verify the first CUDA session opened after the last
audio sustained-result marker. Evidence:
`/tmp/lll-mixed-workload.6nx_bnh_`, `/tmp/lll-audio-priority-green.log`,
`/tmp/lll-audio-priority-red.log`. Use the same compile command above
with the updated probe, then `--phase protected`. The default lease
regression also passed (wait, ready, release after warmup).
The rebuilt default-mode mixed run also passed: 1,056,000 frames,
234 hops, sampled median/max 50.377/56.609 ms, 15 overlapping audio
samples, device baseline/peak 1673/3936 MiB, all four real CUDA
sessions and dual-filter warp checks. Evidence:
`/tmp/lll-mixed-workload.8o3siom_`. These separate runs do not establish
a statistically significant latency improvement.

The protected run is deliberately not a concurrent-inference result:
the processes overlap but new video inference starts after audio ends.
No reproduction of the original additional external contention during
this protected run; no claim of preventing every audio failure. No
automatic visual cadence control, latency adjustment, GPU preemption,
general resident quota, install, push or full suite.


## Historical opt-in adaptive cadence follow-up

The separate `LLL_GPU_ADAPTIVE_CADENCE=1` policy uses DAC44 completed-hop
latency to signal pressure on a private worker-side lease; 65 ms asserts,
eight consecutive <=55 ms samples clear. Idle and teardown release the
lease. Longpipe CUDA workers limit their inference start cadence to 4 Hz
per filter while the pressure lease is held. This is reactive, not
preemptive, and not a general GPU scheduler. The deterministic unit
verifies the threshold, hysteresis, init-lease independence and release.
A real Sight CUDA smoke held the pressure inode externally and verified
9 skips, 8 inferences during 2.4 seconds, 18 inferences in 1.5 seconds
after release, and the complete dual-filter rendering and warp checks.
This is deterministic consumer qualification, not a live producer trigger.

| Adaptive run | Frames | Hops | Sampled median/max ms | Baseline/peak device MiB | Result |
| --- | ---: | ---: | ---: | ---: | --- |
| First | 912000 | 191 | 54.433/68.523 | 1759/5803 | audio failed |
| Repeat | 1056000 | 234 | 53.379/64.049 | 5314/6258 | pass |

The first audio failure occurred roughly three seconds after Sight had
exited; its cause is not established. Both video runs passed their four
CUDA session and dual-filter checks. The repeat had 16 overlapping
samples, but no published pressure marker, so it is not evidence of a
live audio-triggered cadence reduction. Device baseline varied
substantially. No statistical performance or deadline guarantee.
Evidence: `/tmp/lll-mixed-workload.j5zsnxv1`,
`/tmp/lll-mixed-workload.1v030we7`, `/tmp/sight-audio-pressure-real.log`.
Use the runner's `--phase adaptive` for repetition. No install or push.


## Transport classification and live pressure follow-up

The DAC44 transport now classifies deadline, cancellation, pipeline
failure, closed peer, system I/O failure, malformed reply fields and
invalid PCM. It preserves request-stage and byte-count evidence and
uses the remaining absolute deadline for polling. Queue-fault counters
distinguish observed wet underruns, wet/input overflows and timestamp
gaps from transport faults. Neither kind of observation by itself
identifies the underlying GPU/driver/host cause.

The initial real fault probe hit spontaneous reply-header deadlines
(85.587 and 85.549 ms) before the intended fault injection; it failed
its live/recovery assertions but retained exact delayed dry alignment.
A later targeted trial recorded a spontaneous 85.535 ms deadline and
one wet underrun; another failed the pre-existing 75 ms warm
qualification. No configured deadline was relaxed.

| Targeted real CUDA worker event | Observed | Result |
| --- | --- | --- |
| Stop a ready worker with SIGSTOP during live audio | reply_header deadline, 85.573 ms | pass, exact delayed dry |
| Confirm exited worker with pidfd before first live request | request_header peer_closed, EPIPE, 0.005 ms | pass, exact delayed dry |

Sending SIGKILL during an earlier live probe produced a deadline, not
an observed closure; that negative result is retained rather than
relabeled. The final peer fixture confirms process exit before offering
the request (Linux pidfd support required). Real fault injection runs
use the existing helper and prepared CUDA model, not mocked inference.
The configured DAC44 CTest suite passed 4/4, and seven existing shared
DDSP/RVC/queue/recovery/wake tests passed when built directly.

The instrumented adaptive mixed run then passed all 1,056,000 frames
and 234 hops, with sampled median/max 53.284/57.969 ms and no transport
or pipeline fault logs. Four actual Sight CUDA sessions and all dual
filter warp/survivor/render checks passed. Crucially, the actual DAC44
worker published pressure at 66.4 ms; both active Sight workers logged
their 4 Hz cap approximately 77/87 ms later, and Sound released the
signal at a 52.9 ms hop about 3.98 seconds later. This is genuine
cross-plugin pressure response, not the external-lock fixture.
Device baseline/peak 1720/3982 MiB; 20 one-second audio samples
overlapped video. These timestamps are log observations, not exact
device dispatch latency. A single passing run does not establish a
causal performance benefit or guarantee deadline safety.

Evidence: `/tmp/dac44-transport-peer.log`,
`/tmp/dac44-targeted-peer.log`, `/tmp/dac44-targeted-deadline.log`,
`/tmp/dac44-targeted-peer-repeat.log`,
`/tmp/dac44-targeted-deadline-repeat.log`,
`/tmp/dac44-targeted-peer-confirmed.log`,
`/tmp/lll-mixed-workload.nggrrwit`. The mixed runner now includes
structured transport/queue fault fields in the JSON results.
The targeted probe accepts `SOUND_TRANSPORT_TARGETED_TEST=peer`
or `deadline`, using the same native probe arguments above.
No production install, push, or full combined-plugin regression suite.

## 2026-12-04: resident Longpipe input comparison (ABBA)

Test the actual optional XL shared device input from Sight commits
0169f36/30dab36, with the same Sound DAC44 module and helper used
throughout the comparison. Four sequential ordinary mixed runs in
off/on/on/off order. The runner explicitly selects the mode and
requires the real source-scoped resident pair counters (zero when
off, positive when on, zero explicit denials). Existing CUDA warp,
four CUDA sessions, rendered output, second filter survival, and
audio overlap checks remain required. Neither audio-priority nor
adaptive cadence protection is enabled. The live transport deadline
remains 85 ms. No deliberate external GPU load or process termination.

RTX 2070 SUPER; real CUDA ONNX inference and DAC44 reconstruction;
separate isolated libobs processes, software OpenGL via Xvfb.
Audio target 22 seconds / 1,056,000 frames. Each row's sampled
latencies are from the existing one-per-second stress probe, not
a distribution of every hop.

| Trial | Resident | Audio frames / hops | Sampled median / max ms | Baseline / peak global VRAM MiB | Result |
| --- | --- | ---: | ---: | ---: | --- |
| d8xl2gwj | Off | 576000 / 122 | 58.787 / 79.548 | 1669 / 4834 | Audio failed |
| dm_fsw52 | On | 1056000 / 234 | 49.873 / 57.048 | 1656 / 4007 | Pass |
| ibgpghyk | On | 1056000 / 234 | 54.046 / 77.636 | 1667 / 4307 | Pass |
| c5x8g4mb | Off | 720000 / 146 | 65.560 / 76.207 | 3399 / 5024 | Audio failed |

All four video probes passed, with four CUDA sessions each.
Off runs reported zero shared pairs; on runs reported 2/3/2 and
2/3/1 pairs at the successive filter checkpoints, all corresponding
to successful CUDA warps, zero explicit reserve denials. Overlapping
audio samples numbered 12/15/15/15 respectively, with median
57.239/49.873/54.038/65.560 ms. The two disabled runs had actual
live reply-header transport deadline failures during the video
probe, sequence 145 (85.544 ms) and 169 (85.542 ms).
The first also recorded one wet underrun; the second recorded
zero pipeline queue faults. Both enabled runs had empty transport
and pipeline fault arrays, 234 hops and full audio frames.

This is encouraging evidence, not a causal reliability guarantee.
The GPU was shared with other processes and the last disabled run
began with materially higher global memory use. Sampled maxima do
not capture every hop; the actual classified deadline failures are
separate evidence. Only six or seven moving-frame warps occurred
in each trial, not a continuous moving workload. Global sampled
VRAM is neither a peak allocator measurement nor per-plugin
attribution. The comparison cannot isolate the transfer savings
from scheduling/load variation. Keep the option experimental;
next qualify longer continuous motion with repeated balanced
trials and per-hop distributions before considering defaults.

Evidence directory (Windows drive):
`/media/myrqyry/Windows/AI-Storage/benchmarks/sight-resident-contention-20261204/`.
Contains all four trial logs and sample JSON, series.log, and
binaries-before.sha256. All six executable hashes were rechecked
after the series and matched. No source/module changes to the
audio or video processing paths in this pass.

Reproduce from the Sound repository with a current Sight smoke
binary exposing the resident counters and the prepared local
fixtures/runtime. Keep TMPDIR on a private Unix filesystem (the
shared lease requires Unix ownership and permission semantics).
The output path can be on the Windows drive.

```sh
p=/media/myrqyry/Windows/AI-Storage/benchmarks/sight-resident-contention-20261204
for mode in off on on off; do
  python3 tests/verify-sight-sound-contention.py \\
    --workspace "$HOME/loam" --dac-probe /tmp/lll-transport-dac44-probe \\
    --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" \\
    --phase mixed --resident-canvas "$mode" --evidence-dir "$p"
  echo "trial exit=$?"
done
```

The older runner rejected the new CLI options; updated runner
compiled and all four real trials completed with their observed
pass/fail outcomes. No full regression suite, sustained motion
qualification, deployment or push.

## 2026-12-04: sustained steady-state motion, complete hop trace

The companion Sight smoke commit 64f3829 adds an optional repeated
dual-source motion phase. Both CUDA matte/flow sessions are loaded
and the existing motion assertions run before the audio probe
starts. Once DAC44 reports ready, a private Unix gate releases the
30-second motion interval; audio runs for 36 seconds. This is a
steady-state overlap test, not the preceding audio-first cold-start
workload. Both modes use the same image fixtures and four renders
per alternating source change. Actual image-source reload and
software OpenGL staging overhead are included, not smooth video
playback. Require at least one actual CUDA motion warp per second
per filter, no CPU warp/warp reserve-denial increments, resident
pairs when enabled (zero otherwise), rendered output and survivor.

The optional SOUND_DAC44_HOP_TRACE=1 diagnostic allocates a worker-
owned 2048-entry append-only buffer before the live loop. Every
successfully written wet hop records its lifetime index, monotonic
completion timestamp and processing duration. No I/O or allocation
in the recording operation or audio callback; the worker flushes
the bounded trace after retiring its live loop, including on a
fault. On a fault this opt-in teardown logging can delay subsequent
error reporting, so it is qualification-only. The trace summary
reports explicit dropped records, and the probe declares its exact
begin/end hop indices. The runner rejects missing, duplicate,
noncontiguous or dropped records and checks counts against the
actual probe summary. Correlation uses the same Linux steady clock
as Sight's motion markers, not delayed receipt timestamps. Only
successful completed hops contribute to distributions; transport
errors and queue faults are separately reported. Neither deadlines
nor scheduling/recovery policy changed. Default tracing is off.

The first two-render cadence was rejected because the second
filter processed only 28/21 warps (primary 208/177) despite both
audio runs passing. Stopped the remaining initial series after the
second run finished; retained both results in
`/media/myrqyry/Windows/AI-Storage/benchmarks/sight-resident-motion-20261204/`.
Corrected to four renders per change and ran a fresh off/on/on/off
series with identical executable hashes before/after.

RTX 2070 SUPER, actual CUDA ONNX and DAC44 helper, separate isolated
libobs processes, Xvfb software OpenGL, no conservative audio gate
or adaptive cadence. All four corrected runs passed 1,728,000 audio
frames, complete zero-drop traces and all video assertions. Audio
transport deadline remains 85 ms. Table values use nearest-rank
percentiles of all completed hops whose monotonic completion fell
inside the marked moving-source interval (not one-second samples).

| Trial | Resident | All hops / motion hops | CUDA warps A/B | Shared pairs A/B | Motion p50 / p95 / p99 / max ms |
| --- | --- | ---: | ---: | ---: | ---: |
| m7z0on08 | Off | 385 / 323 | 99 / 192 | 0 / 0 | 53.360 / 61.270 / 63.974 / 65.894 |
| 4xyt1x52 | On | 385 / 322 | 104 / 201 | 104 / 201 | 52.778 / 61.564 / 64.690 / 67.877 |
| fhus5j7c | On | 384 / 324 | 106 / 190 | 106 / 190 | 53.061 / 60.940 / 64.512 / 66.247 |
| oc__305k | Off | 384 / 321 | 104 / 200 | 0 / 0 | 54.139 / 61.899 / 64.503 / 65.482 |

Pooled motion-window completed hops:

| Mode | Count | p50 ms | p95 ms | p99 ms | Max ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Off | 644 | 53.619 | 61.396 | 64.503 | 65.894 |
| On | 646 | 52.880 | 61.235 | 64.690 | 67.877 |

Both modes had zero transport or pipeline faults. Total 1,538
completed audio hops, of which 1,290 finished inside motion windows.
The disabled runs performed 595 CUDA warps during those intervals;
enabled runs performed 601, every one with resident input.
Global baseline/peak sampled VRAM MiB were 1788/3515, 1783/4034,
1668/3581, 1779/3446 in trial order; not per-plugin attribution.
Motion overlap spans 29.74–29.99 seconds (first/last hop completion),
with varying source-update counts and external GPU load. Pooled
distributions describe these trials only, not independent statistical
replicates or a real-time deadline guarantee.

Conclusion: steady-state reliability passed with and without the
optimization, with nearly identical latency distributions. Do not
generalize the earlier audio-first cold-start 0/2 vs 2/2 result
to steady state or claim resident input cures DAC44 deadlines.
Retain the opt-in; the isolated model-pair speedup remains useful
but no audio reliability case for a default change was established.

Raw logs, JSON and matching binary checksums on the Windows drive:
`/media/myrqyry/Windows/AI-Storage/benchmarks/sight-resident-motion-v2-20261204/`.

Reproduce with the new Sight smoke target, Sound codec_dac44 module
and rebuilt verify-dac44-obs probe:

```sh
p=/media/myrqyry/Windows/AI-Storage/benchmarks/sight-resident-motion-v2-20261204
for mode in off on on off; do
  python3 tests/verify-sight-sound-contention.py \
    --workspace "$HOME/loam" --dac-probe /tmp/lll-hop-trace-probe \
    --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" \
    --phase mixed --resident-canvas "$mode" --evidence-dir "$p" \
    --motion-seconds 30 --audio-seconds 36
  echo "trial exit=$?"
done
```

New trace unit first failed because the header did not exist, then
passed bounded retention, ordered values and overflow reporting.
All five configured DAC44-focused CTests passed. Both native
binaries rebuilt successfully. No full plugin suite, physical
OpenGL throughput, longer soak, installation or push.

## 2026-12-04: isolate cold model construction from first inference

Sight commit `700e44c` adds opt-in worker timestamps for matte model
load, flow model load, first attempted matte and first successful flow
application, plus a smoke-only post-load dwell. The runner's
`--cold-trace --load-dwell-ms N` mode validates two complete streams,
matches worker phase intervals to exact DAC44 hop completion timestamps,
and preserves phase timings, hop distributions and fault receipts.
Resident input is disabled throughout; the ordinary mixed test starts
audio first. Both zero-dwell and 2000-ms cases await actual CUDA model
readiness before rendering; zero dwell is not identical to the original
immediate-render workload.

RTX 2070 SUPER, separate isolated libobs processes, software OpenGL,
real CUDA models, 32 seconds of DAC44 audio, unchanged 85-ms transport
deadline. Balanced dwell sequence 0/2000/2000/0, identical six binary
hashes before/after. Both filters completed all output, motion, CUDA
warp and survivor assertions in every trial.

| Trial | Dwell ms | Hops | Audio p50 / p95 / p99 / max ms | Primary first matte ms |
| --- | ---: | ---: | --- | ---: |
| twap77d0 | 0 | 341 | 50.239 / 57.679 / 61.404 / 63.898 | 1386.9 |
| 00v1a277 | 2000 | 341 | 49.549 / 54.907 / 58.338 / 61.054 | 1360.4 |
| 1ki2qc7c | 2000 | 341 | 50.900 / 56.352 / 59.291 / 60.246 | 1397.2 |
| 499i6rr0 | 0 | 341 | 50.089 / 56.001 / 59.708 / 63.361 | 1333.9 |

All four passed, 1,536,000 audio frames each, 1,364 complete
successful hop records, zero reported transport or pipeline faults.
Measured load-to-first-matte gaps were 94–108 ms without dwell and
2094–2110 ms with dwell. Primary matte+flow load took 373–461 ms;
first matte took 1334–1397 ms, independent of the dwell. Second
filter first matte took 120–133 ms. These are host elapsed worker
intervals, including preparation, not GPU-only kernel measurements.
The maximum completed audio hop overlapping any recorded load phase
was 58.011 ms, first matte 63.361 ms, first flow 61.404 ms. No
deadline failure reproduced. The dwell did not eliminate first-call
work and is not justified as a production policy.

Historical correction: the original audio-first ABBA disabled
failures (d8xl2gwj, c5x8g4mb) were received 1.977 and 3.616 seconds
after the second flow session ready receipt, respectively. The first
failure was received 39 ms after the first motion-active log from
that phase, the second 1.531 seconds after it. Log receipt timestamps
are approximate and do not establish GPU causation. These observations
weaken the hypothesis that model construction alone caused the
failures. Different external load and rendering cadence remain
confounders. Investigate simultaneous motion bursts and actual
queue/transport latency under matched pressure before changing
admission, deadlines or default resident behavior.

Evidence on Windows drive:
`/media/myrqyry/Windows/AI-Storage/benchmarks/sight-cold-phases-20261204/`.
The four per-trial JSON/log directories, series log and binary checksums
are preserved. Ten selected Sight regressions passed. No full suite,
physical rendering measurement, production installation or push.

Reproduce with the rebuilt Sight smoke and Sound hop trace module/probe:

```sh
p=/media/myrqyry/Windows/AI-Storage/benchmarks/sight-cold-phases-20261204
for dwell in 0 2000 2000 0; do
  python3 tests/verify-sight-sound-contention.py \
    --workspace "$HOME/loam" --dac-probe /tmp/lll-hop-trace-probe \
    --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" \
    --phase mixed --resident-canvas off --evidence-dir "$p" \
    --cold-trace --load-dwell-ms "$dwell" --audio-seconds 32
  echo "trial exit=$?"
done
```

## 2026-12-04: motion burst correlation and child codec stages

Sight commit 3847565 adds sync/stagger source-change schedules with
equal offered changes per source per cycle, plus bounded actual
motion-flow worker intervals. The Sound runner's
`--burst-mode sync|stagger` joins complete parent request spans with
child request checkpoints by sequence, then intersects the two Sight
workers' intervals. This measures host elapsed intervals, not GPU
kernel concurrency. Resident input, adaptive cadence and conservative
audio-priority protection are disabled. Deadline remains 85 ms.

The optional `SOUND_DAC44_CHILD_TRACE_DIR` is a private absolute Unix
directory owned by the current user, with no group/other permissions.
The helper creates a unique, exclusive PID-named 2048-record binary
mapping before initialization. It records request header, PCM,
encoder, latent, decoder, reply header and PCM completion timestamps.
Zero timestamps mean not observed. No per-hop filesystem calls,
protocol modification or PCM/latent payload retention. The runner
reads the mapping after process exit, validates capacity, sequence
and stage ordering, and copies evidence to Windows. The format is
native Linux x86-64, and the parser rejects overflow and incomplete
nonfinal records. Parent hop traces now include request sequence and
send/reply timestamps; failed transport logs include monotonic
request start and diagnostic report timestamps. Trace collection is
opt-in and bounded; retirement logging can affect teardown timing.

Real RTX 2070 SUPER CUDA, isolated libobs processes with software
OpenGL, 20 seconds of motion, 26 seconds of audio. Balanced
sync/stagger/stagger/sync order; identical six executable hashes
throughout. All four passed 1,248,000 frames and 277 completed live
audio requests each, complete parent/child trace, zero natural
transport or pipeline faults. No deliberately imposed external GPU
pressure; sampled global memory baseline/peak varies.

| Trial | Mode | CUDA warps A/B | Overlapping worker intervals / ms | Motion audio p50 / p95 / p99 / max ms |
| --- | --- | ---: | ---: | ---: |
| 4z5aqmdx | sync | 32/60 | 1 / 6.205 | 52.798 / 60.162 / 64.071 / 64.677 |
| jwgxydyr | stagger | 34/34 | 0 / 0 | 52.672 / 62.539 / 66.434 / 68.416 |
| 6b65tokf | stagger | 34/34 | 0 / 0 | 51.876 / 61.491 / 64.164 / 66.393 |
| tljk4wtr | sync | 34/65 | 7 / 117.536 | 52.224 / 60.983 / 64.892 / 74.741 |

Pooled completed motion-window requests (430 sync, 427 stagger):

| Stage | Sync median ms | Stagger median ms |
| --- | ---: | ---: |
| Encoder | 16.516 | 16.444 |
| Latent/edit | 0.744 | 0.793 |
| Decoder | 34.038 | 33.728 |
| Total child compute | 51.811 | 51.444 |
| Parent request send | 0.023 | 0.021 |
| Parent reply header wait | 51.844 | 51.493 |
| Parent reply PCM receipt | 0.016 | 0.015 |
| Decoder done to parent header receipt | 0.020 | 0.018 |

Only four live audio requests intersected actual dual-worker motion
intervals, all in the last sync run. Their child-compute median was
63.546 ms (maximum 65.366 ms), but this tiny sample and differing
completed warp counts do not support causal or matched-GPU-load
claims. Offered source timing largely failed to synchronize worker
execution. Typical successful transport waiting is dominated by
child elapsed model processing, which itself includes CPU execution,
GPU scheduling, transfers and synchronization. No GPU-only cause
established. Do not change default scheduling or the deadline on
this evidence.

Separate actual fault injection: stopped only the isolated test
helper using the existing targeted deadline probe. Sequence 25
failed waiting for reply header at 85.639 ms, child checkpoint
record preserved through latent completion, decoder completion and
reply absent. Two completed live requests joined before failure.
Sample-exact delayed dry fallback and error/worker retirement passed.
The failure was deliberately injected, not a reproduction of the
spontaneous contention defect. C++ contract test also verifies
partial mapping survives SIGKILL and overflow is explicit. Six
DAC44-focused CTests, three Python analysis tests, ten Sight-focused
CTests passed.

Evidence:
`/media/myrqyry/Windows/AI-Storage/benchmarks/sight-motion-burst-20261204/`.
Contains per-trial logs, binary child traces, joined transport JSON,
sample JSON, series and SHA256 verification, and targeted deadline
log/JSON/trace. No full suite, physical GPU renderer measurement,
production install or push.

Reproduction with rebuilt Sight smoke, DAC44 helper/module and
current stress probe:

```sh
p=/media/myrqyry/Windows/AI-Storage/benchmarks/sight-motion-burst-20261204
for mode in sync stagger stagger sync; do
  python3 tests/verify-sight-sound-contention.py \
    --workspace "$HOME/loam" --dac-probe /tmp/lll-hop-trace-probe \
    --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" \
    --phase mixed --resident-canvas off --evidence-dir "$p" \
    --motion-seconds 20 --audio-seconds 26 --burst-mode "$mode"
  echo "trial exit=$?"
done
```

Next: a worker-level, explicitly gated concurrent motion test or
native two-session inference microprobe with real GPU timing, not
another source-update-only stress comparison. The durable child
trace now enables fault localization if the intermittent failure
recurs without deliberate suspension.

## December 5 optimization index

The original failures and sampled measurements above remain historical
evidence. Later complete per-hop and child-stage traces distinguish
cold initialization, warm inference and real motion overlap. The
optimized DAC44 decoder and partial encoder eliminate redundant
computation without changing the fixed delay or IPC deadline.
Read [decoder crop](dac44-decoder-crop.md) and
[device-resident encoder](dac44-encoder-specialization.md) for exact
mode/fixture comparisons and the failed-then-passing extended motion
attempt. The [compact arena](dac44-compact-arena.md) four-run mixed
comparison adds per-helper PID VRAM sampling: 920 vs 1,220–1,240 MiB,
median 23.71 vs 24.08 ms, 1,108 completed audio hops with no natural
audio faults or observed Sight warp fallbacks. All options are
independent opt-ins. No earlier failure is conclusively explained;
no comparative failure-rate or arbitrary contention guarantee.


## Streaming RVC as a third workload

The [three-workload qualification](rvc-dac44-sight-contention.md)
adds complete retired RVC hop traces, motion interval intersection and
per-helper VRAM sampling. Three real isolated libobs trials passed;
831 DAC44 and 833 RVC stress hops, no natural audio faults, and 568
CUDA motion warps without CPU fallback. This is not a single-process
OBS chain or GPU-kernel overlap measurement.

## Streaming RVC publisher follow-up

See [RVC cooperative cadence](rvc-streaming-audio-pressure.md) for actual controlled-pressure mixed qualification. This is separate from the earlier DAC44 measurements.

Current default activation (2026-12-07): Sound DAC44 and streaming RVC
match Sight when LLL_GPU_ADAPTIVE_CADENCE is unset. Explicit 0 retains
the historical unprotected comparison; see rvc-streaming-audio-pressure.md.
