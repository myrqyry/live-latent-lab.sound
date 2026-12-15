# CREPE pitch signal (Linux opt-in)

For installation-level overrides, use **OBS Settings → Live Latent Lab →
lll.sound → Shared runtime dependencies → Configure engines → CREPE**
(native worker). A configured shared path applies on the next
instance update or creation and hides its duplicate Properties field.
Leave it empty to keep automatic discovery or the existing instance
selection. See [plugin settings](plugin-settings.md).

Add the **lll.sound CREPE Pitch (experimental)** audio filter to a
monophonic source. Select a trusted local CREPE ONNX model. In the CPU
runtime package, no runtime or worker path is required. The installed worker is discovered under
`data/crepe-worker/sound-crepe-worker` when available. The model path is
empty by default: no download or automatic model activation.
The CPU package exposes CPU only. CUDA hybrid remains an explicit choice
in separately configured developer builds, not an automatic fallback.
The CUDA-enabled ONNX Runtime build and its CUDA/cuDNN dependencies must
be available to the worker. A launcher using exec can provide its local
library paths without changing OBS's library environment.

Build with the opt-in `SOUND_EFFECTS=crepe` (or append it to the existing
effect selection), `SOUND_EXPERIMENTAL=ON`,
`SOUND_CREPE_ORT_INCLUDE=/local/ort/include` and
`SOUND_CREPE_ORT_LIBRARY=/local/ort/lib/libonnxruntime.so`.
No ONNX Runtime is linked into the OBS module for this feature.
For a self-contained Linux x86_64 CPU package, set the builder-owned
`SOUND_WORKER_ORT_CPU_ROOT` to the official ONNX Runtime 1.17.1 SDK
(see [worker runtime packaging](worker-ort-packaging.md)). The original
explicit SDK inputs are developer-only; helper overrides remain available.
Select only trusted model and worker paths. The worker owns the resident
inference session and uses a private per-filter Unix socket; the audio
callback only copies mono samples into the bounded capture ring. Audio
passes through unchanged. Retry worker restarts an existing configuration;
Refresh pitch status displays the latest valid result.

Input: 44.1 or 48 kHz OBS audio, downmixed and statefully resampled to
16 kHz. The inference worker receives a complete 1024-sample trailing
window every 160 samples (64 ms receptive field, 10 ms advance).
Each frame is standardized, and a zero-variance frame is unvoiced.
Peak-local weighted averaging decodes the 360 independent sigmoid
activations; confidence <= 0.5 is unvoiced. No pitch is fabricated.
A capture discontinuity or ring overflow invalidates the epoch and
restarts the resampler/window. A failed worker invalidates the signal;
choose valid settings or retry. Results older than 250 ms are unavailable.
No real-time DSP is performed by this advisory filter, and 10 ms advance
does not establish 10 ms end-to-end latency.

## Shared Sound signal

The existing v1 inventory lists kind `pitch` with a stable parent/filter
UUID channel and direct `sound_crepe_read_v1` procedure. The separate
typed broker procedure `sound_signal_pitch_v1` takes input string
`channel` and returns connected, available, voiced, hz, confidence,
sequence and status. Frequency is Hz; confidence is the peak activation,
not a calibrated probability. Available/unvoiced is distinct from
unavailable. Unvoiced or unavailable frequency is zero; unavailable
confidence and sequence are zero in the broker. Sequence is a count of
published windows, not an audio timestamp. The direct procedure also
reports dropped_samples. Readers should use the typed broker (which
checks the selected parent/filter and enabled state) on a control or
worker thread, not in an audio callback. Existing transcript,
classification and speech interfaces are unchanged. This is a latest
monophonic snapshot, not polyphonic note events.

## Model provenance and verification

Tested `crepe_onnx_tiny.onnx` from
[UAI-Software/crepe-onnx](https://huggingface.co/UAI-Software/crepe-onnx),
SHA-256
`91fc2a0fd10f965dbf7775995daf50e99273caedd7efd00001f23be649da1bc3`.
Model provenance reports the ailia export of torchcrepe, which ports the
original CREPE weights; MIT license notices are included in
tools/crepe-worker/LICENSE-CREPE. We do not bundle the weights.
Input frames [N,1024] and output probabilities [N,360] were checked.
The model is monophonic; Basic Pitch is the separate polyphonic offline
transcription utility.

Real libobs tests at 44100 and 48000, CPU and explicitly selected
CUDA hybrid, recovered 220.64, 440.111 and 878.512 Hz from synthetic
220, 440 and 880 Hz tones. Silence was unvoiced. Stereo passthrough,
independent client inventory and read, disable, expiry, recovery and
detachment passed. Profiling the first 100 neural runs (including warmup)
on RTX 2070 SUPER with ORT 1.23.2 recorded 3800 CUDA node executions,
including 600 convolutions, and zero CPU nodes for this export at both
host sample rates. Hybrid allows CPU-assigned graph operations; this
does not guarantee GPU-only behavior for another export. Full combined
registry 17 sources, default quarantine registry zero. No physical
vocal listening, long-session stress, GPU-only policy or other model
capacities qualified.

Reproduce with a local model and built worker:

```sh
c++ -std=c++17 -O2 -Isrc tests/verify-crepe-core.cpp -o /tmp/crepe-core
/tmp/crepe-core
inc="$(pkg-config --variable=includedir libobs)/obs"
c++ -std=gnu++17 -O2 -Isrc -I"$inc" tests/verify-crepe-obs.cpp \
  $(pkg-config --libs libobs) -pthread -o /tmp/crepe-obs
c++ -std=gnu++17 -O2 -fPIC -shared -Isrc -I"$inc" \
  tests/sound-signal-client-module.cpp $(pkg-config --libs libobs) \
  -o /tmp/crepe-client.so
xvfb-run -a /tmp/crepe-obs "$SOUND_MODULE" "$SOUND_DATA" \
  "$CREPE_WORKER" "$CREPE_MODEL" 48000 cpu /tmp/crepe-client.so
```

Repeat with 44100 and cuda-hybrid; set SOUND_CREPE_PROFILE to an output
prefix to record the first 100 neural calls. HyperDSP can consume the
typed endpoint via the existing Sound modulation picker.
