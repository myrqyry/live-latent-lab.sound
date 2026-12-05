# Streaming RVC resident-model underrun recovery

2026-12-05. Experimental native RVC streaming. Follow-up to
[recoverable voice selection](rvc-streaming-restore.md). The original
intermittent neural restoration underrun has not been independently
reproduced with its original cause established. This change addresses
a specific reproducible timing failure: a valid live reply arriving
after the fixed-delay wet timeline has already underrun.

## Behavior and ownership

The audio callback still invalidates the wet epoch on underrun and
renders aligned dry audio. The configured 450 ms delay, 150 ms hop,
60 ms first wet trim, bounded queues and 300 ms live socket deadline
are unchanged. No new callback allocation, lock, wait or model work.

The worker may complete an already framed exchange after a pure wet
underrun, within the existing deadline, but only while its settings
revision is current and no input overflow, wet overflow or timestamp
gap is observed. A normally returned reply has validated sequence,
geometry and finite bounded samples. It is not published into a new
epoch. When a pure wet underrun remains and recovery budget allows,
the worker uses the existing bounded backoff (250/500/1000 ms), sends
the existing reset command on the same socket, validates its reply,
resets host resampling/first-block history, and restarts the existing
pipeline epoch handshake. The new capture begins with fresh input;
late old output is not replayed. Dry history is retained for the
existing fixed delay. A timestamp gap racing the epoch restart
invalidates the restarted epoch rather than being adopted as a new
fault baseline.

The existing three-attempt budget is shared by resident resets and
process retries, replenished only after 200 successful hops. An
incomplete, malformed or timed-out exchange, other fault, failed
reset, cancelled revision or exhausted budget does not authorize
socket/model reuse. The prior retirement/recovery path remains
available when budget permits. A hard timeout can still require
reloading the model. No new wire command or CUDA fallback, no second
resident model, no extra resource reservation. A resident reset is
recovery, not uninterrupted wet audio or a reduction of the configured
delay. The lifetime underrun counter and last pipeline fault remain
visible; they are not erased by recovery. The read-only
sound_rvc_streaming_resident_recovery_v1 proc reports resident_resets;
the existing automatic_retries counter includes these attempts.
Worker generation remains unchanged for a successful resident reset.

## Deterministic regression

Isolated actual libobs, protocol fixture injecting 275 ms on the
second live block after warmup reset. This exceeds the wet deadline
for that block but can still complete inside the socket deadline.
The fixture returns a distinct negative wet marker after resident
reset; restarting its process replays the original stall.

RED previous module: four wet underruns, three retries, four worker
generations, no recovered marker, terminal error. GREEN both 48 and
44.1 kHz: one underrun, one reset, one retry, generation 1, recovered
negative marker, no other queue/gap faults, exact dry marker alignment
(21600/19845 samples). Repeated-stall fixture: four underruns, exactly
three resident resets/retries, generation 1, terminal error. A 400 ms
stall exceeds the socket deadline: four underruns, zero resident
resets, three retries, generation 4, terminal error. These fixtures
qualify recovery and boundedness, not neural performance.

## Native CUDA qualification

A private Python test-only socket proxy forwards actual native
Miku FCPE worker traffic, including the real reset command, and
holds the second live reply until 275 ms from request dispatch.
It does not replace inference or synthesize wet PCM. The native
worker remains CUDA; the proxy is absent from production.
Both 48 and 44.1 kHz passed: one underrun, one resident reset/retry,
unchanged worker generation 1, nonempty mono wet output recovered,
no other queue/gap faults and exact initial dry alignment. Each
1400 instrumented callbacks, p99 10.950/9.488 us, maximum
22.221/13.685 us, zero observed allocations/frees/locks/waits or
10 ms budget overruns. This is a controlled injected transport
stall, not a natural GPU contention benchmark. Actual speech
quality and precise wet onset are not established.

Reproduce the deterministic tests via tests/verify-rvc-streaming-obs.sh.
For native injection use the instrumented probe with the actual
experimental module/data, tests/rvc-late-native-proxy.py as helper,
qualified FCPE package and matching speech fixture; set
SOUND_RVC_LATE_TEST=1 SOUND_RVC_LATE_NATIVE=1 and
RVC_LATE_NATIVE_WORKER to the absolute path of the qualified native
FCPE executable. Check GPU headroom before the native test.
Evidence /tmp/rvc-late-build/{red,green-48000,green-44100,repeat,
native-48000,native-44100,timeout,build,build-final}.log.
No production install, full combined suite, natural long-duration
contention or forced actual GPU memory denial in this pass.

### Hardened final build

After tightening the counter checks around epoch restart, the final
module passed single-stall and repeated-stall fixtures and the 400 ms
timeout fixture at 48 kHz. The final 48 kHz actual Miku FCPE proxy
trial also passed: one underrun, one resident reset/retry, generation
1, recovered wet output, no other queue faults. Each of these four
trials exercised 1400 instrumented callbacks with no observed
allocation/free/lock/wait or budget overrun. Final actual callback
p99 10.200 us, maximum 19.817 us. Logs timeout.log, final-once.log,
final-repeat.log and native-final.log. Across the nine passing
qualification runs (including pre-hardening runs): 12600 callbacks.
The original RED trial is separate. Concurrent audio-chain changes
were preserved. Full wrapper syntax checked, not rerun end-to-end.
