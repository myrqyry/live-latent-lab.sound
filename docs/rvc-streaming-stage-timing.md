# Native RVC stage timing and calling-thread scheduling observations

2026-12-05. Extends [paired transport timing](rvc-streaming-transport-timing.md).
The opt-in native worker records monotonic wall time, calling-thread
CPU time and getrusage(RUSAGE_THREAD) voluntary/involuntary context
switch counters at ten boundaries in Engine::run. The nine intervals
are input validation/history, pitch (including front-end and pitch
history update), tensor preparation, ContentVec, feature handling
(including optional retrieval and encoder tensor construction),
encoder, latent slice/decoder input binding, decoder, and output
validation/SOLA/native-rate conversion. These are whole host-observed
stages, not pure CUDA kernel durations. Device-bridge builds also mark
the stages; their feature/slice stages include device operations and
optional verification references, and have not been newly qualified.

Enable SOUND_RVC_STAGE_TRACE_DIR with an absolute private user-owned
directory (no group/other permissions). Each native worker writes a
bounded 2048-row mapping, rvc-stage-PID.bin, mode 0600, exclusive
creation, no per-stage filesystem operations or audio callback
access. Each row is sequence plus four arrays of ten uint64 values:
wall ns, cumulative calling-thread CPU ns, voluntary and involuntary
switch counts. Read after retirement. Incomplete stages and capacity
overflow fail the strict summary. No PCM or voice data is retained.
With tracing disabled no clock/rusage calls or mappings are made.

tests/verify-rvc-sight-contention.py --stage-trace also enables
paired transport and complete hop traces. It checks all completed
conversion identities (including unpublished warmups), monotonic
stage observations and stage duration bounded by the enclosing
inference interval. Outputs stage-summary.json plus the existing
transport summary. No requirement to change privileges or scheduler
policy. Cumulative CPU and switch counters describe the calling
thread only, not all ORT/CUDA threads. CPU time includes busy polling.
Wall minus CPU includes sleep, preemption, synchronization and
measurement overhead. Context-switch counts do not quantify time
runnable but descheduled. Linux perf stat task-clock/context-switches
was denied with perf_event_paranoid=4; sched_schedstats was 0.
Neither was changed, and no privileged scheduler or GPU kernel
trace is claimed. The original natural underrun cause is unresolved.

## Verification

RED missing stage timing header and summary module. GREEN strict
C++17 mapping tests (ordered cumulative observations, exclusive
file creation, bounded capacity), deterministic parser tests
(incomplete rows, dropped records, mismatched sequences and
counter deltas), FCPE/RMVPE and retrieval worker builds.
Actual isolated OBS with actual native FCPE Miku, 48 kHz host,
adaptive opt-in, 15-second audio-only and real Sight mixed runs.
Starting free VRAM 5943/5840 MiB. Each passed 100 stress hops,
148 correlated stage and transport records, including two unpublished
warmups and 146 accepted wet writes. No missing or partial records.
Mixed run: four Sight CUDA sessions, actual matte and pixel changes,
zero CPU warp/denials, 15 overlapping seconds. No pressure signal
was needed. Both 2200 instrumented callbacks, zero observed
alloc/free/lock/wait or >10 ms, p99 11.511/17.332 us.

| Stress hop metric | Audio only | Mixed |
| --- | ---: | ---: |
| p50 ms | 32.039 | 33.526 |
| p95 ms | 36.028 | 38.444 |
| p99 ms | 37.037 | 41.031 |
| Maximum ms | 37.933 | 42.494 |

All 146 accepted writes per trial, including pre-stress writes:

| Stage | Audio-only median / max ms | Mixed median / max ms |
| --- | ---: | ---: |
| Input | 0.006 / 0.010 | 0.007 / 0.043 |
| Pitch | 2.176 / 10.366 | 2.558 / 10.984 |
| Prepare | 0.191 / 2.937 | 0.193 / 0.314 |
| ContentVec | 7.263 / 10.291 | 7.493 / 9.786 |
| Features | 0.055 / 0.176 | 0.060 / 0.111 |
| Encoder | 5.878 / 9.148 | 5.555 / 11.072 |
| Slice | 0.013 / 0.035 | 0.016 / 0.084 |
| Decoder | 16.449 / 17.937 | 15.997 / 20.502 |
| Output | 0.313 / 0.436 | 0.319 / 0.481 |

Decoder is the largest measured stage for this voice/profile.
Largest per-request summed stage wall minus calling-thread CPU
was 7.061/8.348 ms. Stage maxima need not occur in the same hop.
This is not proof of a GPU optimization opportunity or scheduler
root cause. Earlier natural failure did not recur. No latency or
scheduling policy changes, production install, or full combined suite.
Retrieval/RMVPE builds checked, not stage-traced in these runs.
Raw trace and summary evidence /tmp/lll-rvc-sight.efzoltfo and
/tmp/lll-rvc-sight.93mjtmi7, copied to external AI-Library/Audio.

External evidence: `/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-stage-timing.idtytT`.

## Decoder precision follow-up

[Experimental mixed-precision decoder](rvc-streaming-decoder-precision.md)
preserves the FP32 excitation graph and converts synthesis to FP16.
Actual Miku FCPE audio-only streaming comparison passed; median
stress hop 34.052 to 24.582 ms. Candidate only, not production default.
