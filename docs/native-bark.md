# Native Bark Small (experimental)

Select **Bark Small (local native)** in the unified Sound TTS source.
The sole voice is unconditioned; generation seed, expression temperature
and fine acoustic temperature are configurable. Try short English text
with Bark-style cues such as [laughter]. These are prompts, not guaranteed
events or a voice identity. Each native request is limited to 160 printable
ASCII bytes (at most 160 possible byte-level tokens; the upstream text
context is 256 tokens). Sound's existing speech splitting handles larger
text. The initial implementation does not qualify non-ASCII text or
persistent speaker history. The complete utterance is generated before
playback; Stop invalidates pending audio, not an in-flight native process.

The dedicated same-user Unix socket at
`$XDG_RUNTIME_DIR/lll-sound-bark/speech.sock` uses the same WAV speech
contract as the other Sound engines: POST /v1/audio/speech with
model=bark, voice=default, input, response_format=wav and options
(seed, temperature, fine_temperature). GET /healthz is service readiness,
not a model inference receipt. The service requires a trusted local
binary and the exact qualified model checksum. Each request loads its
own isolated child, has a 39-second native deadline, and releases model
memory on exit. No resident model claim, HTTP listener or fallback.
Select cpu or cuda-hybrid explicitly. In cuda-hybrid, all three
transformer graphs use CUDA, and EnCodec intentionally uses CPU.
GPU-only mode is not supported.

## Build and provenance

Pinned [bark.cpp](https://github.com/PABannier/bark.cpp) revision
5d5be84f089ab9ea53b7a793f088d3fbf7247495;
EnCodec 1cc279db4da979455651fbac1cbd151a2d121609;
GGML c18f9baeea2f3aea1ffc4afa4ad4496e51b7ff8a.
Use a separate local checkout and initialize its submodules, then apply
tools/bark-worker/bark-cuda.patch at its root and
tools/bark-worker/encodec-cuda.patch inside encodec.cpp.
These changes make device selection explicit, replace the unsupported
embedding SET with equivalent CONCAT, handle graph error status,
suppress prompt text and force the codec to its qualified CPU backend.
See the included upstream licenses and source notice; model
redistribution rights should be confirmed separately.

```sh
cmake -S tools/bark-worker -B build-bark -G Ninja \
  -DSOUND_BARK_ROOT=/local/patched/bark.cpp -DCMAKE_BUILD_TYPE=Release \
  -DGGML_CUDA=ON -DCMAKE_CUDA_ARCHITECTURES=75
cmake --build build-bark --target sound-bark quantize
```

The model used for qualification was Green-Sky/bark-ggml revision
52e4260e15420a2d4a603ced3c8ae46bcd14be0b bark-small_weights-f16.bin,
SHA-256 de1ece17e8319537b3a7909baebbd28affab23c942d5d57e648d622af4e2feaa.
Local upstream Q4_0 conversion produced the qualified 266 MiB model
SHA-256 c21aff98bd96d270160b62c253213b1f588b3e1bdd6168286f03f62b3c5fe4f3.
No weights bundled. Quantization covers transformers, not EnCodec.
The service rejects other model checksums.

```sh
python3 tests/verify-native-bark.py /local/sound-bark /local/bark-small-q4_0.bin cuda-hybrid /local/receipts
python3 tests/verify-bark-service.py /local/sound-bark /local/bark-small-q4_0.bin cuda-hybrid
```

Start the service with an owner-only existing runtime directory,
`python3 tools/bark_tts_worker.py --worker /local/sound-bark --model
/local/bark-small-q4_0.bin --device cuda-hybrid --socket
"$XDG_RUNTIME_DIR/lll-sound-bark/speech.sock"`.
It refuses to overwrite a socket. Use a separate systemd user unit if
desired; do not replace the existing reader service.

## Observed qualification

Real 24 kHz mono PCM16 output from two prompts. CPU reference before
the equivalent CONCAT change: 3.51 and 4.79 seconds generated in
14.18 and 18.80 seconds. CUDA-hybrid after the change: 2.88 seconds
for each prompt, generated in 3.30 and 3.17 seconds including loading;
all three transformer backends logged CUDA and codec CPU. Sampling
results can differ across devices. A nonzero waveform does not prove
intelligibility or successful emotional cue performance. No listening
or ASR verification yet. The private socket rejected invalid voices,
overlong text and invalid seed. Real Sound OBS source delivered
138208 frames at 48 kHz with 124239 nonzero and no bad samples;
picker, clock, deduplication and cancel receipt passed. Not a
resident-inference, streaming, multilingual or GPU-only qualification.
