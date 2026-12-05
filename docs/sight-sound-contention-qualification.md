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


## Opt-in adaptive cadence follow-up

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
