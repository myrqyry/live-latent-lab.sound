# Basic Pitch audio-to-MIDI (standalone local tool)

This is an offline transcription utility, not an OBS audio filter and not
a live MIDI source. It uses the official Spotify Basic Pitch v0.4.0 ONNX
model and IRCAM's native note conversion, separated from the Vamp host.
There is no Python or TensorFlow Lite dependency during transcription.
The shell entry point uses FFmpeg to decode a local audio file.

## Build

Supply an existing ONNX Runtime SDK and library explicitly. No model or
runtime is fetched by CMake. Linux has been tested; other platforms have
not been qualified (the exclusive output writer currently uses POSIX).

```sh
cmake -S tools/basic-pitch -B /path/to/build -G Ninja \\
  -DCMAKE_BUILD_TYPE=Release \\
  -DBASIC_PITCH_ORT_INCLUDE=/path/to/onnxruntime/include \\
  -DBASIC_PITCH_ORT_LIBRARY=/path/to/libonnxruntime.so
cmake --build /path/to/build
ctest --test-dir /path/to/build --output-on-failure
```

Obtain the explicit local model from Spotify's [v0.4.0 source
revision](https://github.com/spotify/basic-pitch/tree/9991303bba609a3b93089d13ec80d1d495083596/basic_pitch/saved_models/icassp_2022).
The tested nmp.onnx SHA-256 is
`2c3c1d144bfa61ad236e92e169c13535c880469a12a047d4e73451f2c059a0ec`.
Model weights are not committed. Use trusted models; the worker checks
the input/output tensor contract, not the supplied model's provenance.

## Transcribe

```sh
SOUND_BASIC_PITCH_SCRATCH=/path/to/spacious/local/disk \\
  tools/basic-pitch/transcribe.sh /path/to/build/sound-basic-pitch \\
  /path/to/nmp.onnx recording.wav new-recording.mid --cpu
```

The wrapper decodes the first audio stream to mono 22.05 kHz float PCM
in a temporary directory and cleans up its scratch file. Input is limited
to 600 seconds; longer recordings are rejected rather than truncated.
The native tool also accepts that PCM format directly. Output must be a
new path; existing files are never replaced.

Choose the inference device explicitly:

- `--cpu`: CPU inference.
- `--cuda`: strict CUDA with CPU fallback disabled. The official tested
  graph fails admission because some operations are assigned to CPU.
- `--cuda-hybrid`: opt-in CUDA with CPU graph operations allowed. A
  CUDA-capable ORT build and its compatible CUDA/cuDNN libraries are
  required. The worker does not retry on CPU if CUDA provider setup fails.

Optional positional settings after the device are frame threshold,
onset threshold and minimum note duration in milliseconds (defaults
0.3, 0.5 and 128). Raising the thresholds can suppress harmonic false
positives but may remove quieter notes.

The model processes 43844-sample windows with 7680-sample overlap.
The middle 142 activation frames of each window are retained; timestamps
use the actual 36164-sample advance, avoiding cumulative frame-clock
drift. Predictions are accumulated, then the native converter detects
onsets, merges overlapping same-pitch notes and extracts remaining
melodic energy. Output uses note pitch, approximate velocity and duration.
No tempo inference, pitch-bend/contour export, instrument separation, or
live event delivery is implemented. MIDI uses 60 BPM and 1000 PPQN to
preserve wall-clock note timing at millisecond resolution.

## Verification

Run the real-model acceptance test with Python numpy and mido (test-only
dependencies), plus FFmpeg:

```sh
python3 tests/verify-basic-pitch-real.py /path/to/build/sound-basic-pitch \\
  /path/to/nmp.onnx /path/to/scratch cpu
```

Use cuda-hybrid for the GPU qualification. With ORT 1.23.2 CUDA on RTX 2070
SUPER, provider profiling showed 964 CUDA node executions including 128
convolutions, and 20 CPU node executions for the four-window fixture.
ORT 1.17.1 CPU and hybrid produced the same detected notes on the
48 kHz stereo test: four expected notes within timing tolerances and two
additional harmonics. On this fixture, thresholds 0.6/0.6 retained all four
expected notes and removed both extras on CPU and hybrid CUDA. Silence returned zero notes. Invalid audio, missing
models and output collisions failed without overwriting existing output.
Tests establish the real path, not general transcription accuracy.

## Provenance

The note converter is adapted from
[IRCAM Basic Pitch Vamp Plugin revision d5da2b1](https://github.com/Ircam-Partiels/basic-pitch-vamp-plugin/tree/d5da2b1021af889807d993dd01a5b386a07058a4),
which ports Spotify Basic Pitch's Apache-2.0 note creation and inference
logic. The original copyright and modification statements are preserved.
See LICENSE-IRCAM, LICENSE-SPOTIFY and NOTICE-SPOTIFY in tools/basic-pitch.
The ONNX runtime remains separately licensed; no Vamp, JUCE, TensorFlow
Lite or other IRCAM runtime components are copied into this tool.

Next integration: import transcribed notes into HyperDSP with editable
preview, explicit handling of grid quantization and voice overflow.
Live Sound note tracking needs bounded incremental state and a distinct
event contract; do not run this offline converter on an OBS audio callback.
