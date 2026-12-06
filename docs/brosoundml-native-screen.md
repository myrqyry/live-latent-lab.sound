# brosoundml native backend screen (2026-12-06)

Upstream MIT C++20 library:
https://github.com/wlejon/brosoundml
commit fc2d58f187d5c6397b33b22cc2bc9d5b1bbe316e.
Actual Linux Mint checkout/build on the mounted Windows volume to
avoid the nearly full Linux root filesystem. No production changes,
upstream source modifications, system packages installed, model
downloads or new dependency linked into Sound.

## Reproducibility

Resolved dependency commit lock:
[tests/fixtures/brosoundml-deps.cmake](../tests/fixtures/brosoundml-deps.cmake).
Upstream normally resolves sibling branch heads at configure, not
immutable revisions unless a lock is supplied. The lock records
the seven resolved sibling commits plus two pinned third-party
dependencies. For a fresh disposable upstream checkout, copy
this file to its cmake/bro_lock.cmake before configuring, and do
not introduce unpinned adjacent sibling source trees. The actual
screen used the initially resolved commits recorded in the lock.

```sh
cmake -S /path/to/brosoundml -B /path/to/build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBROTENSOR_WITH_CUDA=ON \
  -DBROSOUNDML_TOOLS=OFF -DBROSOUNDML_TESTS=ON
cmake --build /path/to/build --parallel 4 --target \
  brosoundml_test_beat brosoundml_test_sensor_hub \
  brosoundml_test_listen_bus brosoundml_test_phoneme_spotter \
  brosoundml_test_gesture_spotter brosoundml_test_phoneme_model
ctest --test-dir /path/to/build --output-on-failure \
  -R '^brosoundml_test_(beat|sensor_hub|listen_bus|phoneme_spotter|gesture_spotter)$'
/path/to/build/tests/brosoundml_test_phoneme_model
```

For the last test, require actual CUDA markers, not just exit 0:
upstream skips GPU blocks when probing fails. This machine's
brotensor builds its CUDA backend with driver/JIT support;
configuration also supplied CMAKE_CUDA_ARCHITECTURES=75, but
that CMake option is not proof of GPU execution. Actual test
markers below establish the exercised backend. CMake 3.28.3,
GCC 13, RTX 2070 SUPER. 973 native compile/link steps for initial
five targets. The completed static archive is 8.4 MiB; this
excludes transitive static libraries, JIT/runtime state and model
weights. Entire evaluation tree approximately 480 MiB.

## Actual tests

Five selected upstream tests passed:
beat phase, phoneme template matcher, SensorHub, acoustic gesture
matching, shared ListenBus (1.46 seconds total CTest time). These
are synthetic/weight-free tests; no claim of recognition accuracy.

Additional native PhonemeNet test ran on CPU AND CUDA with a
66,950 parameter synthetic six-class network. Same-device
streaming, chunked and save/load diffs zero on both devices.
Two distinct interleaved streams sharing weights have exact
standalone agreement (dA=0, dB=0 on both CPU and CUDA).
The training/gradient test passes the upstream acceptance gate
but logs 230/236 CPU and 229/236 CUDA finite-difference checks
within its tolerance; not every individual gradient agrees.
Training loss decreased on the synthetic task. This is not a
trained speech recognition test.

Standalone beat component requires no brotensor or other sibling.
Reproduce strict C++20 build and upstream known-tempo click-track
test with:
```sh
BROSOUNDML_SOURCE=/path/to/brosoundml \
BROSOUNDML_SCREEN_BUILD=/new/scratch \
  tests/verify-brosoundml-beat.sh
```
90 BPM fixture passes spectral and energy phase, tempo refinement
from 2% offset, timeline slicing, stereo downmix, silence. Spectral
phase reads approximately 40 ms early by design; not a general
unknown-tempo tracker or causal low-latency beat detector.

## Actual PCM shared-front-end test

The isolated probe keeps all calls on the same owner thread:
```sh
BROSOUNDML_SOURCE=/path/to/brosoundml \
BROSOUNDML_BUILD=/path/to/completed/build \
BROSOUNDML_SPEECH=/path/to/16k-pcm16.wav \
BROSOUNDML_SCREEN_BUILD=/new/scratch \
  tests/verify-brosoundml-listen.sh
```
Uses the pinned build's actual static archives and the existing
local RVC speech fixture. 73,200 PCM samples at 16 kHz, 456
analysis frames. Each 20 ms packet's shared ListenBus sensor
snapshot and frame count exactly match standalone SensorHub.
Replay after reset using 997-sample chunks matches all final
snapshot fields exactly. Observed two energy-activity transitions,
19 onset events, 18 tonal transitions; not speech-label ground
truth. Median 0.171 ms per 20 ms packet, max 3.826 ms, CPU sensor
path only; timing is uncontrolled, not an OBS callback benchmark.
No trained PhonemeNet or RAVE weights used.

## Integration boundaries

- The upstream ListenBus shares one PCEN front-end only among
  compatible consumers (exact framing, mel and PCEN settings).
  SensorHub energy VAD is not equivalent to our neural Micro VAD.
  Keep both semantically distinct; reuse our bounded capture,
  generation/reset handling and typed Sound broker. The upstream
  feed path allocates vectors and tensors and erases sample buffers.
  Never call it from an OBS audio callback.
- Upstream SensorHub publish/snapshot uses a plain struct copied
  concurrently under atomic sequence counters. That is a C++
  data-race concern: the counters do not make non-atomic payload
  accesses safe. PhonemeSpotter also has seqlock-like snapshot paths.
  Do not use these directly across threads. One worker owns all
  upstream calls and copies results into Sound's synchronized
  control-thread publication. This concern is from source review,
  not a reproduced TSan report.
- Upstream sessions share immutable weights; Kokoro, Whisper and
  QwenTts are documented serialized (shared CUDA graph scratch).
  PhonemeNet supports independent sessions; the actual synthetic
  interleaving test confirms isolation, not simultaneous scheduling.
  Keep GPU admission, bounded queues, timeouts and cancellation;
  do not introduce concurrent mutable inference state.
- RAVE v2 is fresh-cache offline causal encode/decode, not a
  persistent live-state implementation. Need converted safetensors,
  config, real fixtures, then overlap/context and streaming parity
  before adding latent controls to an OBS effect. Its header still
  references scripts/convert-rave.py, which is absent at this
  checkout after upstream's Python-removal commit. Locate the
  replacement converter or reconstruct its exact input mapping.
- The checked-out tree also contains YuE2 (not listed in its main
  model table): streaming song planning/semantic/NAR/VAE stages,
  preview continuation, crossfades and bounded musical steering.
  See include/brosoundml/yue2_stream.h and yue2_endless.h.
  Real weights, VRAM footprint and actual 2070 SUPER throughput
  unverified. This is not ready for continuous live generation.
- Current code has RAVE, Sortformer, OmniVoice, Qwen3-TTS, etc.,
  but successful compilation does not qualify their actual weights.
  Compiler emits possible dangling-reference warnings, among
  other warnings; inspect the actual lifetimes rather than
  assuming each warning is a demonstrated bug. No full sanitizer
  suite or concurrency stress test has run.

Next: real local trained-asset qualification, first the small
PhonemeNet checkpoint and then converted RAVE. Shared worker
integration should not pull the Bronze JS binding or broaudio
device host into OBS. No duplicate model instances or new audio
capture subsystem; prefer existing Sound worker/queue contracts.
No CPU/cloud substitution for requested neural GPU work.

Local checkout, build and evidence: `/media/myrqyry/Windows/brosoundml-eval.vBgGJ2`.

## Trained model follow-up

[Trained listening and RAVE context screen](brosoundml-trained-screen.md)
qualifies actual pinned trained checkpoint inference and CUDA
RAVE numerical parity. Open-vocabulary weights are research-use
only; wake detection has misses and duplicate events. The
noncommercial magnets model passes the bounded deterministic
split-context screen with cached latents, but not yet OBS.
