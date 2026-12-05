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
