# Experimental streaming RVC OBS adapter — 2026-12-04

> **Current follow-up (2026-12-05):** the initial 40 kHz-only/pending
> qualification notes below describe historical checkpoints.
> Later [multirate](rvc-streaming-multirate.md),
> [static encoder](rvc-streaming-static-encoder.md) and
> [session shape](rvc-streaming-session-shapes.md) work qualified
> alternate local 32/40/48 kHz voices with actual CUDA and isolated OBS.
> The fixed 40 kHz wire contract and 450 ms OBS delay are unchanged.
> No installation, broader voice compatibility or production release
> is implied.

**Actual local libobs qualification passed at 44.1 and 48 kHz. Experimental source candidate; not installed or a replacement for legacy RVC.** See [native worker qualification](rvc-streaming-native-worker.md) for the pinned voice and runtime. New ID `lll.sound.stts_rvc_streaming_filter` (display name Voice Conversion (Streaming RVC CUDA, experimental)), selected explicitly with `rvc_streaming` and `SOUND_EXPERIMENTAL=ON`. Existing ID `lll.sound.stts_rvc_filter` stays unchanged, with its legacy model controls, wire protocol and 1500 ms delay. Both share one module-local RVC resident slot to avoid two RVC sessions competing; a waiting source is cancellable, no preemption. Shared GPU cold-start lease acquired before helper launch and released after warmup/reset. Other processes are not reserved or controlled.

## Clock and transport

150 ms host hops = 6615/7200 samples at 44.1/48 kHz. Worker-only stateful rational 48-tap windowed-sinc resampling to exactly 2400 samples at 16 kHz and 6000 samples at 40 kHz back to host. 25-input-sample causal FIR delay per conversion, phase exact across hops. The worker's output starts 60 ms before the current block because of trailing model context. On each fresh epoch discard that initial 60 ms of output (first publish 3969/4320 samples = 90 ms); subsequent writes exact full hops. Preserve existing generation handshake, bounded stereo capture/delayed dry, mono wet, 10 ms wet mix ramp, and fault/counter publication. Fixed 450 ms sample delay after first Ready. Before first Ready the source passes through dry without delay; after activation, a worker fault uses aligned delayed dry. On gap >80 ms clear old dry history, invalidate wet generation and restart. Model paths/retry invalidate generation; no model/audio I/O or heap allocation in callback. Warm worker twice and reset before admitting capture. 300 ms steady socket timeout, 45 s per cold transaction; callback can independently latch underrun earlier. Automatic retries up to three with 250/500/1000 ms backoff; stable 200 successful hops replenish. Idle 30 s release. Same recovery procedure contract as legacy; distinct status/fault/pipeline/retry procs `sound_rvc_streaming_v1`, `sound_rvc_streaming_fault_v1`, `sound_rvc_streaming_pipeline_faults_v1`, `sound_rvc_streaming_recovery_v1`. Worker exit classifications now distinguish GPU headroom, CUDA runtime/query, model initialization and inference (see follow-up below); Aftermarket consumes the separate streaming ID. Original qualified v2 F0 voice plus experimental trusted local 32/40/48 kHz v2 F0 voice packages (see [package qualification](rvc-streaming-voice-packages.md)); helper/model paths explicit, pitch shift and wet/dry controls, no legacy voice picker; the standard helper has no retrieval. Child environment strips inherited LD_LIBRARY_PATH/LD_PRELOAD/LD_AUDIT and uses explicitly configured runtime path. No runtime linked into OBS for this effect. No implicit fallback to CPU or legacy conversion.

## Evidence

- RED actual registration: legacy present/new absent; GREEN both in explicit build. RED host bridge missing; GREEN 44.1/48 kHz exact counts, first output trim, reset, DC, continuous-phase tone and high-frequency rejection. Build used local libobs 32.0.1 pkg-config, existing ORT/CUDA libraries, FFTW3f/OpenSSL. No downloads.
- Actual libobs stereo speech tests, each 1000 10 ms packets (marker, wet, dry), 66 converted hops, Ready, zero retries, queue counters all zero. Dry impulse injected at sample 17, captured at sample 17 + 19845/21600 exactly. Wet tail is nonempty converted mono, stereo dry preserved. Last worker hop 48.3/77.3 ms, whole dispatch p99 20.779/26.530 us at 44.1/48 kHz; zero over-packet-budget callbacks. This measures dry transport delay, not full microphone-to-speaker delay or exact semantic wet latency; SOLA alignment and resampling add small variable offsets. The configured 450 ms is a conservative experimental choice, not minimum possible.
- Actual 48 kHz gap: 200 ms discontinuity, 1 gap, first 450 ms of captured silence peak zero, one auto retry, wet restored, no queue faults. Actual 44.1 kHz missing-helper explicit recovery: dry pass-through before initial activation, available/stale/accepted/duplicate gate passed, 83 hops and wet after repair, zero automatic retries, no queue faults. Initial dry marker intentionally not delayed while missing helper. Crash and idle branches exist in new test but were not run this pass; real cross-variant slot handoff and mono host not separately tested.
- First attempted mixed test with 5110 MiB observed initially free had a wet underrun **before** wet readiness, so Sight was never started; other GPU activity present. 147 hops in subsequent 25 s, one retry and one wet underrun. Peak observed device usage 5024 MiB, some sampled processing exceeded 150 ms. Actual callback interposition 3200 calls, p99 17.147 us, no observed heap alloc/free/locks/waits, no >10 ms callbacks. Cause of slowdown not isolated. Do not describe it as concurrent Sight qualification.
- Repeat with 6130 MiB observed initially free: actual mixed 25 s test PASS, 166 hops (fractional block accounting), uninterrupted nonempty mono wet each measured second, no retries, no input/wet overflows, wet underruns or timestamp gaps. Sight: four real CUDA sessions, warp observations 2/3/2 GPU and zero CPU/denials, real rendered output and matte overlap. Device memory peak 4019 MiB total, no adaptive cadence or audio priority. Sampled last hop times 42.3–58.9 ms; not a full per-hop latency distribution. Actual callback interposition 3200 calls p99 14.564 us/max 27.595 us, zero observed allocations/frees/locks/waits, zero >10 ms. One successful mixed trial does not guarantee arbitrary GPU contention. Evidence `/tmp/lll-rvc-sight.ugt1ece5/summary.json`, `/tmp/lll-rvc-sight.o6bfujkz/summary.json`, timestamped child logs. Baseline `/tmp/rvc-stream-obs-{48000,44100,gap,retry}.log`, build `/tmp/rvc-stream-obs-{config,build}.log`. Full ordinary Sound suite not run; no install or push.

## Build and exercise explicitly

```sh
d="$HOME/loam/.cache/dac44-onnx-c831ed0"
b=/tmp/sound-rvc-stream-obs-build
cmake -S . -B "$b" -G Ninja -DSOUND_EXPERIMENTAL=ON '-DSOUND_EFFECTS=rvc;rvc_streaming' \
  -DCMAKE_BUILD_TYPE=Release \
  -DSOUND_RVC_STREAMING_ORT_INCLUDE="$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1/include" \
  -DSOUND_RVC_STREAMING_ORT_LIBRARY="$d/cuda-runtime/libonnxruntime.so.1" \
  -DSOUND_RVC_STREAMING_RUNTIME_PATH="$d/cuda-runtime:$d/cuda-deps/nvidia/cudnn/lib"
cmake --build "$b" -j2
export RVC_OBS_BUILD="$b"
export RVC_MODELS='/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-qualification.ySTtwY'
export RVC_FIXTURES="$HOME/loam/.cache/sound-rvc-native.oJtHXm"
tests/verify-rvc-streaming-obs.sh
# mixed: use probe path printed by script (Evidence: directory)
# python3 tests/verify-rvc-sight-contention.py --workspace "$HOME/loam" \
#   --rvc-probe /tmp/rvc-streaming-obs.XXXXXX/probe --streaming-module "$b/live-latent-lab-sound.so" \
#   --rvc-worker "$b/sound-rvc-streaming-native" --rvc-model "$RVC_MODELS" \
#   --rvc-fixture "$RVC_FIXTURES/fixture-48000.raw" --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" --seconds 25
```

The wrapper is syntax-checked; equivalent constituent baseline/gap/retry/registration/host tests ran directly; interposition ran on mixed tests only. Do not install experimental build over the full running plugin. Next: stage explicit test UI, real wet onset/alignment and audible quality, longer and repeated load including GPU pressure, crash/idle/handoff, Aftermarket telemetry, and broader voice export/manifest qualification. Keep 450 ms until evidence supports reducing it. No claim of universal real-time reliability.

## Follow-up — classified faults, handoff and crash qualification

- Native RVS1 child shares the legacy typed exit code mapping (20 headroom, 21 CUDA runtime/query, 22 model initialization, 23 inference), no wire format, precision, latency, fallback or retry changes. Real missing graph RED previously reported `worker_exit`; rebuilt strict worker GREEN `model_initialization`, zero hops, stereo dry preserved, 700 callbacks, zero observed allocations/frees/locks/waits. Other new exit categories implemented but not separately induced in the actual CUDA engine. Logs `/tmp/rvc-stream-classify-{red,green}.log`, `/tmp/rvc-stream-next-build.log`.
- Actual dual-filter libobs module, deterministic protocol-only helpers: both directions (legacy owner -> streaming waiter, streaming owner -> legacy waiter) passed. Two waiters remain waiting while owner Ready, cancel one and wait destroy queue under two seconds, owner remains Ready, remaining waiter becomes Ready after owner removal. No inference/VRAM claims from these fixture tests. Evidence `/tmp/rvc-stream-handoff-final.log`.
- Actual new native CUDA helper, 48 kHz, starting free memory 6029 MiB: injected SIGKILL to only the isolated probe's own helper using existing pidfd identity check. Classified `worker_signal`, recovered Ready and wet tail, one retry, 163 lifetime hops, zero input/underrun/overflow/gap counters. 2700 actual callback observations, p99 13.816 us, zero allocations/frees/locks/waits or over-10-ms callbacks; exact initial dry marker delay retained. `/tmp/rvc-stream-crash-real.log`. No live OBS process touched.
- Aftermarket 57/57, separate streaming row contract, retained fault history, actual isolated frontend + streaming producer + protocol fixture 10/10 functional checks and OBS exit 0; five reported shutdown allocations remain unexplained. Screenshot `/tmp/am-diagnostics-rvc.veURQZ/dashboard.png`, log same directory. This is not a leak-free or actual CUDA GUI qualification.
- New handoff, missing model and crash tests included in standard wrapper; constituent checks run separately, entire wrapper/full Sound suite not rerun. Concurrent DAC44 changes excluded from checkpoint. Idle release/resume, mono, wet alignment, general voice compatibility and repeated contention remain open. No install or push.

## Voice package follow-up

[Local voice packages](rvc-streaming-voice-packages.md) preserve the original RVS1 contract and shared graph pins while accepting explicitly selected trusted 40 kHz v2 F0 exports. Second voice checkpoint parity and CPU audition passed; subsequent native CUDA/OBS alternate qualification is recorded below.

## Native model-rate follow-up

[Multirate support](rvc-streaming-multirate.md) accepts 32/40/48 kHz v2 F0 local packages while leaving the RVS1 40 kHz transport unchanged. Actual native CPU reference, parity, paced CUDA and isolated OBS qualification passed for alternate voices. One strict Miku timing trial failed before a passing repeat; both are retained. See the multirate evidence for exact rates and limitations.

## Current preparation and pitch options

[One-command package preparation and FCPE qualification](rvc-streaming-pitch.md) combines the pinned template importer and fixed-context encoder preparer. The standard CMake helper remains RMVPE. Select the separately built FCPE helper and matching package explicitly; no implicit fallback or model downloads. See [static encoder](rvc-streaming-static-encoder.md), [session dimension overrides](rvc-streaming-session-shapes.md) and [experimental GPU bridge](rvc-streaming-device-bridge.md). The 450 ms dry delay is unchanged; real wet alignment and subjective quality are still open. [Native OBS voice preparation](rvc-streaming-import-obs.md) is available with explicit local dependencies and templates. A separately qualified [native retrieval helper](rvc-streaming-retrieval.md) supports matching trusted IVF-Flat indexes and [optional live retrieval controls](rvc-streaming-retrieval-controls.md). The default-disabled mode preserves existing helper compatibility; audio wire geometry is unchanged.


## Three-workload follow-up

See [RVC, DAC44 and dual-XL Sight qualification](rvc-dac44-sight-contention.md)
for complete RVC hop traces, actual overlapping host processing intervals
and per-helper memory measurements with the optimized DAC44 and Sight
paths. Standard RMVPE remains the default; fixed-shape FCPE has a
measured local memory and processing advantage, not a quality-equivalence
claim. No change to the fixed delay or recovery behavior.


The [shared allocator experiment](rvc-shared-arena-research.md) was
rejected: RVC already uses compact arenas, additional savings were small,
and unseeded decoder randomness prevented exact PCM equivalence.
No production RVC allocator change.

## Local voice library

The [local voice library](rvc-streaming-voice-library.md) stores shared setup on explicit Save, discovers local checkpoint and package candidates asynchronously, fills the preparation form and selects the matching helper on explicit Use. Worker integrity verification still happens on activation.

## Recoverable voice selection

[Restore last activated voice](rvc-streaming-restore.md) cancels a failed or pending selection and requests normal CUDA activation of the previously activated config. It is explicit, not automatic or a GPU reservation.

## Resident-model underrun recovery

[Late-response recovery](rvc-streaming-resident-recovery.md) can reset the existing native model after a pure underrun if the reply completes within the existing deadline. The aligned dry fallback and recovery budget remain in force.

## Cooperative GPU cadence

The optional [RVC audio-pressure publisher](rvc-streaming-audio-pressure.md) uses the existing Sight/Sound protocol and in-flight timing to request reduced Longpipe cadence. Disabled by default; fixed transport delay unchanged.
