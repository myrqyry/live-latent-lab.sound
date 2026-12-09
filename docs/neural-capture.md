# Neural Capture (NAM)

Add **lll.sound Neural Capture (NAM)** to an OBS audio source. Select a
trusted local `.nam` capture, set input and output gain, and adjust wet
mix. An empty or rejected model passes audio through. The status refresh
and explicit reload buttons expose admission failures. There is no
automatic capture download, GPU fallback or cloud service.

The initial Linux direct-CPU implementation supports mono LSTM NAM
models with a declared training rate matching the OBS rate (44100 or
48000 Hz), one input and one output, up to two recurrent layers and 32
hidden units. On stereo sources independent instances preserve each
channel's history. Files are capped at 2 MiB, model dimensions and exact
weight count are checked before constructing the upstream engine, and
weights must be finite and bounded. This is not general NAM compatibility:
WaveNet, slimmable containers, other architectures, unknown training
rates, and multichannel model layouts are currently rejected explicitly.
Cabinet IR convolution remains a separate effect.

The control loader constructs and prewarms instances off the audio
callback, tests both channels at 64/128/256 frames, and rejects a model
whose measured peak exceeds half the corresponding audio duration.
An allocation-free pointer handoff installs the prepared instance at
a packet boundary; retired instances are destroyed outside the callback.
Changing the file immediately selects dry audio while loading. Wet mix
zero keeps model state advancing but leaves samples unchanged.
Processing uses preallocated 256-frame scratch blocks, limits model
input/output to +/-4, checks finite output, and latches bypass after
a processing error or a measured overrun on a block of at least 64
frames. Reload to recover. A late computation cannot be undone and
a failing chunk may follow already processed chunks within one OBS
packet; admission timing is not a hard real-time guarantee. Gains and
mix apply immediately; gap/reset and transition smoothing remain
future refinements.

## Local build

Use a trusted checkout of [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore)
at `91d7a1391d01f7081c055560393658828ba825ce` (0.6.1) and initialize
its Eigen submodule at `bc3b39870ecb690a623a3f49149a358b95c5781d`.
The source checkout is external; no implicit fetching or vendoring.
Only upstream LSTM, DSP and activation translation units are compiled,
using Eigen MPL2-only mode and float samples. A separate C++20 target
keeps the rest of Sound's C++17 compilation unchanged. The NAM MIT,
Eigen notices and nlohmann MIT notice are installed with the module.
Individual captured models have independent redistribution terms;
the example model is not shipped.

```sh
cmake -S . -B build-nam -DCMAKE_BUILD_TYPE=Release \
  -DSOUND_EXPERIMENTAL=ON -DSOUND_EFFECTS=neural_capture \
  -DSOUND_NAM_ROOT=/local/NeuralAmpModelerCore \
  -DSOUND_NAM_TEST_MODEL=/local/NeuralAmpModelerCore/example_models/lstm.nam
cmake --build build-nam
ctest --test-dir build-nam --output-on-failure
```

The default quarantine build does not register Neural Capture.
Append neural_capture to an existing qualified effect selection for
a combined build. Explicitly opt in to the effect and dependency.

## Verification

The upstream 48 kHz mono Test LSTM model (SHA-256
`df9f78c49f49c2bb32411df47e3f53746075adb206b92d017e06379d1e56234a`)
was used with independent stereo inference. Core tests confirm
nontrivial finite output, exact dry at zero mix, missing model and
sample-rate mismatch rejection. The upstream allocation tracker
reported no allocations or frees during 100 real 512-frame stereo
wrapper calls. The first probe peak was 1.3% of the audio block budget;
this is fixture/host specific. Actual libobs processing received 48000
frames per case and passed wet, dry mix, invalid model dry bypass and
valid-model recovery. No physical instrument audition, arbitrary
capture quality, concurrent heavy model load, all model sizes, WaveNet
or cross-platform qualification is implied by those results.
