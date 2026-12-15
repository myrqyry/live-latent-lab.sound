# RAVE Latent Morph (experimental, Linux/CUDA)

Optional buffered stereo OBS filter backed by a separate resident C++20
BroSoundML worker. It does not replace DDSP, SAME-S, or RVC. This is a
44.1/48 kHz stereo experimental build, not the public default profile.
The worker analyzes the mono sum and synthesizes mono or decorrelated
stereo; stereo width is not preservation of the original stereo image.

## Build and use

Supply compatible, pinned local checkouts of brosoundml, brotensor, bronze
and brass. The worker build does not download dependencies or models.
Qualification used:
- brosoundml f58840ee76d9205ba5cacfc8df0ad62a1e86d25e
- brotensor 7190aa957fa93d3f9ccb8fc52f3bfeb2b3d88c56
- bronze cc87ff1ba4f1ab28afedd1a2caf714ac49ceabfc
- brass e8cfc335b896ee0d355125ce77cee905cd482a52

Each is from https://github.com/wlejon/ under its respective repository name.

```sh
cmake -S tools/rave-worker -B /path/to/worker-build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DRAVE_BROSOUNDML_ROOT=/path/to/brosoundml \
  -DRAVE_BROTENSOR_ROOT=/path/to/brotensor \
  -DRAVE_BRONZE_ROOT=/path/to/bronze \
  -DRAVE_BRASS_ROOT=/path/to/brass
cmake --build /path/to/worker-build --target sound-rave-worker -j4
cmake -S . -B /path/to/sound-build -G Ninja \
  -DSOUND_EXPERIMENTAL=ON -DSOUND_EFFECTS=rave
cmake --build /path/to/sound-build -j4
```

To include other existing effects, retain their current gates and runtime
arguments and append rave to the semicolon-separated SOUND_EFFECTS list.
A RAVE-only candidate is not a replacement for an installed combined module.

### Managed worker (recommended for normal use)

Add the filter. **Start private worker automatically** is enabled by default for new filters; explicit external configurations remain supported. Select the
local worker executable through [shared runtime dependencies → RAVE](plugin-settings.md#shared-runtime-dependencies)
if not already supplied by the installation, or in Properties when no
shared override is set. Choose an explicitly approved converted model directory containing
config.json and model.safetensors. No model is selected automatically.
**Browse upstream RAVE models (noncommercial)** opens the pinned upstream
collection. The qualified magnets TorchScript file is not directly loadable;
see the pinned [offline conversion procedure](brosoundml-trained-screen.md#rave-weights-and-recovered-offline-converter).
Use trusted inputs only; no automatic TorchScript execution or conversion.
Use **Refresh worker status** to inspect readiness and **Retry / restart
worker** to recover from a fault. A model, executable or mode change starts
a new private worker and fresh audio prefill without recreating the filter.
Cold model loading is silent. The worker is owned by the filter, reaped
on destruction, and stops if its OBS parent dies. No cloud or CPU fallback.

### External worker (advanced; existing configurations remain compatible)

Start the worker explicitly with an approved converted model directory
and a socket in your private runtime directory.

```sh
/path/to/worker-build/sound-rave-worker /path/to/model "$XDG_RUNTIME_DIR/lll-sound-rave.sock"
```

Alternatively, select the converted model directory using a local graphical
folder chooser (Zenity), or pass that directory as the second argument:

```sh
tools/rave-worker/run-local.sh /path/to/worker-build/sound-rave-worker
```

The launcher uses the default private socket unless SOUND_RAVE_SOCKET is
set. It stays in the foreground (Ctrl+C stops the worker). It prints model
attribution when present; it does not download or automatically activate
any models. Start it before adding the filter.

After it reports RAVE_WORKER_READY, select lll.sound RAVE Latent Morph
(experimental) in an isolated or intentionally updated OBS profile.
The eight sliders offset the first eight model latent axes; their meaning
depends on the model. Wet mix blends delayed dry stereo with decoded audio;
stereo width controls independent latent padding. Changes apply at worker
window boundaries without restarting the worker.

- **LFO:** off, sine or triangle; destination latent 1–8; frequency
  0.01–1 Hz; depth 0–3. The oscillator advances according to captured audio
  hops, not wall time. The existing overlap crossfade blends adjacent windows.
- **MIDI:** when ALSA support is available at build time, enable MIDI and
  connect your controller through an ALSA patchbay to **lll.sound RAVE /
  Latent CC**. Choose channel 1–16, first CC 0–120 (default 20; the next
  seven CCs map to the other axes), and depth 0–3. Values 0, 64 and 127
  map to negative maximum, zero and positive maximum. MIDI and LFO add to
  the static offsets, clamped to the supported -3..3 range. No automatic
  hardware subscriptions. MIDI processing runs off the audio callback.
  If the ALSA device is unavailable, the effect continues without MIDI;
  toggle MIDI to retry.

Model requirements: native 48 kHz (the worker resamples 44.1 kHz project windows and trims model padding), at least eight latent axes, integral
model ratio dividing a 16384-frame window. Only magnets_z8 was qualified
on this workstation. Its converted weights have CC-BY-NC-4.0 terms per
upstream attribution: noncommercial research only; do not bundle or
use them for commercial broadcasts. Independently verify rights for any
other model. Source dependencies and model assets are separate licensing
considerations.

## Timing and failure

16384-frame windows, 8192-frame hop, aligned linear crossfade, fixed
24576-frame (512 ms at 48 kHz, 557 ms at 44.1 kHz) delay. The callback only moves samples through
bounded stereo queues; model calls and socket traffic happen off the
audio thread, outside the OBS process. Startup is silent, missing or
failed worker/underrun mutes until retry or configuration change. Both
restart the prefill, avoiding stale audio. Cold loading adds startup silence
before the fixed delay. The worker warms both
decoder paths before readiness, accepts only same-user peers, and
removes its socket on normal SIGINT/SIGTERM. A crashed worker may leave
a stale socket; inspect it before removing it.

## Experimental bounded-context mode (85.3 ms)

The regular buffered mode remains the default. A separate research build
requires `-DSOUND_RAVE_CONTEXT=ON` in addition to the RAVE effect gate.
Use a separate worker build with `-DRAVE_STABLE_CUDA=ON` (do not replace
the normal buffered worker). Select **Experimental low latency context**
and the **Shape-stable CUDA context worker** in the filter. When installed
under data/rave-worker/sound-rave-context-worker the executable is found
automatically; no model is selected by default. The mode is available only
in managed-worker mode at 48 kHz stereo input,
with mono wet synthesis (stereo width disabled). The worker verifies the
exact magnets_z8 config and weight SHA-256 before loading it. No other
checkpoint is admitted; the noncommercial license still applies.
The worker build now requires OpenSSL Crypto for checkpoint verification.

This mode captures 2048-frame hops and emits the latest 2048 decoded
samples after a fixed 4096-frame (85.333 ms) buffer, excluding OBS/device
latency. It retains at most 17 waveform hops and 41 latent frames.
Prior latent offsets are retained, not reapplied to historical frames.
Private worker restart resets history and sequence; rejected/out-of-order
requests or deadlines cause silence until retry. No cross-stream history
or fallback to a different mode. MIDI/LFO parameters are evaluated per hop.

Actual combined libobs audio tests at 48 kHz with the pinned CUDA model:
dry alignment exact; real wet, static edit and LFO output pass. A 20-second
LFO run captured 960000 frames without a full-second silent interval after
prefill. The whole-clip parity screen using a music fixture exposed a
remaining numerical difference:

| Test | Relative L2 | Peak absolute error | Transport replay peak |
|---|---:|---:|---:|
| Unedited | 6.24411e-6 | 3.00316e-5 | 0 |
| Latent 2 +1.5 | 9.40143e-6 | 4.26918e-5 | 0 |

The original gate is relative L2 < 1e-4 AND peak < 1e-5.
Both failed the peak threshold with the stock CUDA dispatcher. Extending
history from 9/33 to 17/41 did not change the result. The split diagnostic
isolated the main difference to the encoder (latent peak 2.38419e-6,
encoder-only waveform peak 3.0032e-5; decoder-only peak 3.27826e-7).
BroTensor's FP32 implicit-GEMM convolution varies its accumulation
partition based on the output shape.

A dedicated shape-stable build disables adaptive split-K and the
shape-dependent mixed-precision convolution path in a generated,
hash-pinned translation unit. The upstream checkout and regular worker
are unchanged. The reference executable uses the same fixed arithmetic,
not the stock adaptive CUDA reference. Both music and speech passed all
four real OBS cases and achieved zero relative and peak error for
unaltered and statically edited whole-clip reconstruction. No threshold
was loosened. Two independent libobs processes and private GPU workers
also passed concurrent 30-second LFO runs on RTX 2070 SUPER without
full-second silent intervals after prefill or logged deadline failures.

This is still an opt-in experimental feature: other GPU architectures,
44.1 kHz, stochastic stereo, multi-hour sessions and subjective audio
quality remain unqualified. The model license has not changed.

Build the reference and diagnostic tools with both
`-DRAVE_STABLE_CUDA=ON -DRAVE_BUILD_CONTEXT_REFERENCE=ON` in a dedicated
worker CMake build directory, then run the separate qualification script:

```sh
SOUND_RAVE_WORKER=/path/to/sound-rave-worker \
SOUND_RAVE_REFERENCE=/path/to/verify-rave-context-reference \
SOUND_RAVE_MODEL=/path/to/magnets_z8 \
SOUND_RAVE_FIXTURE=/path/to/allowed-four-second.wav \
SOUND_RAVE_TEST_DIR=/path/to/scratch \
bash tests/verify-rave-context.sh
```

The strict gate passes on the two tested fixtures with the fixed
arithmetic. A stock worker deliberately rejects context mode. For
additional diagnostics, run diagnose-rave-context MODEL_DIR FLOAT32_PCM
on a trusted mono 48 kHz float fixture; it separates encoder and decoder
errors. Preserve the normal buffered worker when installing the optional
context helper.

## Verification

```sh
SOUND_RAVE_WORKER=/path/to/sound-rave-worker \
SOUND_RAVE_MODEL=/path/to/model \
SOUND_RAVE_FIXTURE=/path/to/allowed-four-second.wav \
SOUND_RAVE_TEST_DIR=/path/to/scratch \
SOUND_RAVE_TEST_MIDI=1 \
bash tests/verify-rave.sh
```

The test builds/stages a RAVE-only module, exercises real isolated libobs
audio capture with a real CUDA model, at both 44.1 and 48 kHz and checks missing worker silence,
delay-aligned stereo dry output, wet output, latent edit differences and
stereo width. Managed cases exercise invalid-model recovery, the actual
retry button, child cleanup, and LFO audio differences. Set
SOUND_RAVE_TEST_MIDI=1 on a host with an available ALSA sequencer to
test actual CC delivery and waveform parity with a manual latent edit.
No physical controller is required. No production installation. Short
tests do not qualify long sessions, audible quality, multiple concurrent
filters, or full combined-module release readiness.
