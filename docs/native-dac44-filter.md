# Experimental native DAC44 filter

**lll.sound Neural Codec (DAC44)** (source ID `lll.sound.dac44_filter`)
is a separate opt-in Linux native OBS filter. The existing 24 kHz
speech DAC keeps its ID, model, worker protocol, settings and behavior.
The new filter uses the pinned 44.1 kHz nine-codebook model and split
decoder from [DAC44 Latent Lab](dac44-latent-lab.md).

## Use

Add the filter to a mono or stereo audio source with OBS audio set to
48 kHz. Select a trusted prepared model directory containing
`encoder_model.onnx` and `split-v1/{rvq,latent_decoder}.onnx`.
The model picker follows the shared Sound model directory preference
(family dac44, subdirectory DAC44), and the helper defaults to the
installed plugin data directory. No automatic download, cloud use or
CPU-only retry. CUDA runtime, cuDNN and the exact prepared model must
already be provisioned.

Controls:
- Residual codebook quality: 1–9 in half-book steps. Fractional residual
  contribution, not interpolation of integer code indices.
- Latent effect: Live reconstruction or Latent freeze / morph.
- Freeze length: 2–8 codec frames (23–93 ms), captures the current
  projected latent phrase from the emitted center of the next window.
- Morph toward frozen latent: 0–100%; 0 is ordinary neural reconstruction,
  100 repeats the frozen latent, intermediate values interpolate before
  neural decoding. This is not a second-source morph; the offline lab
  supports two distinct clips.
- Wet/dry: mono neural wet, stereo dry. Both paths are delayed after
  readiness. Switching off the freeze effect, changing freeze length or
  quality, or reloading the worker releases the old phrase.
- Unload after no audio: default 30 seconds; zero keeps loaded. Audio
  callback absence, not silence. Returning audio reinitializes and
  prewarms. Retry explicitly after a fault.

One shared process-wide admission slot for the speech DAC and DAC44
prevents simultaneous codec instances from silently exhausting GPU memory.
A second instance waits dry rather than displacing an existing one;
it automatically acquires the slot after release if it has not been
cancelled or reconfigured. The existing status proc reports `waiting_gpu`.
See [GPU admission handoff](native-dac-filter.md#gpu-admission-handoff-2026-12-04)
for scope and verification.

## Experimental optimization setup

All options are independent and disabled unless explicitly selected.
Use the rebuilt native helper, compatible CUDA/ONNX Runtime/cuDNN and
OpenSSL development libraries at build time. The model root must contain
the original trusted pinned DAC44 package described above. No model
weights are bundled, and these options do not enable CPU fallback.

| Environment variable (set to 1 before launching OBS) | Behavior |
| --- | --- |
| `SOUND_DAC44_LIVE_CROP` | Compute the decoder's required output region only; preserves the full wire shape |
| `SOUND_DAC44_LIVE_ENCODER` | Reuse CUDA backbone activations on contiguous matching PCM; reseed otherwise |
| `SOUND_DAC44_COMPACT_ARENA` | Use ORT kSameAsRequested CUDA allocation growth; no precision change |
| `SOUND_DAC44_SHARED_ARENA` | Share the compact environment allocator across the four sessions; requires all three flags above |

Generate the derived graphs from the pinned source models and prepare
the separate packages explicitly. Run the following in the repository
with Python 3.11+ and compatible ONNX/NumPy installed. Use a separately
prepared model root and a new candidate directory; do not overwrite
original models or existing packages. The helpers verify exact
qualification hashes, so a different export or serialization must be
requalified, not bypass the checks.

```sh
# Set model_root and candidates to your own absolute local paths.
mkdir -p "$candidates"
python3 tests/dac44_decoder_crop.py   "$model_root/split-v1/latent_decoder.onnx" "$candidates/latent-decoder-crop.onnx"
python3 tests/dac44_partial_encoder.py "$model_root/encoder_model.onnx" "$candidates"
python3 tools/prepare-dac44-live-crop.py "$model_root" "$candidates/latent-decoder-crop.onnx"
python3 tools/prepare-dac44-live-encoder.py "$model_root" "$candidates"
# Select model_root in the filter and launch with the rebuilt helper.
SOUND_DAC44_LIVE_CROP=1 SOUND_DAC44_LIVE_ENCODER=1 SOUND_DAC44_COMPACT_ARENA=1 obs
```

Unset the flags (or set them to 0) and restart OBS to select the
ordinary path. Missing or invalid explicitly requested packages fail
startup and retain the existing dry/fault behavior, rather than silently
switching graphs. The 480 ms fixed delay and 85 ms live IPC deadline
remain unchanged. The partial path also warms actual shifted windows
before readiness. The cache is private to the worker's model epoch;
gaps, mismatched overlaps and worker retirement invalidate it.

Read the detailed [decoder crop](dac44-decoder-crop.md),
[partial encoder](dac44-encoder-specialization.md),
[compact allocation](dac44-compact-arena.md) and
[mixed-workload qualification](sight-sound-contention-qualification.md).
The options have real isolated libobs and CUDA evidence on the local
RTX 2070 SUPER, not broad music listening evaluation, lower-VRAM hardware
coverage or universal deadline guarantees. The complete Sound plugin
suite and updated installation remain unqualified.

## Timing and isolation

48 kHz host / 44.1 kHz codec ratio is exactly 160:147. A worker-owned
32-tap Hann-windowed sinc phase table derives its phase from absolute
integer sample coordinates, so emission alternates between 4458 and
4459 host samples and never drifts. Input capture retains bounded context
and a sinc guard. 36-frame fixed neural windows, with 12 left context,
8 emitted, 4 overlapping and 12 right context frames; the previously
decoded overlap is resampled at the same host sample positions and
smoothstep blended. No resampling or inference in the audio callback.
The emitted interval is 92.88 ms, not the model's total latency.

480 ms fixed host delay (23,040 samples), with initial undelayed bypass
before readiness. The first neural capture needs approximately 279 ms
of host audio; the extra delay is deliberately conservative. Before
admitting live audio, warm all 17 allowed quality selections and freeze,
then time representative warmed shapes (75 ms admission limit); runtime
IPC requests have an 85 ms timeout. Actual callback consumption or queue
overflow can independently fault the epoch. Worker timeout or death
invalidates obsolete wet, retains delayed stereo dry, reaps the isolated
process and waits for Retry/model change. Timestamp discontinuity clears
old dry history, and faulted dry remains fixed-delay. There is no
automatic video sync adjustment. This is not zero-latency audio.

The existing FixedDelayMonoPipeline gains bounded variable read/write
lengths, preserving its original fixed-length entry points. Capture
and wet queues remain bounded and the same generation/consumer
acknowledgement handshake is used. Private socket protocol DAC4 validates
fixed request geometry, sequence, quality/length/mode/amount and finite
PCM; no network listener, no direct ORT/cuDNN/CUDA dependency in the OBS
module. Native child requests CUDA explicitly and inherits a scoped,
explicit runtime search path, excluding inherited loader overrides.
Worker-local frozen latent storage is at most 1024 x 8 floats. The
parent reaps the worker on shutdown; the child has parent-death signaling.
No cloud use. Only mono/stereo 48 kHz hosts qualify; other layouts/rates
are rejected rather than mislabeled.

## Configure and test

See the offline lab for model preparation and private CUDA dependencies.
With prepared model root and SDK headers:

```sh
root="$HOME/loam/.cache/dac44-onnx-c831ed0"
ort="$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1"
ffmpeg -f f32le -ar 44100 -ac 1 -i "$root/cli-qualification/speech.f32" \\
  -f f32le -ar 48000 -ac 1 "$root/speech48.f32"
cmake -S . -B "$root/obs-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \\
  -DSOUND_EXPERIMENTAL=ON -DSOUND_EFFECTS=codec_dac44 \\
  -DSOUND_DAC44_ORT_INCLUDE="$ort/include" \\
  -DSOUND_DAC44_ORT_LIBRARY="$root/cuda-runtime/libonnxruntime.so.1" \\
  -DSOUND_DAC44_RUNTIME_PATH="$root/cuda-runtime:$root/cuda-deps/nvidia/cudnn/lib" \\
  -DSOUND_DAC44_TEST_MODELS="$root" -DSOUND_DAC44_TEST_PCM="$root/speech48.f32"
cmake --build "$root/obs-build" -j2
ctest --test-dir "$root/obs-build" --output-on-failure
```

The default quarantined module never registers DAC44. The opt-in clock
test needs no model; real worker and libobs tests need the supplied model
directory and 48 kHz fixture. Optional SOUND_DAC44_STRESS_SECONDS=30
extends the paced OBS test.

On Linux, optional `LLL_GPU_AUDIO_PRIORITY=1` retains the existing shared
GPU initialization lease through the entire DAC44 worker lifetime rather
than releasing it after warmup. Updated Sight Longpipe will wait
cancellably before loading CUDA/Auto sessions, passing the source through
until admitted. This is a conservative opt-in cold-start policy; it can
defer visual loads indefinitely while DAC44 remains resident and other
clients of the existing lease see busy admission. Already-resident GPU
work and external consumers are not preempted, so this cannot guarantee
the audio deadline. Default mode is unchanged. See
[sight/sound contention qualification](sight-sound-contention-qualification.md)
for the actual protected and ordinary workload tests.

The independent opt-in `LLL_GPU_ADAPTIVE_CADENCE=1` publishes cooperative
audio pressure using successful-hop processing time. At 65 ms or higher
the worker attempts to hold a separate exclusive pressure lease; eight
consecutive samples at or below 55 ms clear it, as does idle or worker
retirement. Compatible Longpipe consumers use a per-filter 4 Hz cadence
cap while the signal is present. This does not alter the 85 ms transport
deadline, guarantee a successful hop, or stop previously submitted GPU
work. Transition logs report actual pressure publication and release.
The default remains off.

### Fault diagnostics

The native worker transport reports the observed failure class and
stage (request header/PCM or reply header/PCM), request sequence,
transferred bytes, errno, elapsed milliseconds and warmup flag.
A single request retains its 85 ms live / 40 s warm transport budget;
each poll is now bounded by the remaining time and cancellation is
checked before I/O. This does not guarantee hard real-time scheduling.

`sound_dac44_transport_failure_v1` returns the last transport or reply
validation failure and its model revision. It persists across retry as
historical evidence; an empty reason means no recorded transport failure.
Explicit stop/revision cancellation does not overwrite it. A timeout
means the parent did not receive the expected data before its deadline,
not proof of GPU saturation, OOM, or a terminated child.

`sound_dac44_pipeline_faults_v1` exposes lifetime observations of input
overflow, wet underrun, wet overflow and timestamp discontinuities.
Independent counters may overlap; they are not a mutually exclusive
first-cause classification. Queue counters change only on failure paths.
Per-epoch fault logs report counter deltas; logs and snapshots are
worker-side/read-only, with no new callback allocation or blocking I/O.
Aligned delayed-dry fallback, explicit retry, and latency settings are
unchanged. See the contention qualification for actual fault injection
and an adaptive mixed run with real pressure publication.
 The glibc interposition probe detects
observed allocations/frees, mutex/condition waits and callback timing;
it cannot detect every possible hidden allocator or OS-level stall.

## Qualification (2026-12-02)

- 600 rational-clock blocks, 2,674,938 emitted host samples, exactly
  the expected floor of the cumulative codec clock; 997 Hz round-trip
  RMS error 4.22639e-6, peak 9.54553e-6, using identity model conversion.
- Actual CUDA worker: exact frozen reconstruction despite different
  input, zero morph amount restores live reconstruction exactly,
  midpoint differs from a PCM crossfade (MSE .00059113772),
  recapture changes signal (MSE .038099358), fractional quality affects
  output and malformed quality rejected.
- Real libobs isolated single-effect and combined builds: 480 ms exact
  stereo dry alignment after deliberately killing the child; retry
  restored mono wet; idle unload reaped the process and returning audio
  started a fresh one; resumed dry exact including initial zero fill.
- Combined module 30 s paced stereo input: 1,440,000 samples, 320
  processed windows, once-per-second sampled median/max 48.689/51.647 ms
  (not the true per-window max). Live quality, freeze, morph and normal
  mode transitions, intentional fault, retry, idle reactivation passed.
  5,280 callbacks measured, p99 9.918 us, max 47.308 us, zero observed
  allocations, frees, locks, waits and callbacks exceeding 10 ms.
- Existing speech DAC actual OBS test on combined module passed all
  previous token effects, exact 400 ms dry alignment and recovery.
  Eight existing ring/queue/overlap/token/DDSP/RVC recovery regressions
  passed. FARGAN core and OBS CTests passed; corrected its display label
  to the permanent lll.sound namespace, without changing its source ID.
- Real module registry: preserved original ten types; combined 12 types
  including DAC44 and previously committed FARGAN. Stem picker remains
  enabled. Prepared model library copy checked against all four SHA256s.

No claim about cross-platform operation, 44.1 kHz/surround host input,
long varied music listening quality, exhaustive system regression,
or simultaneous heavy inference from unrelated plugins. Dedicated
long-run contention and reduced-delay qualification remain future work.

DAC44 also participates in [shared GPU initialization admission v1](native-dac-filter.md#shared-gpu-initialization-admission-v1-linux-2026-12-04) with Sight; the lease is released before steady live codec inference.

### Experimental live decoder crop

The native worker supports an explicitly prepared, checksum-pinned
live-only decoder specialization with `SOUND_DAC44_LIVE_CROP=1`.
The default remains the full decoder. The existing wire geometry,
480 ms delay and 85 ms deadline are unchanged. See
[dac44-decoder-crop.md](dac44-decoder-crop.md) for preparation,
measured actual OBS results, numerical differences and qualification
limits. Do not enable against a model root missing the verified crop
package; explicit invalid selection fails startup and uses the existing
failure/dry policy.

### Experimental device-resident partial encoder

The independently prepared `split-v1/live-encoder-v1` package enables
the partial live encoder with `SOUND_DAC44_LIVE_ENCODER=1`. It retains
a worker-owned CUDA activation cache across contiguous, bitwise-matching
PCM windows and reseeds on mismatch. The original encoder remains
default. It can be combined with the optional live decoder crop.
See [dac44-encoder-specialization.md](dac44-encoder-specialization.md)
for package preparation, exact tested code/output parity, concurrent
qualification and additional session-memory limitations. No change
to audio delay or transport deadline.

### Experimental compact CUDA allocation

`SOUND_DAC44_COMPACT_ARENA=1` independently selects the
kSameAsRequested CUDA arena growth strategy. With both opt-in
model optimizations it reduced measured helper VRAM by roughly
300–400 MiB in local qualification. The default policy is unchanged.
See [dac44-compact-arena.md](dac44-compact-arena.md) for tested
memory/latency tradeoffs and limitations.


See [shared compact arena qualification](dac44-shared-arena.md) for
explicit four-flag setup and exact PCM evidence. It is separately opt-in.

### Source-local optimized live CUDA profile

The DAC44 filter now exposes **Optimized live CUDA (requires verified crop
and partial encoder models)**. Enable it and select a model directory prepared
with both existing checksum-pinned package tools. It selects crop, partial
encoder, compact arena and shared arena for that filter's private worker;
no OBS-wide environment changes are required. Changing this setting retires
and reloads the worker through the existing revision mechanism. Unchecked
preserves previous behavior, including any explicitly inherited research
flags. No automatic fallback to a different model or CPU, and no change to
the 75 ms admission gate, 85 ms transport deadline, or 480 ms audio delay.
Missing/invalid optimized assets fail startup rather than pretending to
use the optimized path. Warm quality and shifted-window timing is logged
before the existing admission checks.

A local prepared package was verified and stored on the Windows SSD:
`/media/myrqyry/Windows/AI-Storage/benchmarks/sa3-v028-qualification/dac44-optimized-model/`.
Use this as the model directory with the new checkbox after installing a
qualified matching module/helper. It contains the original encoder and
split decoder/RVQ plus both verified optimizations; original model files
are unchanged. Package SHA256 list and logs are in `dac44-timing` beside it.

Reproduce using the actual `verify-dac44-obs` executable and staged module
with `SOUND_DAC44_TEST_OPTIMIZED_PROFILE=1` (unset the four optimization
environment flags). The test checks the property and creates the actual
filter with that setting. Optional `SOUND_DAC44_STRESS_SECONDS=30`,
`SOUND_DAC44_STRESS_ONLY=1`, `SOUND_DAC44_HOP_TRACE=1` give a complete
30-second trace. Child trace directory must be private mode 0700 on a
Linux-native filesystem; copy completed trace files to bulk storage.
