# Experimental Neural Codec (DAC) filter

For installation-level overrides, use **OBS Settings → Live Latent Lab →
lll.sound → Shared runtime dependencies → Configure engines → DAC**
(native worker). A configured shared path applies on the next
instance update or creation and hides its duplicate Properties field.
Leave it empty to keep automatic discovery or the existing instance
selection. See [plugin settings](plugin-settings.md).

An opt-in Linux candidate, registered as **lll.sound Neural Codec (DAC)**.
This is neural reconstruction / compression character, not a conventional
streaming audio transport codec. The qualified model is the 24 kHz mono
two-codebook DAC speech Q4_K_M GGUF described in
[codec.cpp qualification](codec-cpp-qualification.md). One or two codebooks
and wet/dry mix are exposed. The native worker can be configured centrally; the model path is per instance.
Only one active DAC worker is admitted in a plugin process. Other models
with the same geometry are not automatically qualified; the worker checks
architecture, dimensions and encoder/decoder support, not model SHA256.

## Processing and delay

Use 48 kHz OBS mono or stereo audio. Wet is mono; dry preserves stereo.
Other host rates and surround layouts are rejected. 48 kHz mono windows
are resampled with libsamplerate SINC_FASTEST inside the native process.
The 320-sample codec hop is 13.333 ms at 24 kHz. Each fixed window contains
8 hops of left context, 8 emitted hops, 4 overlapping hops, and 8 hops of
right context. Output cadence 106.667 ms, window 373.333 ms, future context
after the emitted hop 160 ms. The first capture needs 266.667 ms.
Decoder output is eight samples short at 24 kHz; its missing tail is
padded strictly outside retained context. The worker upsamples the full
window, then the host crops and smoothstep blends the previous retained
tail into the following block. Exactly 5120 output samples per host hop.
No growing sample-clock drift from the short decoded tail.

Reuses Sound's FixedDelayMonoPipeline and RtWake: bounded SPSC queues,
worker-owned processing, no inference, blocking I/O, mutex or allocation
added to the audio callback. Before readiness the source is untouched.
After readiness both paths have a fixed 400 ms delay; initial fill may
produce silence and the first transition can be audible. The filter
does not automatically adjust video sync. On failure retain delayed
stereo dry, invalidate stale wet, reap the child, and wait for model
path change or Retry model. Releasing the filter stops the child.
No automatic retry or idle worker eviction yet.

The helper is linked to the matching codec.cpp release, never into
libobs. It communicates via a private inherited Unix socket, validates
message geometry, codebook count and sequence, and uses parent-death
signaling. It requests GPU with the Vulkan build and prewarms both
codebook modes before admitting live audio; warmed requests must each
finish in 85 ms or less. Runtime request deadlines and bounded buffering
fail dry. The codec C ABI does not report per-operation device placement;
do not claim every operation is on GPU. There is no application-selected
cloud or CPU fallback. Actual CPU timings do not support this cadence.

## Build and reproduce (no installation)

Use the pinned v0.1.0 Vulkan runtime and model from the qualification
receipt. No new download is needed on the tested machine.

    root="$HOME/loam/.cache/codec-cpp-v010-qualification"
    runtime="$root/vulkan/codec-v0.1.0-bin-linux-x64-vulkan"
    model="$root/models/ibm-research--DAC.speech-Q4_K_M.gguf"
    cmake -S . -B /tmp/sound-dac-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSOUND_EXPERIMENTAL=ON '-DSOUND_EFFECTS=tts;codec_dac' -DSOUND_DAC_RUNTIME_DIR="$runtime"
    cmake --build /tmp/sound-dac-build -j2
    c++ -std=c++17 -O2 -Isrc tests/verify-codec-overlap.cpp -o /tmp/sound-codec-overlap-unit
    /tmp/sound-codec-overlap-unit
    LD_LIBRARY_PATH="$runtime/lib" GGML_VK_VISIBLE_DEVICES=0 python3 tests/verify-dac-native.py /tmp/sound-dac-build/sound-dac-native "$model"
    ffmpeg -v error -y -i "$root/dac-input.wav" -f f32le -ac 1 -ar 48000 /tmp/sound-dac-obs.f32
    c++ -std=gnu++20 -O2 -pthread -I"$(pkg-config --variable=includedir libobs)/obs" tests/verify-dac-obs.cpp $(pkg-config --libs libobs) -o /tmp/sound-dac-obs
    GGML_VK_VISIBLE_DEVICES=0 timeout 65 /tmp/sound-dac-obs /tmp/sound-dac-build/live-latent-lab-sound.so "$PWD/data" /tmp/sound-dac-build/sound-dac-native "$model" /tmp/sound-dac-obs.f32

For the offline C-ABI boundary comparison:

    ffmpeg -v error -y -i "$root/dac-input.wav" -f f32le -ac 1 -ar 24000 /tmp/sound-dac-stream.f32
    c++ -std=c++17 -O2 -Isrc -I"$runtime/include" tests/verify-codec-dac-stream.cpp -L"$runtime/lib" -lcodec -Wl,-rpath,"$runtime/lib" -o /tmp/sound-dac-stream
    LD_LIBRARY_PATH="$runtime/lib" GGML_VK_VISIBLE_DEVICES=0 /tmp/sound-dac-stream "$model" vulkan /tmp/sound-dac-stream.f32 /tmp/sound-dac-vk
    LD_LIBRARY_PATH="$root/cpu/codec-v0.1.0-bin-linux-x64-cpu/lib" /tmp/sound-dac-stream "$model" cpu /tmp/sound-dac-stream.f32 /tmp/sound-dac-cpu

## Evidence (2026-11-29)

Actual v0.1.0 release, Ryzen 7 7700 four threads and RTX 2070 SUPER Vulkan.
Single 2.304 s synthetic speech fixture, aligned to 320 samples, complete
neural reconstruction reference. Naive independently reconstructed chunks
pad the eight missing samples per block; contextual paths discard that tail.
Seam metric is mean RMS error of the first 4 codec hops of each internal
block versus whole-clip reconstruction, not perceptual listening quality.

| Emitted hop | Window | Vulkan warm median / max | CPU warm median | Seam RMS naive / context / blended (Vulkan) |
| --- | --- | --- | --- | --- |
| 106.667 ms | 373.333 ms | 26.368 / 29.571 ms | 273.013 ms | .028968 / .003680 / .001827 |
| 213.333 ms | 480 ms | 32.223 / 34.958 ms | 368.922 ms | .029127 / .005156 / .001958 |
| 426.667 ms | 693.333 ms | 46.420 / 49.197 ms | 701.584 ms | .026229 / .002172 / .001811 |

The 106.667 ms candidate reduced seam RMS by 93.7% versus independent
chunks; the first new shape may require substantially more time before
warmup. Actual native IPC worker: two/one codebook requests 33.57/33.67 ms
in final run, distinct reconstructed signals, token metadata agrees,
malformed request rejected. Actual libobs + NVIDIA OpenGL candidate:
30 processed hops in first 3.5 s, latest request 29.596 ms, finite mono wet,
live codebook change, invalid model restores stereo dry, corrected model
restores neural output. The filter was built with TTS in the same module;
no simultaneous TTS inference or multi-plugin GPU stress was measured.
No full suite, CPU live mode, subjective listening, long session, 44.1 kHz,
Windows/macOS, packaging/install or active OBS changes. This is a gated
candidate, not yet a release-ready feature.

Logs: /tmp/sound-dac-vk-fixed.log, /tmp/sound-dac-cpu.log,
/tmp/sound-dac-obs-final.log. The next qualification should exercise long
speech/music, overload/child death, callback timing and delay alignment,
idle unload, and reduce lookahead if continuity remains acceptable.

## Token effects (second checkpoint, 2026-11-29)

The filter now exposes a Token effect selector (None, Scatter, Hold).
Scatter replaces a selected percentage of entries in the residual
codebook (the sole book when using one codebook), with a configurable
seed. Replacement is always a different valid categorical index, not
an arithmetic approximation of latent amplitude. Hold repeats both
books' anchor tokens over 2–8 frames (26.7–106.7 ms). These are creative
degradation effects, not lossless audio processing. Changes apply at
subsequent worker blocks and reach the listener through the fixed-delay
pipeline; the model stays resident.

The v0.1.0 DAC implementation in
https://github.com/mybigday/codec.cpp/blob/v0.1.0/src/models/dac.cpp
uses frame-major token data (frame * n_q + codebook). The worker now
validates token count, geometry, codebook size and range before edits.
Scatter decisions are hashed by absolute frame position and seed; hold
anchors use absolute frame position too, so overlapping windows agree
on edit placement wherever the anchor is within both windows. This is
not a guarantee that encoder tokens match across context boundaries.
Controls are published in one atomic word, with no new audio-callback
work. The private protocol magic is bumped from DAC1 to DAC2; rebuild
the matching helper and plugin together. Old helper binaries fail dry.

Native Vulkan test: ordinary 38.45 ms, one book 30.13 ms, scatter 30.79 ms,
hold 29.51 ms (individual warm requests, not median comparison).
Same input produced different signals for scatter and hold, MSE versus
ordinary 0.02575414 and 0.01212222 respectively; disabling the effect and
zero scatter density restored the original PCM within 1e-12 MSE.
Actual OBS on NVIDIA: 31 initial processed hops, latest 29.557 ms,
live codebook and token changes, finite mono wet, ordinary restoration,
invalid-model stereo dry fallback and model recovery all passed.
Unit tests cover frame-major ordering, stable overlapping decisions,
hold anchors, valid token range and rejection. Existing overlap, TTS
options and retention tests passed. No full suite or listening test.

Reproduce the token unit:
    c++ -std=c++17 -O2 -Isrc tests/verify-dac-tokens.cpp -o /tmp/sound-dac-tokens
    /tmp/sound-dac-tokens

The native and OBS commands above now exercise the v2 controls.
Log: /tmp/sound-dac-token-obs.log.

### Latent support boundary

Although codec.cpp declares codec_encode_latent and
codec_decode_quantized_representation, the v0.1.0 DAC encoder resets
the latent buffer instead of populating it (dac.cpp near line 1293).
Actual CPU release test, 8 input token frames: success, 16 discrete
tokens, null latent pointer, zero latent frames/dimension. Reproduce
using the matching release headers/library:
    cpu="$root/cpu/codec-v0.1.0-bin-linux-x64-cpu"
    c++ -std=c++17 -O2 -I"$cpu/include" tests/verify-dac-latent-probe.cpp -L"$cpu/lib" -lcodec -Wl,-rpath,"$cpu/lib" -o /tmp/sound-dac-latent-probe
    LD_LIBRARY_PATH="$cpu/lib" /tmp/sound-dac-latent-probe "$model"

Do not expose DAC latent interpolation as a working feature until a real
quantized representation extraction/roundtrip is qualified. Possible
future work: upstream output of the summed RVQ projected representation,
or a verified separate model with actual latent encoding. No private
codec ABI or model modification in this checkpoint. 400 ms delay, mono
wet, idle retention, longer-stream, overload and GPU contention limits
remain. No install or push.

## Captured token phrases and reversal (third checkpoint, 2026-11-29)

Freeze captures 2–8 consecutive token frames (26.7–106.7 ms) from the
first emitted region and repeats that exact phrase across future windows.
The phase advances on the absolute token clock, including for lengths
that do not divide the eight-frame emission hop. Incoming audio continues
to be encoded; this is a token effect, not yet an inference-saving mode.
Leaving Freeze, changing its length/codebook count, discontinuous token
positions, or restarting the worker invalidates the phrase. No unbounded
history or external recording is retained.

Reverse reverses each absolute-time group of 2–8 token frames, preserving
the order of the codebooks inside a frame. Left/right context ensures
the retained overlap and emitted region have their group dependencies;
at extreme window edges a missing dependency leaves the original token.
This is not waveform reversal or BPM-synchronized slicing. All edits
remain bounded and keep output sample count and latency unchanged.

The private protocol now uses DAC3 magic with the same v2 request size.
Rebuild the helper and module together. A mismatched version fails dry.
Both new modes share the existing group-length control and atomic
settings snapshot; there is no new work on the audio callback.

Actual Vulkan native model test: Freeze held identical reconstructed
audio (MSE below 1e-12) after replacing the entire input with a different
tone, then captured different audio after leaving/re-entering Freeze.
Reverse changed reconstruction (MSE 0.01910176 versus ordinary), and
ordinary mode restored the original output. Individual warm native
requests: Freeze 28.95 ms, Reverse 29.56 ms, both within the 106.667 ms
hop. Actual OBS regression passed all five modes, codebook change,
31 initial processed hops (latest 27.381 ms), finite output, invalid
model fallback and model recovery. Token units cover non-divisor phase,
codebook/position invalidation, reversal overlap and invalid settings.
Existing overlap and ten TTS option/retention tests pass.
Log: /tmp/sound-dac-phrase-obs.log. No installation, push, full-suite,
long-session, perceptual listening, tempo tracking or latent morph
qualification. The v0.1.0 latent-output blocker remains unchanged.

## Exact Freeze reuse (2026-11-29)

For the fixed 28-token-frame live window only, Freeze now captures once,
then renders each distinct phase of the phrase at most once. The editor
can construct subsequent token windows from the captured phrase without
encoding the new PCM. Decoded PCM is retained in at most eight bounded
phase slots (280 KiB of sample payload at the native rate). Changes to
phrase length, codebooks, geometry, discontinuous origin, mode or worker
restart invalidate the cache. Non-Freeze requests still run normally.
The worker still reads/resamples incoming windows and sends resampled
output so host pacing, overlap, failure behavior and wet/dry alignment
are unchanged. The cache does not free the resident GPU model.

Actual RTX 2070 SUPER, real Q4_K_M DAC: 12 consecutive requests for each
length 2–8, different input tones on every request, compared against
a separate real codec context with caching disabled. All 84 complete
PCM windows were byte-identical. Each length required one encode;
decoder calls by length were 1, 3, 1, 5, 3, 7, 1 (length / gcd(length,8)).
Cached native PCM access mean 0.0025–0.0043 ms, excluding IPC and
resampling. Actual worker warm Freeze hit was 3.83 ms including both
resampling operations and IPC; previous uncached hit 28.95 ms was a
separate run. Ordinary/Scatter/Hold/Reverse, codebooks, live changes,
invalid-model fallback and recovery passed the real OBS tests.
Codebook changes and discontinuities were explicitly checked to
recapture. Reproduction:
    c++ -std=c++17 -O2 -Isrc -I"$runtime/include" tests/verify-dac-freeze-cache.cpp -L"$runtime/lib" -lcodec -Wl,-rpath,"$runtime/lib" -o /tmp/sound-dac-freeze-cache
    LD_LIBRARY_PATH="$runtime/lib" GGML_VK_VISIBLE_DEVICES=0 /tmp/sound-dac-freeze-cache "$model"

## Local combined upgrade candidate

CMake installs the new helper under the plugin data directory
dac-native/sound-dac-native; default filter settings discover this path.
For module-only local upgrades with a separately verified deployed
RoFormer helper, SOUND_STEM_NATIVE_EXISTING_HELPER points to that
existing helper alongside libaudiocpp.so.0. It is mutually exclusive
with the SDK rebuild option and does not package or modify that runtime.
This preserves native RoFormer availability without pretending its
missing temporary SDK is still available.

Built the existing seven-effect configuration (stem_live, yamnet, tts,
stt, diffusion, ddsp, rvc) plus codec_dac, retaining Qt settings and
diffusion docks, existing STT/SA3 runtimes and deployed native stem
helper. Real libobs registry: old 9 types, combined 10 types; native
stem picker enabled, default DAC helper discovered in staged data.
Real DAC and Soprano CPU/Vulkan playback, cancellation/recovery passed
against combined module. No unresolved dynamic dependencies or direct
codec.cpp/GGML linkage in OBS. No full-suite or simultaneous inference
qualification. Actual active installation remains unchanged while OBS
is open. Local staged candidate and pending reader service drop-in
recorded by ~/loam/.cache/sound-dac-upgrade-latest. The drop-in preserves
all existing reader options and selects the already-qualified local
Vulkan Soprano runtime. Do not claim it is active until applied and
verified; no automatic service restart or OBS exit was performed.

## Installed checkpoint and conservative latency experiment

The combined 2739702 module and matching DAC3 worker were installed
after OBS closed. All staged hashes matched; the old nine source/filter
types plus DAC (ten total) registered in real libobs, and the default
helper path and native RoFormer picker were verified. Existing native
RoFormer helper and library hashes were unchanged. The reader service
was restarted with its preserved native Kokoro/Turbo options plus the
qualified Vulkan Soprano backend. Its real local socket generated
1.920 s of valid mono PCM16 speech at 24 kHz. Rollback backup:
~/.config/obs-studio/plugin-backups/sound-before-dac-az9uKt.
Local install receipt: ~/loam/.cache/sound-dac-upgrade-latest
(points to the candidate directory). No remote push.

The experimental CMake option SOUND_DAC_LOW_LATENCY defaults OFF.
When ON, the host delay is 360 ms instead of 400 ms (17280 vs 19200
samples at 48 kHz); the warm worker gate is tightened to 65 ms from
85 ms. Codec geometry, token phase, overlap, worker protocol, and
output clock remain identical. The delay is a build-time choice, not
a setting that can disrupt an active filter timeline. Both variants
passed real OBS audio capture, codebook changes, all token modes,
failure and recovery. The expanded fixture also checks settled
stereo dry against exact delayed input samples; both passed.
360 ms candidate: 31 initial hops, latest processing 22.714 ms.
Installed 400 ms module: 31 hops, latest 24.589 ms. These are individual
measurements, not an inference speed comparison. RED expected 360
against old module correctly reported 400. Logs:
 /tmp/sound-dac-low-delay-obs.log
 /tmp/sound-dac-installed-obs-final.log

The 360 ms build is deliberately NOT installed; default remains 400.
Long sessions, heavy simultaneous GPU workloads, wet perceptual
quality and lower context geometry remain unqualified. No full-suite
claim. The installed reader and module were not altered again.

## Host-rate Freeze reuse and GPU contention

The native worker now supplies downsampling lazily to the codec adapter.
A captured Freeze phrase needs no further input resampling, even when
a previously unseen phase still needs decoding. For a cached phase,
advance the token editor's absolute clock without constructing a token
buffer. A second bounded cache retains the clamped 48 kHz output, keyed
by the exact native phase and encode generation. Recapture, geometry
changes and all non-Freeze encodes invalidate host-rate entries.
At most eight host-rate windows (560 KiB PCM payload) in addition to
the existing 280 KiB native cache. Incoming socket data is still read
and validated, and host overlap, dry timing and packet cadence are
unchanged. The protocol remains DAC3.

Actual installed worker vs candidate, RTX 2070 SUPER, two resident
native contexts, 126 complete host-rate output comparisons (seven
phrase lengths, changing inputs, codebooks, recapture, ordinary,
scatter, hold and reverse): all byte-identical. Median of 28 paired
warm cached requests: 1.9397 ms installed vs 0.0454 ms candidate,
including IPC. Installed-vs-installed negative control correctly
failed the speed threshold (2.0452 vs 2.0086 ms). Timing is workload
dependent; not a claim about full OBS audio callback time.
The native reference test also verifies 84 byte-identical windows,
one input-provider call and one encode per phrase length, and
length/gcd(length,8) decodes. Token, overlap and native IPC tests pass.

Optional sustained acceptance extends the real OBS fixture with
ordinary reconstruction for 5–120 seconds. Separate resident Vulkan
Soprano synthesis is repeatedly requested during the entire test
without changing the active reader service. The initial 360 ms candidate
passed 30 s continuous audio (1,440,000 frames, 279 hops; once-per-second
sampled median/max processing 36.308/48.965 ms), all modes and
recovery, alongside 363 speech requests over the full test.
A later 45 s run with the optimized worker passed sustained processing
(2,160,000 frames, 420 hops, sampled median/max 37.477/56.439 ms)
but failed the subsequent recovery check. The fixture had been
sleeping without sending audio while waiting for reload, then trying
to catch up on its original packet clock. The recovery fixture now
continues to send audio at the real-time clock while loading, waiting
for at least 12 new successful hops before its settled wet check.
This identifies a test artifact candidate, not proof of the failure's
root cause until retested.

Reproduction with matching assets and built module/helper:
    python3 tests/verify-dac-worker-cache.py "$old_helper" "$new_helper" "$model"
    python3 tests/verify-dac-contention.py "$root" "$probe" "$module" "$PWD/data" "$helper" "$pcm48" 360 --seconds 45
The first command requires the matching runtime lib directory in
LD_LIBRARY_PATH. The stress probe is built from verify-dac-obs.cpp
using the same libobs command as above. Logs in /tmp:
sound-dac-resample-red.log, sound-dac-resample-green.log,
sound-dac-freeze-cache-lazy.log, sound-dac-360-contention.log,
sound-dac-final-contention.log, sound-dac-continuous-recovery.log.
Sampled processing times are not the maximum across all blocks.
The stress fixture repeats the short speech PCM; it is not a
long varied music quality test or full multi-plugin stress test.

Idle retention was reviewed: the current host treats a timestamp
gap as a fault and requires explicit retry, and the worker's
GPU-slot ownership lasts until destruction/failure/reconfiguration.
Do not add an inactivity kill timer without a distinct suspended
state, callback activity handshake, epoch-safe resumption and
tests proving aligned dry output and automatic re-prime. No idle
eviction or active installation changes in this checkpoint.

Final continuous-recovery run with optimized worker and 360 ms host:
45 seconds, 2,160,000 captured frames, 419 hops, sampled median/max
38.360/45.776 ms. All five modes, codebook changes, exact dry alignment
and model recovery passed (18 new hops during 2.5 s recovery input).
443 successful Vulkan Soprano requests across the entire test, median
120.082 ms and max 168.798 ms. Correcting the fixture removed the
observed failure in this run, but does not establish its sole cause
or guarantee recovery under arbitrary GPU load. The installed 400 ms
version and active service are unchanged; the 360 ms candidate
remains opt-in pending broader workload qualification.

## Idle resource release and reactivation

The DAC filter now supports "Unload after no audio (seconds; 0 = keep
loaded)", default 30 seconds, range 0–600. Idle means absence of audio
callbacks, not low signal amplitude. Silent but continuously delivered
audio is still active. On timeout the worker faults the current wet
epoch, closes/reaps its native process, releases its GPU slot and
publishes a distinct suspended state. A callback activity sequence
prevents losing an arrival during shutdown. Returning audio starts a
fresh worker, prewarms both codebook modes and re-primes wet via the
existing epoch handshake. An actual failure is still separate and
requires explicit retry or model change. The one-worker admission
policy remains; if another instance occupies the slot on wake, the
returning filter now waits dry and retries admission automatically.
See the GPU handoff checkpoint below.

After the first readiness, delayed dry stays at the configured delay
through suspension and reloading. Timestamp discontinuities clear
the existing dry history on the callback, preventing stale pre-gap
PCM from replaying; this bounded clear allocates nothing and occurs
only on discontinuity. The resumed dry buffer fills with silence
for one fixed delay. Before the first readiness, the filter still
passes dry through without delay. Freeze phrases are intentionally
not preserved across worker eviction. A short timestamp discontinuity
before idle suspension remains a fault, not an automatic reload.
Worker PID telemetry is available separately via sound_dac_worker_v1.

Real OBS negative control using the old 360 ms module failed eviction
and resumption as expected. New 360 ms candidate passed: worker PID
3838636 was reaped, replacement PID 3839034 restored wet, and resumed
stereo dry was exact sample-for-sample, including zero initial fill.
Standard 400 ms candidate also passed (old PID 3841122, new 3841813),
including the keep-loaded option. Both ran all five modes, model
failure and recovery, and codebook changes. Shared DDSP pipeline and
RVC generation recovery tests, plus ten TTS regression tests, passed.
Logs: /tmp/sound-dac-idle-red.log, /tmp/sound-dac-idle-green.log,
 /tmp/sound-dac-idle-standard.log.
Test uses SOUND_DAC_IDLE_TEST=1 with verify-dac-obs.cpp and a two-second
idle threshold; 30-second default is the chosen operational policy.
Verified process reaping, not an exact GPU memory delta. Multi-instance
handoff, full-suite and simultaneous heavy GPU contention during
reactivation remain unqualified. No install/push.

## GPU admission handoff (2026-12-04)

DAC and DAC44 share their existing single GPU worker slot. Contention
is now a recoverable wait (`waiting_gpu` in the existing status proc),
not a model error. The control worker polls the slot every 50 ms, checks
stop and configuration revision before launch, and never preempts an
active owner or spawns another child while the slot is held. The audio
callback and existing delayed-dry path are unchanged. Waiting is not FIFO;
if an owner stays active indefinitely, the contender can remain dry.
An actual initialization or processing failure still requires explicit retry.

Run the real libobs probe from the reproduction command above with
`SOUND_DAC_HANDOFF_TEST=1`. It creates a resident worker, two contenders,
cancels one, releases the owner, and verifies the other obtains a new
native PID and reaches real model readiness without a Retry click.
Both DAC (Vulkan) and DAC44 (CUDA) failed against their earlier binaries
and passed with the new code on the RTX 2070 SUPER. These are separate
per-codec tests, not a mixed-codec fairness or VRAM measurement.

The paced real OBS regression also passed for both codecs, including
latent/token effects, failure and explicit recovery, exact delayed dry,
idle unload/reaping, reactivation and keep-loaded mode. DAC44's deadline
warning occurred during the recovery exercise; aggregate test passed.
Logs: /tmp/sound-cubic-handoff-{red,green}.log,
/tmp/sound-cubic-dac44-{red,green}.log, and
/tmp/sound-cubic-{dac,dac44}-regression.log. No production installation,
push or full unrelated suite run. Remaining: mixed-codec handoff test,
Sight/Sound shared resource admission and persistent initialization guard.

## Shared GPU initialization admission v1 (Linux, 2026-12-04)

Sight and Sound independently ship the same worker-side lease protocol.
Both open `lll-gpu-init-v1.lock` inside the private user runtime directory
(`XDG_RUNTIME_DIR`, or `/run/user/<uid>` if unset). An explicit
`LLL_GPU_INIT_LOCK_DIR` override must be the same existing private
user-owned directory for all participants; primarily for isolated tests.
Directory and file ownership/mode/type are validated; symlink final
components are rejected. Never unlink the lock file while a participant
may have it open. No daemon, network, package dependency or OBS UI lock.

The nonblocking exclusive OS file lock covers only cold initialization:
RTMW detector/model warmup, native diffusion generator/live context load
(including the existing cold CUDA headroom check), and DAC/DAC44 helper
startup and warm-speed checks. It is released on ordinary completion or
failure; process exit releases its descriptors. Sound reports `waiting_gpu`
and checks cancellation/revision while polling at 50 ms. Sight reports a
busy admission error and uses existing explicit retry/reapply behavior.
A lock setup failure is distinct and fails closed; CPU diffusion bypasses
this admission. Existing per-plugin resident slots, persistent crash
markers, idle eviction, audio timing and CUDA headroom checks are retained.

This coordinates simultaneous cold starts, not actual VRAM reservations,
per-device scheduling or priority/fairness. Resident inference can continue
concurrently. It does not constrain older/unmodified modules, third-party
GPU allocations, or orphaned helper processes. Remaining backends (including
separate sidecars) are not covered. No Windows/macOS behavior is claimed.
Both copies of the header must retain identical v1 behavior.

Real OBS `SOUND_GPU_INIT_LOCK_TEST=1` probe for DAC and DAC44 holds the
shared lock, observes `waiting_gpu` with PID zero, releases it, waits for
real native warmup/readiness, then acquires the same inode while the
codec remains resident. Both passed; existing `SOUND_DAC_HANDOFF_TEST=1`
passed for each codec. Old DAC binary failed the shared-lock test. Sight
RTMW and seven OBS regressions passed independently. Simultaneous
mixed-plugin production workload and full unrelated suites remain
unqualified. No installation or push. Logs /tmp/lll-shared-*.log.

## Explicit recovery from Aftermarket (2026-12-04)

DAC, DAC44, DDSP and RVC expose `mqr_inference_recovery_v1` for an optional read-only availability/revision query and explicit revision-checked retry of a failed worker. The action reuses the existing revision/wake and dry pipeline policy; it does not stop healthy sessions, change settings, bypass admission or mark a queued retry ready. DDSP/RVC retain bounded automatic recovery. Actual DAC/DAC44 OBS tests with `SOUND_RECOVERY_PROC_TEST=1` terminated only their isolated child helpers, rejected stale/duplicate requests, recovered real wet audio and retained exact 400/480 ms aligned dry delay; both passed. DDSP/RVC endpoints compiled in the combined module but were not separately exercised. No production install or push. Logs /tmp/sound-recovery-*-probe.log.

### Remaining explicit recovery qualification
The opt-in `SOUND_EXPLICIT_RECOVERY_TEST=1` on the real DDSP and RVC OBS probes creates a private temporary missing asset alias, repairs that alias without changing the source settings, and invokes the revision-checked recovery endpoint. DDSP passed (84 real hops, wet synthesis restored, stale/duplicate rejection). RVC accepted and rejected stale/duplicate requests, but the first 20-second observation yielded zero hops; a longer cold-start/steady-output split reached ready with seven hops, then failed strict wet-tail validation, with a worker deadline/rejected-audio warning. An unrelated CUDA workload was observed; attribution is not established. RVC runtime recovery remains unqualified; do not lower the existing deadline or switch CPU to pass. Logs `/tmp/lll-explicit-ddsp.log`, `/tmp/lll-explicit-rvc.log`, `/tmp/lll-explicit-rvc-long.log`. Probe remains opt-in and records failure accurately.

### Follow-up qualification — 2026-12-04

Explicit RVC recovery now passed at both supported rates on the RTX 2070 SUPER using the current combined module and pinned native CUDA worker, with existing deadline and wet-tail requirements unchanged. The stronger probe requires zero automatic retries after the explicit request. 48 kHz: 23 hops, last processing 348.3 ms, dispatch p99 11.762 us, zero over packet budget. 44.1 kHz: 23 hops, last processing 316.6 ms, dispatch p99 11.131 us, zero over packet budget. Initial dry fallback, rejected stale/duplicate revisions, successful explicit request, and sustained wet tail all passed. DDSP recovered 84 hops at each rate. Model-free RVC generation recovery and window tests passed.

The earlier RVC wet-tail failure remains valid. Another 48 kHz repeat began with only 3037 MiB free (below the native worker's existing 4000 MiB cold-start headroom requirement) and failed closed with zero hops. The successful 48/44.1 kHz starts observed 6094/5994 MiB free respectively; the exact reason for the failed child is not exposed by the generic parent error. These results qualify explicit recovery under the observed sufficient-headroom conditions, not arbitrary concurrent workloads or proof that memory alone caused previous failures. No CPU fallback, modified inference deadline, stopped user workload or production installation.

Both explicit recovery cases are now included at each rate in the standard DDSP/RVC qualification scripts. The full scripts were not rerun in this pass; their new cases ran directly against the existing combined module with pinned assets. Logs: `/tmp/lll-rvc-explicit-48000-controlled.log`, `/tmp/lll-rvc-explicit-44100.log`, `/tmp/lll-rvc-explicit-48000.log` (failed low-headroom repeat), `/tmp/lll-ddsp-explicit-{48000,44100}.log`.

### RVC fault classification (2026-12-04)

`sound_rvc_fault_v1` exposes a bounded fault code for the current failed revision. Updated native helper uses process exit codes 20 (insufficient GPU headroom), 21 (CUDA runtime/query), 22 (model initialization), 23 (inference); the existing request/reply wire format and deadlines are unchanged. Older helper exits remain unspecified. Parent separately distinguishes spawn failure, observed deadline, worker signal, transport failure, rejected/invalid replies, pipeline fault and configuration. Natural child status is collected only on worker-side transport failure with at most 50 ms bounded observation; no callback I/O or new fallback. Retry/healthy/idle state clears the prior fault.

RED actual missing-helper OBS probe lacked the proc; GREEN five isolated exit/spawn cases with preserved dry audio. Real updated CUDA child under observed 3309 MiB free reported `gpu_headroom` before model access (the deliberately expected model-initialization test consequently failed); repeat with 5460 MiB free and missing model reported `model_initialization` and passed. Real positive 48 kHz retry with 5951 MiB free at start reached ready, then reported `pipeline_fault`, seven hops, one automatic retry and failed wet-tail qualification. This is a distinct observed transport failure, not a proven memory denial or deadline cause. Model-free RVC generation/window tests passed. New fault cases are included in the standard script; full script not run. Evidence `/tmp/lll-rvc-fault-tests.PhI1wx/`, `/tmp/lll-rvc-fault-red.log`. No installed helper/module changed. Concurrent DAC44 pressure/transport work preserved.

### RVC transport isolation and cooperative admission (2026-12-04)

RVC now reuses the shared fixed-delay transport counters added for DAC44. `sound_rvc_pipeline_faults_v1` exposes lifetime input overflows, wet underruns, wet overflows, timestamp gaps and the last observed pipeline fault, including after an automatic recovery. Current error classification identifies a single observed category when unambiguous; multiple simultaneous observations remain a generic pipeline fault, with all counts retained. Timestamp discontinuities invalidate wet transport and clear stale dry history, preserving the existing 1.5 s delay. The audio callback adds no allocations, locks, or blocking operations.

RVC cold initialization takes the same shared GPU admission lease as Sight and DAC/DAC44; local resident contention and occupied shared admission report `waiting_gpu` and remain cancellable without spending the automatic retry budget. Lease is released after warmup; this is not steady-state GPU scheduling or a reservation against external CUDA processes. Existing deadlines, model/headroom rules, and dry fallback remain intact.

RED: deliberately stalled protocol-only helper through the actual OBS RVC filter reproduced `pipeline_fault`, but the counter proc was absent. GREEN: three wet underruns, no input/ wet overflow or timestamp gaps, retained `wet_underrun` classification. Isolated held-lock probe observed `waiting_gpu` then `ready` after release. Real updated CUDA helper and actual 48 kHz OBS explicit recovery with 5966 MiB initially free: 23 hops, valid wet tail, zero automatic retries, zero transport fault counters, 330.4 ms final processing, 16.470 us p99 dispatch and zero packet-budget violations. RVC generation/window and shared queue-fault unit probes passed. Test fixture is protocol-only, not model qualification; actual real-model run separate. Prior spontaneous mixed-load fault was not reproduced in this positive run, so its exact cause remains unproven. Timestamp-gap branch was not separately fault-injected and mixed-load stress/full qualification script were not rerun. New fixture cases included in standard RVC script. No installation/push. Evidence `/tmp/lll-rvc-pipeline-{red,green,real,fixture-final}.log`, `/tmp/lll-rvc-admission.log`.

### RVC discontinuity and sustained mixed-load qualification (2026-12-04)

`SOUND_RVC_TIMESTAMP_GAP=1` in the real libobs probe advances the capture and wall clocks by 200 ms after an established wet tail, sends one second of silence and then resumes speech. The protocol fixture and actual CUDA helper both passed: 48000 quiet frames with peak exactly zero (no stale delayed dry leakage), one timestamp gap, zero queue faults, one automatic retry, Ready and wet tail restored. Actual CUDA run began with 6119 MiB free; p99 dispatch 15.198 us, zero over packet budget. Both gap cases are in the standard RVC script; the full script was not rerun.

`SOUND_RVC_STRESS_SECONDS` now qualifies every one-second wet block and uninterrupted Ready status after warmup, requiring full mono conversion, signal power and zero retries. Standalone actual CUDA run: 20 s, 40/40 expected hops, zero transport faults, sampled last-hop times 289.4–393.7 ms, p99 dispatch 21.360 us, no over-budget packets. The new `tests/verify-rvc-sight-contention.py` runs actual CUDA RVC and Longpipe probes with private admission directory, waits for initial wet audio, records timestamped child logs and sampled GPU utilization/memory, and checks real matte production during audio sampling. Mixed run: 25 s, 46/50 expected hops, one retry and one wet underrun, no other queue or timestamp faults; strict audio qualification FAILED. Sight passed with four CUDA sessions, three warp observations (2, 3, 2 GPU warps, no CPU warps or denials), actual rendered output and multi-flow success. Total observed device memory peaked at 5223 MiB. Sampled RVC last-hop time reached 568.3 ms (500 ms hop interval). The underrun occurred near the end of the overlapping processes, after the last logged matte/output check; timing does not isolate Sight as the sole cause or rule out other workloads. This is an actual reproduced wet-starvation failure, not evidence that all mixed workloads are unreliable. No deadline, latency or fallback changes in this pass.

Evidence `/tmp/lll-rvc-gap.log`, `/tmp/lll-rvc-gap-cuda.log`, `/tmp/lll-rvc-stress-baseline.log`, `/tmp/lll-rvc-sight.bgh1k2yv/summary.json` and corresponding timestamped audio/video logs. Next: qualify RVC participation in the existing opt-in audio-pressure protocol with RVC-specific hop thresholds and compare strict mixed-load results; preserve fixed 1.5 s delay and avoid silent CPU fallback.
