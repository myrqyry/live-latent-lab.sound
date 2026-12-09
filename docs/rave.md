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

Start the worker explicitly with an approved converted model directory
(config.json and model.safetensors), and a socket in your private runtime
directory. No cloud or CPU fallback.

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
window boundaries. No LFO or MIDI mapping is implemented here.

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
failed worker/underrun invalidates the filter until recreated. Socket
path changes require recreating the filter. The worker warms both
decoder paths before readiness, accepts only same-user peers, and
removes its socket on normal SIGINT/SIGTERM. A crashed worker may leave
a stale socket; inspect it before removing it.

## Verification

```sh
SOUND_RAVE_WORKER=/path/to/sound-rave-worker \
SOUND_RAVE_MODEL=/path/to/model \
SOUND_RAVE_FIXTURE=/path/to/allowed-four-second.wav \
SOUND_RAVE_TEST_DIR=/path/to/scratch \
bash tests/verify-rave.sh
```

The test builds/stages a RAVE-only module, exercises real isolated libobs
audio capture with a real CUDA model, at both 44.1 and 48 kHz and checks missing worker silence,
delay-aligned stereo dry output, wet output, latent edit differences and
stereo width. No production installation. Short tests do not qualify
long sessions, audible quality, multiple concurrent filters,
live parameter changes, or full combined-module release readiness.
