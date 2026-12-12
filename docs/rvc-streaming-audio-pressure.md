# Cooperative GPU cadence for streaming RVC

2026-12-05. The existing optional Sight/Sound audio pressure protocol
now has a streaming RVC publisher. Enable `LLL_GPU_ADAPTIVE_CADENCE=1`
in both processes (or their shared OBS environment). Default disabled.
No changes to Sight's consumer, DAC44 defaults, audio callback,
model residency, wire protocol, or 450 ms transport delay.

RVC uses a 150 ms hop. The candidate high threshold is 100 ms
(two thirds of a hop); the recovery threshold is 75 ms. Unlike the
existing completed-hop DAC44 publisher, RVC also observes elapsed
time during the live socket exchange, using its existing poll loop
(20 ms poll timeout), and can publish before the reply completes.
Completed successful hops also update hysteresis. This is a heuristic
for inference pressure, not an exact wet playback deadline or a GPU
reservation. Eight consecutive successful hops at or below 75 ms
release the signal. A middle-band observation interrupts recovery.
One second without completed work releases on the idle worker loop;
resident reset, retirement and settings cancellation release the
worker-owned lease. No file operations on the audio callback.

The protocol remains the existing private runtime-directory
lll-gpu-audio-pressure-v1.lock inode: exclusive publisher, shared
nonblocking observers. Multiple publishers do not own simultaneous
exclusive leases; another publisher may already be signaling pressure.
Unavailable inode is best effort (no fallback or inference rejection).
Sight's existing CUDA Longpipe worker spaces new inference starts
at least 250 ms apart per filter while it observes pressure; it
does not preempt active kernels, regulate unrelated GPU consumers
or control cold initialization. Existing DAC44 65/55 ms thresholds
are unchanged. New read-only sound_rvc_streaming_pressure_v1 proc
reports published, events and releases (actual lease transitions).

## Qualification

RED unit: missing RVC threshold constructor. GREEN strict C++17
unit tests cover both DAC44 and RVC thresholds, eight-hop hysteresis,
middle-band interruption and release at reset/destruction.
Experimental native OBS module rebuilt successfully.

Actual isolated libobs fixtures, 48 kHz, delay the second live reply
170 ms. The child checks the shared lock at 155 ms, before sending
its reply. Disabled trial sees no exclusive publisher; enabled trial
sees pressure before completion, then one publish and one release,
with healthy wet audio and zero retries/queue faults. 700 callbacks
per trial; p99 10.329/22.702 us, no observed alloc/free/lock/wait or
10 ms overrun. Initial enabled test failed because the test observer
created an inode with mode 0664; production code rejected it as
designed. Corrected test uses mode 0600 and separate private roots.
Failure retained in /tmp/rvc-pressure.owOIbA/fixture-1.log; passing
logs final-fixture-0.log and final-fixture-1.log.

Actual mixed test: Miku FCPE CUDA native worker plus real Sight
Longpipe CUDA, using the qualification-only socket proxy to hold
live replies until 125 ms after request dispatch (not mocked
inference). Both opt in. The existing Sight consumer logged its
4 fps cap in two filters. 25 seconds, 167 hops, all 25 sampled
seconds mono wet/ready, zero retries or queue/gap faults, one
pressure publish and release, four Sight CUDA sessions, warp
counts 2/3/1 GPU and zero CPU/denials, actual matte/pixel changes,
25 overlapping audio samples. Sampled last-hop processing
125.3–125.5 ms includes the deliberate delay. Peak total device
memory 3330 MiB. Evidence /tmp/lll-rvc-sight.6dadmp9q/
(summary.json, audio.log, video.log). This demonstrates actual
cooperation under controlled pressure, not comparative latency
improvement, natural contention immunity or GPU deadline guarantee.

Reproduce unit via tests/verify-audio-pressure.cpp (C++17, -I src).
The existing tests/verify-rvc-streaming-obs.sh includes the two
pressure fixtures. tests/verify-rvc-sight-contention.py accepts
--adaptive and records publication/release and consumer cap evidence.
For the injected mixed trial use tests/rvc-late-native-proxy.py
as helper with RVC_PRESSURE_PROXY=1 and RVC_LATE_NATIVE_WORKER
pointing to the qualified native FCPE executable. All normal model
and fixture parameters still apply. Do not use the proxy in production.

No full combined suite or matched natural workload A/B in this pass.
No production installation, preferences change or publication.

## Installed combined module: natural-load A/B (2026-12-05)

Four sequential 25-second trials on the local installed Sound binary
from 0288c6f (SHA256 9853f8576b741af9e4505159557c6772937530e21ba98a559ae9dcea88625177),
installed FCPE helper and prepared Miku voice; actual Sight Longpipe
CUDA smoke module and identical speech/video fixtures. The normal OBS
session remained open and untouched. Each trial had a private pressure
lock directory. Order was disabled/enabled/enabled/disabled. Free
memory immediately before trials was 5942/5949/5844/5941 MiB.
These are ordinary shared-machine conditions, not controlled exclusive
GPU access or a randomized statistical study.

| Mode | Hops | Sampled median / min / max (ms) | Peak total GPU MiB | Callback p99 (us) |
|---|---:|---:|---:|---:|
| Disabled | 167 | 33.4 / 28.5 / 38.5 | 3640 | 18.985 |
| Enabled | 167 | 32.9 / 29.5 / 40.4 | 3549 | 16.270 |
| Enabled repeat | 167 | 34.1 / 29.0 / 42.5 | 3648 | 53.038 |
| Disabled repeat | 167 | 34.7 / 30.0 / 47.7 | 3919 | 21.159 |

All four trials passed: 668 completed stress hops, 100 sampled
seconds of ready mono wet output, zero queue/gap faults or retries,
four Sight CUDA sessions per trial, GPU warp with zero CPU/denials,
actual matte and pixel changes. No pressure publications or cadence
caps in either enabled trial. 12800 instrumented callbacks, zero
observed allocations/frees/locks/waits or >10 ms callbacks.
Sampled processing values are the most recent completed hop at each
one-second sample; these are NOT full-hop latency distributions.
There is no evidence of a meaningful speedup or active adaptive
benefit in these trials. The adaptive publisher did not unnecessarily
throttle healthy visual inference.

The harness now accepts --hop-trace for streaming RVC, enabling
the existing bounded native trace and requiring exact contiguous
stress-hop coverage, a single trace footer, zero dropped records,
ordered timestamps and matching stress summary count before
accepting a traced run. Reports nearest-rank p50/p95/p99, maximum
and completed-hop count >=100 ms. Invalid or missing trace fails
qualification. Deterministic test tests/verify-rvc-hop-summary.py
covers count/window errors, duplicate hops, missing/dropped rows,
nonfinite/malformed duration, reversed timing and correct percentiles.
RED missing module and malformed float exception; GREEN all cases.

The planned traced mixed pair was skipped at 5092 MiB free
(required >=5500 MiB). A subsequent 15-second adaptive audio-only
trial with actual installed Miku FCPE started at 5740 MiB free.
It FAILED real-time qualification: 94 of nominal 100 stress hops,
two underruns/retries, two resident resets (one before the stress
window and one within it), seven pressure publications/releases,
no other queue/gap faults. The trace gate itself passed: 135 total
rows, zero drops, 94 stress-window rows. Stress p50 44.836 ms,
p95 98.646 ms, p99/max 137.246 ms, four completed hops >=100 ms.
2200 observed callbacks, zero allocations/frees/locks/waits,
but two >10 ms wall callbacks, p99 wall 389.115 us, max 39.008 ms;
CPU max 39.203 us, 33 mostly-off-CPU slow wall callbacks.
This is a real failure, not a passing latency benchmark. The
resident resets avoided process reload in the logged recoveries,
but wet continuity was not preserved. No isolated test-side Sight
consumer was running; no cause attributed to GPU versus OS scheduling
or other activity. Pressure signals cannot control unrelated workloads.
Do not lower the pressure threshold or promote adaptive default
from these results. A full traced mixed A/B and sustained natural
contention isolation remain outstanding.

Raw evidence preserved locally in external
AI-Library/Audio/rvc-cadence-ab.cdxbgu/{off,on,on-repeat,off-repeat,trace-baseline}/.
The run logs include summaries, GPU samples and audio/video logs.
No production settings change, restart, install or runtime code change
in this follow-up. Only benchmark tooling and documentation updated.

### Paired transport follow-up

[Host/child timing](rvc-streaming-transport-timing.md) now distinguishes
the socket exchange, native inference and publication checkpoints.
Two real 15-second audio-only/mixed CUDA trials passed complete
hop and paired trace coverage; the earlier severe stalls were not
reproduced. The original failed run remains unresolved.


## Default activation (2026-12-07)

Both DAC44 and streaming RVC now publish cooperative audio pressure
by default when LLL_GPU_ADAPTIVE_CADENCE is unset; explicit 1 enables,
0 disables, and other values remain disabled. This matches Sight's
default consumer activation. The historical opt-in results above retain
their original meaning. No changes to thresholds, audio callback,
transport deadline, cold admission, model or backend. The comparison
runners explicitly set 0 for their unprotected baseline.

RED: default-policy unit failed to compile before the shared helper.
GREEN: strict C++17 policy and real lease hysteresis unit passed.
Dedicated DAC44 and RVC adapter modules rebuilt; all eight configured
DAC44 tests passed. The actual native RVC OBS adapter with its controlled
delayed protocol child passed disabled, explicitly enabled and unset
trials: events/releases 0/0, 1/1, 1/1 respectively, all ended with the
lease released and zero retries or pipeline faults. Each exercised
700 audio callbacks, with p99 wall time 10.350/11.321/11.411 us and
zero observed allocations, frees, locks, waits or 10 ms overruns.
The child verified pressure before the delayed response. This is
protocol qualification, not real neural inference or a new mixed
GPU workload result. Logs /tmp/sound-default-pressure.zpG6t2.

The existing full combined build is blocked at CMake by missing pinned
DDSP LiteRT C API headers. No dependency changes or installation made.
No new real DAC44 neural run or full combined suite qualified.

## Combined build recovery (2026-12-07)

The combined build failure above was a stale local CMake configuration,
not missing runtime support or an ABI defect in the pressure changes.
The DDSP include cache pointed to a removed build-fargan-combined
directory. The existing pinned LiteRT 2.4.0 headers were available on
the Windows data volume. Correcting that exposed the second stale
configuration: the old November SA3 runtime/header and SAME-S checkout
were incompatible with the current v0.2.8 pins. Reused the existing
qualified v0.2.8 runtime; all entries in its SHA256SUMS passed and
CMake accepted the required header hash, clean upstream source and
GGML revisions. No validation was bypassed or new dependency fetched.

Local reproduction, retaining all other explicit cached settings:

```sh
b="$HOME/loam/.cache/dac44-onnx-c831ed0/combined-obs-build"
ssd=/media/myrqyry/Windows/AI-Storage
cmake -S . -B "$b" \
  -DSOUND_DDSP_INCLUDE="$ssd/dependencies/sound/litert-2.4.0-headers" \
  -DSOUND_SA3_RUNTIME_DIR="$ssd/benchmarks/sa3-v028-qualification/runtime" \
  -DSOUND_SAME_SOURCE_DIR="$HOME/loam/.cache/sa3-v028-qualification/src"
cmake --build "$b" --parallel 2
```

All 56 incremental build steps completed with the existing 11-effect
selection and Settings, Scylla and Diffusion docks enabled. The SA3
upstream GGML deprecation warnings remain. The combined module SHA256
is 2ecb0cca9e0d5574cb6322c12f31c3383aac0b3e42fa4b4ec7ebfa59a8195854.
Ten non-neural configured CTests passed (including real FARGAN OBS).
The two real DAC44 GPU tests were deliberately not launched because
the live OBS process was running. Full combined runtime and mixed
neural qualification therefore remain open. No installed plugin or
model changes. Logs /tmp/sound-combined-reconfigure-final.log,
 /tmp/sound-combined-rebuild.log and /tmp/sound-combined-cpu-tests.log.

### Completion of the configured combined suite (2026-12-07)

The same rebuilt module (SHA256 2ecb0cca9e0d5574cb6322c12f31c3383aac0b3e42fa4b4ec7ebfa59a8195854)
subsequently passed the two deferred tests: real DAC44 live edits
(1.85 s) and native OBS processing (29.71 s). Together with the
previous ten passing tests this covers all 12 configured cases.
The native OBS test reported warm timings below the 75 ms gate,
35 final live hops at 47.298 ms, correct freeze/morph/codebook
controls, dry alignment, recovery and idle eviction/reload.
There was a peer-closed transport interruption at sequence 135
after 82.653 ms; the test recovered and passed, not a fault-free
continuous-run result. The 2280 callback observations had p99
11.422 us, no observed allocations/frees/locks/waits or 10 ms
overruns. Preserve this interruption in any release assessment.

A separate isolated native RVC pressure probe loaded the actual
combined module, with LLL_GPU_ADAPTIVE_CADENCE unset, private home
and lock directory, and the controlled delayed protocol child.
One publish and one release, zero pipeline faults/retries, 700
callbacks, p99 10.019 us, no observed allocations/locks/waits or
10 ms overruns. The module emitted graphics-context debug messages
on shutdown; their cause was not investigated in this audio probe.
This confirms default publication in the combined binary, not a
real neural RVC/Sight mixed workload. No installation, live
configuration changes or publication.

Evidence: /tmp/sound-combined-neural-tests.log and
/tmp/sound-combined-pressure.NebQlc/default.log. The detailed DAC44
CTest log is in the combined build Testing/Temporary/LastTest.log.

### Shared admission source

Sight owns the GPL-3.0-only POSIX admission implementation. Sound's
header and model-free admission regression are exact snapshots of Sight
5bca83d05a50513774c6aa2d070ca797adff5b6f; the adjacent
src/framework/gpu-init-admission.origin.json records both source paths
and digests. Same-kind calls are idempotent; a held lease rejects a
different kind until explicitly released. Existing lock filenames and
audio-pressure hysteresis are unchanged. The source preview verifier
now runs both admission and pressure regressions.

2026-12-11 local evidence: both standalone tests passed; rebuilt the
configured RVC, streaming RVC and DAC44 module; all eight configured
native-chain CTests passed. No live model inference, physical listening,
hosted source-preview qualification, installation or publication asserted.
