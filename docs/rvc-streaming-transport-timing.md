# Streaming RVC paired transport timing

2026-12-05. Follow-up to the failed natural-load audio-only trial in
[rvc-streaming-audio-pressure.md](rvc-streaming-audio-pressure.md).
The new opt-in diagnostics separate native worker inference wall time,
main-thread CPU time and transport checkpoints. They do not change
the real-time budget, audio geometry, recovery policy or GPU priority.

Set SOUND_RVC_TIMING_TRACE_DIR to an absolute, private (0700),
user-owned directory for a qualified native helper and OBS adapter.
Host and child each create an exclusive 0600 file keyed by worker PID.
A bounded 2048-row mapping records convert commands by wire sequence;
control and reset commands are not rows. Each row contains six
monotonic timestamps and a CPU-time delta. No PCM, model data or
callback access. No per-hop filesystem operations; mapping creation
and teardown are off the callback. Partial records survive child
termination. Read only after process retirement. Overflow, missing
files or unmatched records fail strict trace qualification.

Host stages: request begin, request sent, reply header received,
payload received, validated reply, accepted wet write. The host
CPU delta covers the validated socket exchange. Child stages:
request header received, PCM received, inference begin (after
pre-inference admission check), inference end, reply header sent,
reply payload sent. Child CPU delta covers engine.run on its calling
thread only. Warm-up conversions and discarded late responses have
no accepted wet write marker. This is not an audible-output timestamp.

The parser correlates by PID and sequence, checks geometry, stage
ordering and causal boundaries, permits sender descheduling between
send completion and its recorded timestamp, and distinguishes
published, completed-unpublished, partial and unmatched rows.
The --transport-trace option in tests/verify-rvc-sight-contention.py
enables both native timing and complete hop traces, writes a full
transport-summary.json and gates a successful trial on matching
accepted wet writes to the total native hop trace count with no
partial/unmatched rows or drops.

Inference wall time includes runtime dispatch, CPU work, synchronous
waiting, GPU work and scheduling; main-thread CPU time includes
busy polling and excludes other threads. Neither their difference nor
the pre/post-inference intervals is a pure GPU kernel duration.
The send/receive marks are observations on separate scheduled
threads, not a synchronized GPU clock. For actual kernel attribution
use a separately qualified GPU profiler, not these differences.
Context7 consulted ONNX Runtime v1.23.2 profiling guidance
(/microsoft/onnxruntime; profile explorer README and API summary).
No ORT profiling or scheduling settings changed in these runs.

## Qualification

RED missing timing header; GREEN strict C++17 mapping test:
completed/partial records survive SIGKILL, duplicate filename refused,
capacity overflow counted, nonprivate directory refused. FCPE and
RMVPE helper builds and experimental module build passed.
Python deterministic parser tests cover complete/partial/unmatched
rows, publication counts, reversed timestamps and sender scheduling.
Existing complete-hop summary test passed.

Actual CUDA Miku FCPE, 48 kHz host, two sequential 15-second
adaptive stress runs with isolated module and actual native helper.
Normal OBS remained open. Starting free VRAM 5812/5923 MiB.
Both passed 100 stress hops with zero retries or queue/gap faults.
Mixed trial actual Sight output/matte and four CUDA sessions passed;
no CPU warp fallback, no pressure cap needed. Complete stress traces:

| Workload | p50 ms | p95 ms | p99 ms | max ms |
| --- | ---: | ---: | ---: | ---: |
| Audio only | 32.131 | 35.189 | 36.404 | 52.377 |
| Audio + Sight | 32.885 | 39.774 | 45.068 | 45.297 |

Each run had 148 paired conversion exchanges including two
unpublished warm-up exchanges, 146 accepted wet writes, no partial
or unmatched rows. The table below covers all 146 accepted writes
per run (including pre-stress writes), not just the 100 stress hops.

| Interval | Audio-only median/max ms | Mixed median/max ms |
| --- | ---: | ---: |
| Host transport | 31.978 / 52.221 | 32.361 / 45.117 |
| Child inference wall | 31.610 / 37.216 | 31.982 / 44.679 |
| Child calling-thread CPU | 31.476 / 37.141 | 31.771 / 44.637 |
| Before child inference | 0.185 / 19.893 | 0.188 / 4.823 |
| After child inference to validated reply | 0.173 / 0.457 | 0.176 / 0.424 |
| Validated reply to accepted wet write | 0.117 / 0.176 | 0.114 / 0.240 |

Maximum values can refer to different hops. Audio-only pre-inference
latency reached 19.893 ms, demonstrating delay outside engine.run
without identifying which scheduling, socket or admission component
caused it. Neither run reproduced the earlier natural underruns.
Both had 2200 instrumented audio callbacks, p99 wall 13.475/18.154 us,
zero observed allocations, frees, locks, waits or >10 ms callbacks.
Final parser/gate verified against both retained actual traces after
the runs. No claim of improved inference latency, resolution of the
original failure, full combined suite or production deployment.

Evidence: /tmp/lll-rvc-sight.ddgq2vkd and /tmp/lll-rvc-sight.un10g_7l;
external copies under AI-Library/Audio (rvc-transport-timing directory).

## Stage timing follow-up

[Native stage timing](rvc-streaming-stage-timing.md) adds per-stage
wall, calling-thread CPU and context-switch observations, correlated
with the existing transport records. The decoder was the largest
measured stage in two passing actual FCPE CUDA trials. Privileged
scheduler tracing remains unavailable; original stall cause unresolved.
