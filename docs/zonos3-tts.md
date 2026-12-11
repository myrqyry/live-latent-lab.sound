# Zonos3 Mini local speech (Linux)

Select **Zonos3 Mini (local GGUF / CUDA)** in the existing Sound TTS
source. The official native reader is the expressive runtime; the old
llama.cpp configuration is retained only to protect existing installations
during migration. No additional source, dock, service, or build variant is needed.
The native reader transport, leases, cancellation and clocked playback are
shared with existing speech engines. Model choice is per source. Retention
uses the existing per-source settings (default unload after use); timed or
active retention amortizes cold initialization. GPU memory is shared with
other models. There is no cloud fallback or silent CPU-only substitution.
CUDA offload still permits CPU operators unsupported by the GPU.

Controls: 27 predefined voices (catalog from the pinned server), temperature,
seed, speed, loudness and text normalization language. A local PCM16 WAV
reference overrides the preset. Reference duration 1–60 seconds, mono or
stereo, 8–48 kHz, bounded to 12 MB. The worker opens a regular file without
following the final symlink and repacks only PCM into a canonical WAV before
sending it to its private authenticated loopback server. Use only reference
recordings with permission. Native logs are discarded. The server is owned
by the reader with the existing Linux parent-death contract. The source
splits text into at most 160 UTF-8 bytes per request. Zonos3 now streams
PCM directly to the sample-clocked playback worker with a 400 ms audio
prebuffer (short completed streams may play sooner). Other engines retain
their existing whole-WAV path. Consecutive text chunks share one sample clock and two reusable PCM
buffers; generation of the next chunk overlaps playback of the current
chunk. No added silence or rebuffering at a ready boundary. If the next
chunk has insufficient data at its boundary, wait up to two seconds for
validated PCM, then resume with a shifted sample clock. An expired recovery
budget fails the request. Model
pauses and changes in prosody between independently generated chunks
are not removed. Cancellation
retires stale audio and disconnects the stream; it closes the child on an
interrupted upstream response, rather than assuming instantaneous inference
cancellation.

## Managed runtime package

A Linux x86_64 local CUDA SM75 candidate can install the native server
and all four matching GGML libraries, plus the pinned CUDA userspace
libraries. Configure the existing reader package with
`SOUND_READER_ZONOS_RUNTIME` pointing at the qualified runtime directory
and `SOUND_READER_NATIVE_CUDA_ROOT` pointing at the builder's CUDA 12.9
toolkit. The CMake configuration checks exact hashes of the server,
GGML libraries, three upstream licenses, source-pin manifest, CUDA
libraries and EULA. It does not stage the CLI, driver or model files.

Select Zonos3 and **Local model directory** in OBS. The directory's
`zonos3/` subdirectory contains the four GGUF files and `voices/`
listed below. The packaged reader automatically discovers the native
server and model layout. Missing assets leave the backend unavailable
without preventing other reader engines from running. Legacy explicit
runtime arguments and a blank OBS model directory remain supported.
The packaged child uses only its private runtime directory for the
additional library search path; it does not add a developer toolkit path.

    SOUND_TEST_MANAGED_READER=1 SOUND_TEST_MANAGED_ZONOS=1 bash tests/verify-staged-reader-runtime.sh build /models/reader

Real staged OBS acceptance passed streaming speech, generation controls,
cancellation/recovery, reader sharing with ONNX Kokoro, three completed
utterances and final reader reaping. All three CUDA userspace libraries
resolved inside the Zonos package. Model steering and cloning controls
remain unchanged; this checkpoint did not rerun their full model-backed
matrix. Reused the qualified prebuilt server, not a new source build.
GPU portability, abrupt nested-child cleanup, complete distribution
licensing and hosted CI remain release gates.

## Official native runtime

The native runtime is qualified from the upstream [ZONOS3-Mini repository](https://github.com/Zyphra/ZONOS3-Mini)
commit `aaa1a9887046592759f950d60931141ff759a5ed`, GGML
`a05c9922613c6a2230dbb1d0de679519ecafb4f0` plus its 11 pinned upstream patches,
text normalization `bc3157c0e213bed7ee608c36c4e102f76994383b`. The
[official model release](https://huggingface.co/Zyphra/ZONOS3-Mini) revision
`2921b8821772b0bd10a04456863d21abf9d2f283` provides the following GGUF files:

- `backbone-ptq.gguf`: `66fceb6d73a8c30bde80249e4112bb308380ab7f3384fa11c8e4048115e4ceec`
- `zac-keep2.gguf`: `834e5b70b88294afc3c702a478487e0664dcc6b574c16fc6167d72444aabeafd`
- `spk-encoder.gguf`: `9539f340b70be246005403b9c254732e180e85e0b3c57fb1973f0d6bc6c59bdc`
- `steer.gguf`: `6e8e3f86e89a09801ce083b9286f43263ec696acfaff72e25aca537aa9efa90c`
- complete `voices/` directory from the same revision (82 files, 27 preset IDs).

Configure the *existing* reader using `--zonos-server /path/to/zonos3-server`
and `--zonos-native-root /path/to/gguf`, removing the previous two
`--zonos-backbone` and `--zonos-mmproj` arguments. Do not configure both.
The engine ID, OBS source ID, voice IDs, Unix socket, model leases and
clocked PCM protocol remain unchanged. The new worker uses private authenticated
loopback `/v2/generate`, CUDA, one batch slot, one decoder lane and a 480-frame
budget; it validates upstream format and converts finite float32 PCM to
bounded PCM16 for the existing reader endpoint. There is no CPU or cloud
fallback. The private runtime should ship with its matching GGML libraries
and license notices; do not substitute OBS or another backend's GGML.

Build on the qualified Linux host with CUDA 12.9, SM75 and GCC12:

```sh
git submodule update --init --depth 1 servers/ggml/ggml third_party/zyphra-textnorm
cmake -S servers/ggml -B /dev/shm/zonos3-native -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DGGML_CUDA=ON -DGGML_CUDA_FA=ON \
  -DCMAKE_CUDA_ARCHITECTURES=75 -DGGML_CUDA_NCCL=OFF \
  -DCMAKE_CUDA_COMPILER=/usr/local/cuda/bin/nvcc \
  -DCMAKE_CUDA_HOST_COMPILER=/usr/bin/g++-12 -DZONOS3_APP=OFF
cmake --build /dev/shm/zonos3-native --target zonos3-server zonos3-cli -j8
```

Flash attention is required: disabling `GGML_CUDA_FA` reproduced a fatal
startup error in the quantized backbone decode graph. Enabling it fixed
startup on the RTX 2070 SUPER without modifying upstream code.

The existing source exposes seven neural controls within upstream calibrated
ranges: valence, arousal, projection (whisper/loud), liveliness, pitch,
intonation and softness. All default to zero. Hidden-space controls retain
preset reference-code conditioning; pitch, intonation and softness require
speaker embedding mode and automatically use it. That can change perceived
speaker identity. Reference-file cloning also uses embedding mode. This is
native steering, not pitch shifting or EQ. All 44 normalization locale codes
(including both English variants) are served, preserving the old locale aliases.
Speed maps to the speaking-rate condition in UTF-8 bytes/s (15 × multiplier);
zero loudness/default speed leave the native buckets unknown. No silent
ignoring of native controls with an old worker: nonzero steering is rejected
on the explicit llama.cpp migration configuration. The shipped steering bundle
reports no steer-release schedule, accent adapters or editing capabilities;
no claims of those features being enabled. Phrase delivery is exposed in the OBS source with chunk-local span remapping.
See the simple controls and phrase delivery section below.

Model-backed test with the durable official runtime:

```sh
python3 tests/verify-zonos3-worker.py --native /path/to/zonos3-server /path/to/gguf /path/to/generated-reference.wav
```

The actual native OBS test uses the existing probe with
`SOUND_ZONOS3_TEST_STEERING=1` and a private reader configured as above.

## Previous llama.cpp runtime (migration bridge)

[ggml-org/ZONOS3-Mini-GGUF](https://huggingface.co/ggml-org/ZONOS3-Mini-GGUF)
revision `932e429e3c75b5eda8325bf9c21f6c3d2b3059e2` (Apache-2.0).
Use matching `ZONOS3-Mini-Q8_0.gguf` (SHA256
`60568efc88e2f9231f4f5c061e246421f575986642d72ab9ae68f77d6cf76be4`) and
`mmproj-ZONOS3-Mini-F32.gguf` (SHA256
`aeeb92325b4b6927bef656390b78e1246148065f947d8b59c2663557a809414d`).
Pinned [llama.cpp b13024](https://github.com/ggml-org/llama.cpp/releases/tag/b13024)
CUDA 12.8 Linux x64 (commit `2ed8d0971`), tarball SHA256
`f8af3ef71741a4f5c74abcc53753a9ff5e83ed108f8a0e170bbee3a729e7d236`.
Append these three options to the existing reader service, retaining other
backends:

```sh
--zonos-server /absolute/path/to/llama-server \
--zonos-backbone /absolute/path/to/ZONOS3-Mini-Q8_0.gguf \
--zonos-mmproj /absolute/path/to/mmproj-ZONOS3-Mini-F32.gguf
```

The runtime requires CUDA0 and is launched with 99 offloaded layers, 1024
context, one slot and authenticated loopback HTTP. Requests use `/tts`,
not an external speech provider. The existing reader additionally exposes
`/v1/audio/stream` for Zonos PCM16 with explicit HTTP chunked framing. The existing reader socket stays unchanged.
Model files are not bundled or automatically downloaded by the plugin.
On the local machine models and runtime live on Windows AI-Storage/models
and AI-Storage/dependencies respectively. The existing CUDA installation
supplies compatible runtime libraries. Other OS and GPU backends unqualified.

## Qualification (2026-12-06)

RTX 2070 SUPER, CUDA 12.9 installed, official b13024 CUDA 12.8 runtime.
Initial standalone CLI generated 5.533 s of mono 44.1 kHz speech in 11.13 s
wall time including startup (generation ~3.91 s). Persistent server ready
in 1.209 s; first request 6.069 s for 4.733 s of speech, warm repeat .515 s
for 4.733 s, alternate voice .556 s for 4.8 s, Spanish .364 s for 3.133 s,
clone of generated reference .844 s for 3.4 s. Peak sampled process VRAM
3384 MiB. Repeat SHA256 identical, different voices differ, invalid voice
rejected. Actual CPU fallback operators reported; no full-GPU claim.
These are individual timed observations, not latency guarantees or a
perceptual/voice-similarity score.

RED: reader missing Zonos configuration; old OBS module lacks selector and
fails playback. GREEN: real reader resident voice/clone/determinism,
unauthenticated request rejection, invalid reference/option rejection,
reference PCM-only repacking, child crash recovery, eviction. Actual OBS
TTS source passed 27-voice and control visibility, 44100 Hz valid PCM,
reference synthesis, clocked output, deduplication, cancellation and
recovery (three completions, zero failures). Existing Soprano worker passed
CPU and Vulkan recovery/eviction. Option and lease suites and 12 CTest
cases passed. Evidence: Windows AI-Storage/benchmarks/zonos3-mini.

Reproduce worker test:

```sh
python3 tests/verify-zonos3-worker.py /path/to/llama-server /path/to/model-dir /path/to/generated-reference.wav
```

Use the usual `verify-tts-obs.cpp` harness with `zonos3
Savannah_en-American_F_1` and a private reader socket configured as above;
`SOUND_ZONOS3_TEST_REFERENCE` points to a generated WAV for the second
request. No real-person reference needed.

Paired real GPU test: Zonos resident reader and optimized DAC44 in actual
libobs for 20 s. 17 concurrent utterances, first new text 5.613 s, other
requests .619–.651 s each for 5 s audio; DAC44 213 hops, 960000 frames,
sampled median/max 23.848/48.951 ms, complete trace with zero drops and no
recorded transport/pipeline fault. Cold initialization varied across runs;
no general claim of arbitrary all-effects concurrency.

## Local deployment

Installed module SHA256
`b42d36be758f49f6747ecd8e6b872220047fc2b7628c7d0567f6564d439ce2b3`.
The normal reader service is configured through one `reader.conf` override
containing the previous backend arguments plus the three Zonos paths.
The four previous ExecStart-only overrides and previous binary are preserved
in a checksum-verified Windows rollback archive. OBS was closed, the reader
had no loaded models/active leases before restart, and the actual installed
OBS probe through the normal service passed again (three completed, no
failed, 95983 initial frames, 73065 nonzero, cancellation/recovery and
reference controls passed). Model unloaded after testing. No additional
service, worktree or build configuration. No push for this new change.

## Incremental playback qualification

Pinned upstream supports predefined voices, reference embedding, speed,
loudness and temperature; no top-k/top-p control, learned emotion vector
or speech editing is exposed by this llama.cpp path. Warm native fixed-seed
repeat test: first PCM 52.2–82.4 ms vs whole PCM 668.3–800.3 ms, stream
completion 832.9–884.7 ms for 6.467 seconds of audio. Each mode repeated
exactly, but streamed PCM differs from whole PCM. Cold first stream in a
separate run was 6.087 seconds. Reader socket test: first cold/warm bytes
1.337/.054 seconds, complete 2.105/.838 seconds, same 570360 bytes and hash.
These are transport timings, not OBS audible onset timings.

The OBS source uses the existing worker plus one bounded request producer.
It validates PCM format and chunk framing, buffers 400 ms before playout,
clocks 20 ms packets, rejects late/malformed/truncated streams without
replaying or filling silence, and reports actual successful stream receipts
through `sound_tts_stream_stats`. Bounds: 40 seconds / 3,528,000 bytes per
request. Both worker and OBS must be updated together; the old WAV reader
endpoint is retained for existing clients. No automatic fallback to WAV.

RED: old reader rejected stream route and old OBS lacked stream receipt.
GREEN: real streaming reader deterministic and rejects invalid voice,
format, options, or backend. Actual staged OBS passed three utterances,
including reference and cancellation/recovery; zero initial underruns,
88200 initial source samples, 95983 captured host frames. Initial prebuffer
1428 ms (including cold init), reference request 285 ms; recovery 1467 ms.
Deliberate reader-boundary fault fixtures (not inference tests) rejected
wrong sample rate, missing terminal chunk, and buffer starvation; next
valid response recovered. Existing whole-WAV Zonos worker and Soprano CPU
worker passed; option and retention unit suites passed. The broader
existing OBS options test reached the Edge cloud fixture and timed out;
its canned speech text was used, no user text, and it was not counted as a
full pass. Logs are in the same Windows qualification directory.

Reproduce the streaming reader test against an isolated configured worker:

```sh
python3 tests/verify-zonos3-stream.py /path/to/private/speech.sock
```

Run the existing real OBS probe with `SOUND_ZONOS3_TEST_STREAM=1` in addition
to the generated reference environment. For boundary fault testing use
`python3 tests/verify-zonos3-stream-faults.py /path/to/obs-probe /path/to/module.so /path/to/data`.

The canonical 12-case CTest suite passed after the streaming implementation.

### Continuous chunk prefetch

The existing source now holds at most two per-chunk PCM buffers (3,528,000
bytes each), reusing the consumed slot. A single sequential producer
issues reader requests while the source plays the previous chunk, with
continuous cumulative sample timestamps across chunk boundaries. The
initial 400 ms prebuffer still applies. No new service, settings, model
instance, or inference concurrency is needed. Stop, edits and disable
retire the generation and both buffers; malformed or excessively late
responses fail rather than being counted as complete. Independent synthesis can still
include natural pauses or changes in delivery; this is transport continuity,
not a continuous autoregressive context across all text.

Actual 48 kHz host OBS capture with the installed previous module (RED):
770280 source frames across two chunks, completed but maximum packet gap
154256061 ns, no prefetched boundaries. New staged module (GREEN): same
770280 source frames (17.4667 s), one prefetched boundary, maximum observed
capture packet gap 354167 ns, zero underruns. An extended real model test
reused a slot across three chunks: 1114260 frames (25.2667 s), two
boundaries, same maximum observed gap, zero underruns. Cancel during a
subsequent long request stopped captured audio and recovered with a new
request. Ordinary reference synthesis/cancel/recovery and existing
wrong-header/truncated/starved-stream fault injection passed again.
No claim of gap-free playout under arbitrary GPU contention; a later
follow-up adds bounded boundary recovery, not mid-chunk recovery.

Use `SOUND_ZONOS3_TEST_PREFETCH=1` with the OBS probe; additionally set
`SOUND_ZONOS3_TEST_PREFETCH_REUSE=1` for three chunks, buffer reuse and
mid-utterance cancellation. Logs: `prefetch-{red,green,reuse,cancel,faults}.log`
in the existing Windows Zonos3 qualification directory.

The canonical CTest suite passed all 12 cases after prefetch.

### Bounded boundary recovery

A next chunk with fewer than 20 ms of available samples at its boundary
may wait up to two seconds for the existing 400 ms prebuffer or a complete
valid shorter response. The clock is shifted by the actual pause; no
samples are duplicated or manufactured. Ready chunks retain the continuous
clock. Mid-chunk starvation, malformed/truncated responses and expiration
of the boundary budget still fail. Cancellation remains generation-bound.
`rebuffered_boundaries` distinguishes recovered boundaries from ordinary
`prefetched_boundaries` in the stream stats. A recovered boundary may have
an audible pause; this does not guarantee continuous prosody or playout.

Boundary fault fixture RED: old source failed after one 44100-frame chunk
when the second was delayed 1.6 s from request start. GREEN: same fixture
completed two chunks (88200 frames), one recovered boundary, zero underruns,
600.553 ms maximum observed capture gap. A second-chunk delay of four
seconds exceeded the budget, failed after exactly one chunk, and reported
one underrun. Existing wrong-header, truncated, starved and recovery tests
passed. These are deliberate transport fixtures, not GPU benchmarks.

Actual concurrent model test on the RTX 2070 SUPER: 770280 source frames
(17.467 s) of two-chunk Zonos3 speech while optimized DAC44 processed 30 s
of 48 kHz audio, both actual libobs paths in separate processes. Zonos3
maximum capture timestamp gap 354167 ns, one prefetched boundary, zero
underruns. DAC44 320 hops, sampled median/max 21.671/26.899 ms, trace
320 entries with zero drops and no recorded transport/pipeline fault.
DAC44 was already processing when Zonos3 started and still processing
when Zonos3 finished. No all-effects concurrency claim. Evidence in
`boundary-contention-{zonos,dac44,reader}.log` and `boundary-{delay-red,recover,timeout,old_faults}.log`.

The canonical CTest suite passed all 12 cases after boundary recovery.


## Native runtime qualification (2026-12-06)

Official native CUDA startup passed after correcting flash attention. The
runtime was copied with matching GGML shared libraries, $ORIGIN RPATH,
licenses, source pins and checksum manifest to Windows
`AI-Storage/dependencies/zonos3/runtime-aaa1a988-cuda` (281 MiB).
All 86 model/voice assets verified against the pinned upstream revision;
asset root `AI-Storage/models/ZONOS3-Mini/zyphra/gguf`. Native acceptance
was repeated from the durable runtime with no build-tree library dependency.
Actual streamed float32 results: neutral fixed-seed repeat bit-identical,
4.4 seconds audio in .438/.449 seconds, excited 3.867 s in .403/.397 s,
calm 4.133 s in .418/.424 s, whisper span 4.533 s in .444 s, generated
reference clone 4.067 s in 1.417/1.406 s. First warm data 48–75 ms,
peak sampled process VRAM 1522 MiB. Unauthorized and invalid-control
requests rejected. Output differs under steering, but voice similarity,
subjective emotion accuracy and ASR quality have not been scored.

Native reader RED: original Engine lacks native-root configuration.
GREEN: all 27 existing IDs match the native catalog; seven controls affect
model audio, including same-reference comparisons for embedding-only controls.
Streaming deterministic, invalid inputs rejected, process death recovery,
lease eviction, multilingual request and reference repacking pass. Initial
preset pitch request rejected until embedding mode was selected correctly.
Actual OBS RED: installed module lacked steering fields. GREEN: staged
module exposed all seven sliders and locale choices, same text/seed/voice
neutral 108780 source frames vs positive valence/arousal 99960, no underruns.
Real native two-chunk prefetch: 732060 frames, one continuous boundary,
354167 ns maximum observed capture packet gap, zero underruns. Reference
synthesis, cancellation and recovery passed in actual OBS (3 completions,
zero failures). Option and retention tests passed. Evidence retained in
`AI-Storage/benchmarks/zonos3-mini` (`zyphra-*`, `native-*` logs).

The live OBS process was open during this qualification. The native Sound
module is staged, not installed; the running reader and its existing
llama.cpp configuration were left intact. The explicit migration bridge
is retained until safe deployment of the matching module and reader.
No second active service or source type was introduced.

The old configured llama.cpp worker passed neutral synthesis/recovery/eviction
and rejected native-only steering instead of ignoring it. Soprano CPU
worker and all 12 canonical CTest cases passed.

### Native local deployment

The preceding staging-only status was superseded on 2026-12-06: OBS was
closed and the shared reader had no loaded models or active leases. The
single `reader.conf` now selects the official native runtime and model
root, with previous backend arguments unchanged except for the Zonos3
runtime/model paths. No separate service or engine ID. Installed module
SHA256 `058447731c2c7f4a04cb3764a739640a4e38bbb1b38768f7d19de3b51736df03`.
The actual installed OBS module through the normal user reader service
passed neutral/steered synthesis (108780/99960 source frames, zero
underruns), reference synthesis, cancellation, deduplication and recovery
(three completions, zero failures). Reader active with no loaded models
or active leases after the tests. Previous binary and reader config
checksum-verified in Windows `AI-Storage/archives/sound-before-native-zonos.qtk30J`.
Evidence: `native-installed-steering.log`, `native-installed-stream.log`.
The explicit old configuration parser is retained for rollback and existing
external installations; it is not selected on this machine. No interactive
OBS scene/session was altered or launched for deployment.


## Simple controls and phrase delivery

The ordinary source exposes the voice picker, optional reference WAV,
readable language names, speaking speed, mood and energy. Select **Phrase
delivery** (Whisper, Emphasize, Excited or Calm), then enter one exact phrase
in **Phrase to affect**. All non-overlapping, case-sensitive occurrences in
that utterance are steered; if there is no match, normal delivery continues.
No markup or offsets need to be entered. This works with the same text
and plugin/STT relay paths. The source finds matches before chunking and
remaps the intersections to Unicode codepoint offsets within each chunk.
The native model performs the steering; acoustic timing remains model-dependent.
Choose **No special phrase** to return to unmodified phrase delivery.

**Show detailed voice controls** reveals a single native OBS group for
projection, liveliness, pitch, intonation, softness, loudness, variation
(temperature) and seed. Hiding it only changes the layout, not saved
synthesis values. Existing controls, defaults, locale values and source IDs
remain compatible. The older llama.cpp route rejects actual nonempty native
phrase spans rather than ignoring them.

Verified on the real native runtime: four phrase styles change fixed-seed
synthesis; repeated whisper is deterministic; malformed, overlapping and
out-of-bounds spans are rejected. UTF-8 tests cover repeated phrases, exact
reassembly, a match crossing the chunk boundary and a missing match. Actual
OBS source probe completed two steered spans over two chunks with zero
underruns, and checked detail visibility and retained settings. Whole-utterance
steering, legacy neutral compatibility and stream fault recovery also passed.
The canonical CTest suite passed 12/12. Evidence is retained in the existing
Windows Zonos3 benchmark directory (`phrase-*`).

### Unified speech source workflow

The input controls and Speak/Stop actions are now above model-specific
options. Automatic text monitoring appears only when a text source is
selected; manual text remains independent. Relay permission appears only
for cloud engines and automatic input, preserving existing saved consent
values when hidden. Zonos preset labels use readable language/accent names
without changing their IDs. The UX probe failed on all six checks before
this change and passed afterward. Real native phrase playback (two spans,
no underruns), Piper linked-text playback and native local actions passed;
canonical CTest 12/12. No cloud speech requests were needed. Evidence:
`ux-*` in the Windows qualification directory. OBS remained open; staged
module not installed during this check.

### Voice audition and speech activity

**Test voice (on source output)** submits a short fixed English sentence
using current local synthesis settings without changing configured speech.
It is visible for local manual input and refuses inactive or busy sources,
unknown voices, cloud engines and automatic text/STT/plugin input. The
normal OBS audio mix carries the sample; this is not a private audition.
Successful auditions count as completed source speech requests. The native
source action `audition` uses the same admission checks.

**Refresh speech status** reads the source activity without rebuilding
properties continuously or interrupting text edits. The readout distinguishes
inactive, queued, preparing audio, speaking, stopping, waiting, ready and
last-request failure; `sound_tts_activity_v1` exposes those states for future
live UI consumers. Preparing audio may include model loading; failure is a
generic diagnostic, not proof that a model is missing. No synchronous model
or network probe is performed by the property readout.

Actual libobs/Piper regression: previous build lacked the audition and
activity interface; new build accepted a local sample, captured valid audio,
observed speaking and ready states, preserved the configured text, rejected
busy/inactive/cloud/relay auditions, and reported failure for an invalid
voice. Contextual properties and actual Zonos3 reference streaming,
cancellation and recovery passed. Canonical CTest 12/12. Evidence:
`audition-*` in the Windows Zonos3 qualification directory. OBS remained
open; staged module only, no service restart or live UI inspection.
