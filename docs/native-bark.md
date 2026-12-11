# Native Bark Small (experimental)

Select **Bark Small (local native)** in the unified Sound TTS source.
The default voice is unconditioned; optional English speaker history presets are available with a configured worker. Generation seed, expression temperature
and fine acoustic temperature are configurable. Try short English text
with Bark-style cues such as [laughter]. These are prompts, not guaranteed
events or a voice identity. Each native request is limited to 160 printable
ASCII bytes after supported punctuation normalization (at most 160 possible byte-level tokens; the upstream text
context is 256 tokens). Sound normalizes curly quotes, en/em dashes, ellipses, nonbreaking
spaces, tabs and line breaks before its existing speech splitting.
The socket performs the same bounded normalization for direct clients.
Other Unicode remains explicitly rejected; multilingual WordPiece
parity is not yet implemented. The initial implementation does not qualify non-ASCII text or
arbitrary speaker cloning. The complete utterance is generated before
playback. Stop invalidates pending audio and the request transport closes;
the Bark service retires an in-flight native child on caller disconnect.

The dedicated same-user Unix socket at
`$XDG_RUNTIME_DIR/lll-sound-bark/speech.sock` uses the same WAV speech
contract as the other Sound engines: POST /v1/audio/speech with
model=bark, voice=default, input, response_format=wav and options
(seed, temperature, fine_temperature). GET /healthz is service readiness,
not a model inference receipt. The service requires a trusted local
binary and the exact qualified model checksum. The first request loads an
isolated resident child; subsequent requests reuse its weights and reset
the sampling state. The default 30-second idle eviction releases memory
(1–300 seconds configurable with --idle-seconds). Each request has a
39-second native deadline including cold startup. Failure retires the child
and returns an error; only a new request can start another. No HTTP
listener or backend fallback.
Select cpu or cuda-hybrid explicitly. In cuda-hybrid, all three
transformer graphs use CUDA, and EnCodec intentionally uses CPU.
GPU-only mode is not supported.

## Managed runtime package

The Linux x86_64 CUDA-hybrid candidate reuses the qualified
`b55fb5203e17a939e44e97873a6f430f1f3465d8816a73518d5e9ef3619720ef`
native executable. Configure the existing packaged interpreter with
`SOUND_READER_BARK_BINARY` pointing at that builder-owned binary and
`SOUND_READER_NATIVE_CUDA_ROOT` pointing at the qualified CUDA 12.9
toolkit. CMake checks the executable and CUDA library/EULA hashes,
stages the executable and three CUDA userspace libraries beside the
Bark worker, and includes the repository's upstream license notices.
The native executable is not rebuilt here. The GPU driver remains a
host dependency.

Select Bark and **Local model directory** in the OBS speech source.
The directory contains:

    bark/bark-small-q4_0.bin
    bark/history/en_speaker_0.bhp   (optional history directory)
    bark/history/en_speaker_1.bhp   (optional history directory)

The private interpreter and dedicated service launcher are installed
by the package. The service validates the existing model and optional
history checksums and only the native child gets the private CUDA
library path. Sources using the same canonical model directory share
one Bark service; the general speech reader is a separate route.
The service retains its original idle eviction and disconnect-aware
cancellation. Changing to another managed backend releases the old
route. Blank model directory keeps the external-service contract.
Missing or invalid managed assets do not fall back to an external
service. No model/history assets are staged.

    SOUND_TEST_MANAGED_READER=1 SOUND_TEST_MANAGED_BARK=1 bash tests/verify-staged-reader-runtime.sh build /models/reader

Local staged acceptance passed two Bark sources sharing one service,
actual Bark speech, same-directory switch to Kokoro with the prior
service reaped, and final service reaping. The staged launcher also
passed native cold/warm caller-disconnect cancellation (~20/121 ms
observed), queued cancellation isolation and real recovery. These are
observed test timings, not latency guarantees. The original English
text and voice restrictions remain. This is a CUDA-hybrid SM75 local
qualification, not a CPU package or broad GPU support claim. Nested
cleanup on abrupt OBS death, independent host, hosted CI, complete
redistribution review and model quality evaluation remain outstanding.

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
suppress prompt text, force the codec to its qualified CPU backend, reset
sampling and per-request state, and fix EnCodec compute allocator ownership.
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
intelligibility or successful emotional cue performance. The original one-shot tests did not include listening or ASR verification.
The private socket rejected invalid voices,
overlong text and invalid seed. Real Sound OBS source delivered
138208 frames at 48 kHz with 124239 nonzero and no bad samples;
picker, clock, deduplication and cancel receipt passed. Not a streaming, multilingual or GPU-only qualification.

### Resident-worker qualification

The real CUDA-hybrid test interleaves a different text, seed and
temperature between identical requests. Eight successful utterances
used one native PID, and repeated seed-42 plain speech was byte-identical
even after the different request. The test also kills the child, requires
failure rather than silent retry, verifies recovery on a subsequent
request, and proves idle eviction and another cold start. After warmup,
RSS was 605672 KiB and reached a plateau of 607832 KiB over five repeats.
This is a short-run check, not a long-duration soak. The model's weights
remain resident only while the worker is active.

An independent offline faster-whisper tiny.en CPU/int8 recognizer
correctly transcribed the eSpeak control and the plain Bark prompt
"Hello, this is a local audio test." The seed-42 expressive sample
was recognized as "That was surprising." A seed-43/temperature-0.8
sample of the same expressive prompt was misrecognized. That is
evidence of variable intelligibility, not proof of successful laughter.
No subjective listening or controlled acoustic-event measurement.
Cross-utterance speaker identity consistency, non-ASCII text and streaming remain unqualified.

```sh
python3 tests/verify-bark-resident.py /local/sound-bark /local/bark-small-q4_0.bin cuda-hybrid /local/receipts
```

### Sampling and text hardening

The semantic sampler now passes only the 10,000 semantic symbols plus
EOS to the distribution, rather than the 10,048 padded output logits.
The fine encoder uses explicit overlapping windows, samples only
previously unfilled positions, and uses matching logit/frame indexes.
Its embedding sum starts with the first lookup, removing the redundant
zero tensor. The sampling contract test checks vocabulary slicing
and exactly-once coverage for several padded lengths including
non-multiples of 512. Real CUDA-hybrid resident regression passed;
the previous short prompt samples were byte-identical, and independent
offline ASR still recognized the plain phrase correctly but misrecognized
the problematic expressive sample. No claim of better expressiveness.
A real 11.49-second clip exercised long generation, but not the
multi-window branch (which requires more than 1024 codec frames).
The real private socket produced byte-identical WAVs for straight
and curly apostrophes with identical sampling options. The full
configured Sound regression suite passed 16/16.

```sh
c++ -std=c++17 -I/path/to/patched/bark.cpp tests/verify-bark-sampling.cpp -o /tmp/bark-sampling-check
/tmp/bark-sampling-check
python3 tests/verify-bark-text.py
c++ -std=c++17 -Isrc tests/verify-bark-text.cpp -o /tmp/bark-text-check
/tmp/bark-text-check
```

### Native cancellation

The private speech endpoint uses one complete request per connection.
Closing the connection during model load or generation interrupts the
worker wait, terminates and reaps the native child, and discards partial
audio. Abandoned queued requests do not start inference or interrupt
another connected client. A subsequent request starts a fresh model;
successful uncancelled requests retain their resident model as before.
Clients must keep their request connection open until the response,
rather than half-closing the write side or pipelining more requests.
The existing 39-second deadline remains the final bound for connected
requests. This is process-level cancellation, not a cooperative
pause/resume or preservation of the model after an interrupted request.

Real CUDA-hybrid acceptance covers cold and warm cancellation,
queued-client isolation, and successful fresh synthesis after cancellation.
The regular private socket contract and configured 16-test Sound
regression suite also passed.

```sh
python3 tests/verify-bark-cancel.py /local/sound-bark /local/bark-small-q4_0.bin cuda-hybrid
```

### Optional synthetic speaker history

The two official Suno Bark v2 English history presets are now supported
through semantic, coarse and fine conditioning, rather than a seed-only
voice label. The default unconditioned voice remains unchanged. A history
is trimmed to the stage context budget and removed from decoded output.
Each request explicitly replaces or clears the history; the model itself
remains shared. This is fixed-preset conditioning, not voice cloning or
automatic speaker-history chaining between utterances.

Use the original en_speaker_0.npz and en_speaker_1.npz from
[Suno Bark](https://github.com/suno-ai/bark/tree/f4f32d4cd480dfec1c245d258174bc9bde3c2148/bark/assets/prompts/v2).
The reference generation algorithms are at that revision in
bark/generation.py (MIT notice in tools/bark-worker/LICENSE-SUNO).
Source NPZ SHA256: speaker 0
932f40d879ba8659f1ca26319ba64ea3b0647b2050fe24313bf42b0dff1fe241;
speaker 1
5e7f18015e1ab9b6302ded1e28a971af5306a72f193bb6c411f1948a083c8578.
Convert each using tools/bark-worker/convert_history.py SOURCE.npz
DESTINATION.bhp (NumPy required). The service validates the exact
converted hashes and accepts an explicit --history-dir containing
both files. The private BRK2 protocol is negotiated only when the
directory is configured; BRK1 remains available without it.
GET /v1/voices enumerates configured presets. Select default,
en_speaker_0 or en_speaker_1 in OBS or clients. Missing or invalid
preset configuration fails explicitly. No data files distributed.

Real CUDA-hybrid testing generated distinct WAVs for all three voices
with one resident process; reselecting the same preset reproduced
the WAV exactly, and default matched the pre-history binary byte for
byte. Both OBS voice selections emitted valid clocked audio.
An actual conditioned 10.17-second generation reached the fine-stage
multiple-window path. Independent offline ASR recognized four of five
short samples exactly; speaker 1 substituted the first word in one.
This is not a speaker-verification or subjective listening result.
The configured regression suite passed 15/16 initially; the NAM
timing-admission test passed on isolated rerun without changing its
budget. Cancellation and text bounds remain intact.

### Output headroom

Before PCM16 conversion, Bark measures the finite decoded utterance's
sample peak and applies a uniform attenuation only when necessary to
keep the peak at approximately -1 dBFS. This avoids hard clipping
at the WAV conversion boundary and preserves relative dynamics.
Quieter utterances retain the previous quantization exactly. This
is sample-peak headroom, not a true-peak limiter or loudness normalizer;
downstream effects and mixing can still overload.

On five previously qualified samples, two clipped outputs (7 and
66 full-scale samples) now have zero full-scale samples, and all
three quieter outputs are byte-identical to the previous worker.
The real preset isolation and seeded repeatability checks passed.
