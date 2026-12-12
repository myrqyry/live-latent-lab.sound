# Native Moshi / PersonaPlex preflight — 2026-12-11

Candidate only, not an enabled Sound backend. Upstream MIT source:
https://github.com/Codes4Fun/moshi.cpp, release v0.8.0-beta,
commit f1fabbd14a506076d4d0a9755811598220ee9e13. Model licenses
are separate and must be reviewed before redistribution.

Local Linux x64 release staged on the Windows storage volume under
`/media/myrqyry/Windows/AI-Storage/moshi-qualification/v0.8.0-beta/`.
Archive SHA-256 verified against the GitHub release asset:
`b30d25505ef53082c1c3f0aaf5d081d2fe268a0ea8b68d2e34f5f92259a579a0`.
Archive plus extracted runtime approximately 528 MiB. No model weights,
production installation or OBS configuration changes. Logs alongside
archive: device-list.log, personaplex-help.log.

Observed on yuzu-mint: shared library resolution, CUDA0 (RTX 2070 SUPER),
Vulkan0 (same discrete GPU), Vulkan1 (integrated Radeon), CPU discovery.
Both device-list and help commands print the requested output and exit 1;
not evidence of successful model loading. CUDA 12 libraries resolve.
VRAM free fluctuated from approximately 1.5 to 5.8 GiB during preflight.
The upstream 12.5-frame/s real-time threshold and published benchmarks
are not local inference measurements.

Recommended boundary: optional supervised native worker with pinned
Moshi/GGML libraries isolated from OBS and its existing inference
runtimes. Reuse Sound's GPU admission, bounded audio queues, generation
invalidation, cancellation and typed speech/signal contracts. Do not
inject SDL microphone capture into an OBS filter or duplicate a model
for Soma. Separate duplex conversation from request/response TTS;
prove actual audio input/output, latency, overload, teardown and
provider absence before exposing an enabled backend. No cloud fallback.

Next qualification requires explicitly authorized model assets on the
storage volume, model license review, headless benchmark and actual
streaming audio tests. Do not claim inference readiness from discovery.

## File-based CUDA inference qualification (2026-12-11)

Following the explicit continuation, downloaded only the STT 1B and
TTS 1.6B release manifests (nine unique checksum-pinned artifacts,
including shared Mimi, tokenizer and default TTS voice) into
`v0.8.0-beta/models` on the Windows storage volume. aria2 returned
9 OK, exit 0; 5.6 GiB on disk. No full-duplex model downloaded.
Converted STT revision f52b1bcb004c53254986764b3b60766059012ad5,
TTS af0002a5b17401f2c04365b3e2f34f6f71552b9e, shared codec
a39d64307b971321140a67dc1bc4a8b0e43e4e6b. Original Kyutai model
cards identify CC BY 4.0 weights; conversion and individual voice
provenance must still be reviewed before redistribution.

Local qualification directory contains `speech-models.aria2`,
`speech-download.log`, `run-qualify-speech.sh`, input/output files
and logs. Test runner explicitly selects CUDA0, file input/output,
SDL dummy driver, timeout, existing same-user cold-init and audio
pressure lock inodes held throughout each invocation. Conservative
minimum free VRAM checks 3500 MiB STT and 5200 MiB TTS are test
thresholds, not measured model requirements or an ongoing reservation.
No microphone, playback, OBS restart or model fallback. No change to
Sound runtime or model registry.

| Run | Model frames/s | Wall seconds | Result |
| --- | ---: | ---: | --- |
| Initial STT, synthetic 3.565 s espeak sample, overlapping download | 6.854437 | 11.12 | model completed; strict phrase assertion failed |
| Initial TTS, same fox sentence, seed 0 | 9.913454 | 16.15 | valid non-silent PCM |
| STT of initial generated WAV | 69.325737 | 2.78 | nearly correct sentence, initial 'be' rather than 'the' |
| Repeat TTS after download | 14.781793 | 6.49 | 5.04 s 24 kHz mono WAV |
| Repeat STT after download | 70.063698 | 2.38 | same synthetic-speech recognition errors |

Initial TTS produced 120960 signed 16-bit samples at 24 kHz mono,
RMS 1821.26 and peak 12908. Initial/repeat synthetic STT transcript
was 'quick driving five some over the lazy dog' with end-of-turn
marker; generated speech transcript was 'be quick brown fox jumps
over [end of turn detected] the lazy dog.' This is functional actual
model inference, not recognition quality qualification. TTS repeat
exceeds 12.5 frames/s during generation, but cold load+generation
still exceeds 5.04 s of output; do not advertise guaranteed real-time
performance. GPU concurrency and OS file cache not controlled. Peak
VRAM not measured, no listening or live streaming test, no PersonaPlex,
Vulkan inference, CPU inference or OBS backend implementation yet.

Next: qualify persistent worker path with actual model frames and
bounded PCM queues; compare to existing STT/TTS backends before
adding provider selection. Full-duplex PersonaPlex needs separate
model/VRAM/latency qualification and must not take over reviewed Soma
actions. No live install/push.

## Resident native TTS session qualification (2026-12-11)

Added an opt-in **qualification executable**, not an OBS provider:
`tools/moshi-worker/main.cpp`. Uses the released libmoshi/GGML and
Sound's existing GPU admission header. A caller supplies a private
inherited stream socket; no listener or SDL capture/playback. Load
one CUDA0 model, codec, voice and generator, reply READY, then accept
length-prefixed printable ASCII (1–600 bytes) and return complete
PCM16 mono 24 kHz WAV packets using the existing native reader's
little-endian packet framing. Fixed qualified voice/temperature/seed;
no extra voice or option claims. Four-request maximum, 90 seconds
maximum PCM per response, 1500 generation-step guard, 30-second socket
idle timeout and five-second socket write timeout. The test supervisor
uses a socket deadline and terminate/kill/reap on failure; this does
not make a running CUDA kernel instantly cancelable. Cold-init lease
released after model setup; pressure lease retained for the session.
Missing artifacts, unavailable/busy admission, invalid packet size and
nonfinite/over-limit output fail closed. This prototype assumes trusted
locally staged, previously checksum-verified assets.

Reproduction from the existing staged qualification directory:

    base=/media/myrqyry/Windows/AI-Storage/moshi-qualification/v0.8.0-beta
    bash tools/moshi-worker/build-qualified.sh "$base" "$base/moshi-resident"
    python3 -B tests/verify-moshi-resident.py "$base/moshi-resident" \
        "$base/moshi-bin-linux-x64-v0.8.0-beta" "$base/models"

The build uses Moshi source f1fabbd14a506076d4d0a9755811598220ee9e13,
GGML base headers 8cf09e9cd3c227ecb42aefc544c820b6c63a28f3 and
SentencePiece v0.2.0 headers 17d7580d6407802f85855d2cc9190634e2c95624.
All are checked out on the Windows storage volume. The release GGML
reports version 0.9.4, commit 8cf09e9c-dirty; unpublished changes are
not reconstructable from the base header checkout. Tested binary
links the released libraries, not other OBS/GGML installations. Build
script checks source revisions and tracked cleanliness; it does not
reproduce the upstream release binary or certify arbitrary SDKs.

RED: missing executable failed resident acceptance. GREEN: real
CUDA model produced two distinct non-silent WAVs in the same PID,
4.178 s for 5.04 s audio and 3.082 s for 4.00 s audio. Repeat after
build-script and preflight test additions: 4.115 s and 3.023 s,
respectively, same output durations, PID 869673. Empty packet exits 1.
Separate real lock-contention fixtures refused cold-init and audio
pressure before model loading, missing model refused. Sound's actual
WAV decoder regression passed both resident and both previous CLI
WAVs plus malformed/truncated/rate cases; ring-buffer, RT queue and
text regressions passed. First augmented test run had a Python test
source escaping mistake, corrected before final acceptance; first
WAV regression invocation omitted required fixtures and returned 2,
correct invocation passed. No full combined OBS suite run.

Output and logs: `resident-qualification.NV5i77/` under the staged
volume. Round-trip Moshi STT identified the fox sentence (initial
'be' instead of 'the') and 'Hello from Live Late and Lab' (intended
'Hello from Live Latent Lab'). Distinct content, imperfect recognition,
not a listening-quality or general accuracy measurement. No model
reload between utterances. Timings exclude startup and do not measure
OBS audio latency. Upstream's moshi_lm_machine_reset resets queues and
padding, not transformer history; this is a single bounded continuous
session, **not independent stateless requests**. Do not share across
unrelated callers or expose in production TTS until full context
reset/isolation, supervised cancellation, eviction, model validation
and actual OBS speech/action playback qualify. No streaming PCM
publication or full-duplex inference yet. No install, restart or push.

## Independent utterance reset qualification (2026-12-11)

Supersedes the preceding continuous-session limitation for the tested
cross-attention TTS model only. The public reset API was insufficient:
A/B/A in the original resident worker yielded 5.04 / 4.00 / 5.84 seconds,
and A WAVs differed. This regression combines history and RNG effects;
source inspection separately identified the retained LM and codec state.

The new local MIT upstream patch `tools/moshi-worker/utterance-reset.patch`
adds a started-context-checked TTS reset, restores registered state tensors
(including KV and codec convolution history), transformer offsets and
voice cross-attention, clears the speech machine and delayed token cache,
and resets Mimi token/frame buffers. The worker reseeds before each
request. No weight reload or fresh generator per request. Does not apply
to PersonaPlex, non-cross-attention models or prefix-conditioned sessions.
Upstream release remains unchanged. The private rebuild is named
libmoshi-loam.so and links the qualified release GGML/SentencePiece
libraries, with the previously documented dirty-GGML provenance limit.

Rebuild in a NEW output directory on the storage volume:

    base=/media/myrqyry/Windows/AI-Storage/moshi-qualification/v0.8.0-beta
    out=$(mktemp -d "$base/reset-qualified.XXXXXX")
    bash tools/moshi-worker/build-qualified.sh "$base" "$out/moshi-resident"
    python3 -B tests/verify-moshi-resident.py "$out/moshi-resident" \
        "$base/moshi-bin-linux-x64-v0.8.0-beta" "$base/models" "$out"

Two actual CUDA A/B/A runs passed; final recorded at
`reset-final.ZYRUqA/`, PID 883692. Generation 4.315 / 1.854 / 4.200 s
for 5.04 / 2.00 / 5.04 seconds of audio, excluding model startup.
First and third WAVs byte-identical, SHA-256
f4e8ef18ee1d3a04ec1bacb6ddd552dd6f2b99362604d4a2a7c8c5ee86df3109;
B differed and was non-silent. Admission and invalid-request regressions
passed, actual Sound WAV decoder accepted the three outputs and rejected
malformed variants. Same worker PID. This is bounded empirical evidence
for one model, voice, fixed seed and input sequence, not a proof of
arbitrary model isolation, language coverage or bitwise reproducibility
on other hardware. Existing four-request limit retained. No full OBS
suite, reader provider selection, streaming PCM, production installation
or push. Next: integrate supervision and request validation/asset checks
with the existing local reader, qualify cancellation, idle eviction and
actual OBS speak/stop before exposing the backend.

## Sound reader integration

The existing reader now accepts the opt-in model ID moshi_native,
voice default, empty synthesis options, whole-utterance WAV only.
OBS exposes **Moshi / Kyutai (native CUDA, experimental)** with a
single qualified Expresso voice, no unsupported speed/seed controls,
and existing source speech input, native actions and retention UI.
Printable ASCII only; C++ splits long text at 160 bytes for the
existing deadline. No STT backend or duplex conversation claim.

The native adapter checks all five required artifacts against upstream
manifest sizes and hashes, verifies stable file identity before use,
and refuses missing/changed assets. The trusted provisioned library
and executable are separate from those model checks. Each request has
a 39-second overall reader deadline including checksum/initialization.
Caller socket readability after the request indicates disconnect or
unexpected pipelining; retire/terminate/reap the child, never retry
or fall back. The native child also checks parent socket state between
generation steps, not inside a running kernel. Existing shared GPU
admission remains in force. Four-request cap and 20-second hard idle
eviction override long/keep-warm leases; explicit release with TTL 0
also evicts. This is intentionally more conservative than other reader
engines. Retention status reflects actual live children after sweep.

External reader configuration (do not replace an active socket):

    python3 -B tools/tts_worker.py --mode reader --device cpu \
        --assets /models/reader --socket /private/speech.sock \
        --moshi-worker /qualified/moshi-resident \
        --moshi-runtime /qualified/upstream-release \
        --moshi-model-root /qualified/models

For an existing **locally provisioned** managed reader stage, put the
patched executable and its adjacent libmoshi-loam.so under
reader-runtime/moshi-native/, the upstream release libraries under
moshi-native/runtime/ (local symlink or provisioned directory), and
the pinned model tree under the selected model root's moshi/ directory
(Codes4Fun/ and kyutai/). The current run-reader detects that explicit
provision and launches the existing shared reader; no separate service
required. The Python adapter is included in reader-runtime worker
installation. CMake does not distribute or download Moshi model/runtime
binaries. Redistribution and portable package qualification remain
separate gates.

RED: real HTTP reader rejected unknown Moshi CLI arguments before
integration. GREEN: real socket runs, three utterances with A/B/A
byte identity, one process, invalid voice/options/Unicode rejected,
disconnect during fourth request retired native child, recovery in
new process and TTL-zero eviction. Hard-idle repeat passed at 20.46 s
despite a Keep warm lease; prior attempt returned 503 on first synthesis,
cause unconfirmed, no failure on repeat. Rebuilt TTS-only OBS module and
patched native executable at reader-final.cyUDCf; actual isolated
external reader /tmp/sound-moshi-obs.4P67Mq and staged managed reader
/tmp/sound-moshi-obs.4hRaD3 both passed: 95968 first-utterance capture
frames, 83413 nonzero, 1.980 s timestamp span, zero invalid samples,
three completed and zero failed; Stop cancelled synthesis without stale
audio and next speech recovered. The managed test used existing
qualified CPython runtime, two Moshi sources shared PID 910128,
one removed and surviving source spoke; last reader reaped.
No installed runtime altered. Three model-free policy tests plus
four options and six retention tests passed. Actual external and
managed speech are distinct from a complete packaged distribution.
Full Sound effect matrix, abrupt host failure, platform portability
and live microphone/streaming PCM are still unqualified.

## Incremental PCM playback

The optional source setting **Stream speech as it generates
(experimental)** reuses Sound's existing two-slot streaming playback
and private reader. It defaults off; existing WAV requests and saved
sources retain their original behavior. Changing this setting invalidates
the current speech generation just like changing voice/backend. No new
socket or runtime dependencies.

The native request length's high bit selects streaming mode. Old WAV
requests and READY handshake are unchanged. Each successful decode
emits exactly 3840 bytes (1920 signed little-endian PCM16 samples,
80 ms at 24 kHz mono), with an explicit zero-length packet only after
successful completion. The supervisor validates block geometry and
40-second PCM bound, requires the terminator, and retires the child on
truncation, disconnect or failure. HTTP /v1/audio/stream sends the
native sample rate (24000) and chunked PCM, and does not send a successful
HTTP terminal chunk on failure. An old unpatched worker rejects a
streaming request rather than silently substituting another route.
The previous 39-second request deadline and four-request/20-second
idle caps remain; WAV retains its 90-second output bound.

OBS uses a 1200 ms initial prebuffer (Zonos remains 400 ms at 44100 Hz),
20 ms sample-clocked playback blocks, two bounded slots of at most 40
seconds of audio, and the existing generation cancellation. No inference,
socket I/O, or waits on the OBS audio callback. A delayed linguistic
boundary may rebuffer for up to two seconds; mid-chunk starvation,
bad headers and incomplete streams fail, never replay or invent PCM.
The larger Moshi prebuffer is a conservative policy, not a guarantee
against slow GPU inference. Long multi-chunk playback across native
worker recycling has not been separately qualified.

Actual CUDA acceptance, 2026-12-11, native rebuild at
stream-qualified.lWGTvD/ on the Windows storage volume:
- RED: old reader returned 400 for the PCM route while WAV worked.
- First real stream: initial PCM 0.397 s, total 4.426 s; exact
  match to WAV. Cancellation retired the child; the following request
  returned 503 (cause not established).
- Repeat: initial PCM 0.413 s, total 4.247 s; 120960 frames / 5.04 s,
  byte-identical to WAV, cancellation and recovery passed.
- Real OBS streaming probe /tmp/sound-moshi-obs.pNNSjw: playback
  started while the HTTP producer remained active; cold prebuffer
  time 5650 ms, warm 1308 ms, recovery 5553 ms. Three completed,
  zero failed and zero underruns; Stop during audible streaming,
  subsequent recovery, 241888 first-utterance 48 kHz capture frames,
  231006 nonzero, 5.020 s timestamp span and no invalid samples.
  These are separate measurements, not a controlled end-to-end
  latency benchmark or a subjective listening-quality evaluation.
- Rebuilt TTS-only module; default WAV OBS regression passed at
  /tmp/sound-moshi-obs.sy5UCi (three completed, zero failed,
  cancellation/recovery). Existing 44.1 kHz Zonos OBS protocol
  fault fixture passed wrong-header, truncation, starvation,
  receipt and recovery assertions; no actual Zonos model run.
- Four Moshi policy tests (including five exact-block/terminal
  protocol cases), four speech options and six retention tests passed.

Reproduce using the explicitly staged native streaming worker:
    python3 -B tests/verify-moshi-stream.py WORKER RELEASE_DIR MODEL_ROOT
    SOUND_MOSHI_TEST_STREAM=1 SOUND_MOSHI_WORKER=WORKER \
      SOUND_MOSHI_RUNTIME=RELEASE_DIR SOUND_MOSHI_MODELS=MODEL_ROOT \
      bash tests/verify-moshi-obs.sh /path/to/built/sound.so

Streaming is opt-in because cold startup and GPU throughput vary.
The full Sound matrix, managed streaming stage, arbitrary long text,
mixed GPU-load stress, broader languages/voices, STT and full-duplex
speech remain unqualified. No production install/restart/push.

## Resident streaming STT qualification

Native STT candidate only, not yet exposed as an OBS backend.
The existing STT filter resamples capture to 16 kHz mono and owns
gating, preroll, partial/final publication, epochs and cancellation.
A future worker-side adapter must preserve those contracts, perform
continuous 16-to-24 kHz conversion and never block the capture callback.
No new listener, microphone capture, cloud fallback or parallel
transcript service.

The separate tools/moshi-worker/stt.cpp executable reuses the isolated
Moshi/GGML build and shared GPU leases. It explicitly selects CUDA0
and the pinned non-cross-attention STT 1B model, requires 3500 MiB
free before load (qualification threshold, not measured requirement),
keeps model/codec weights resident, and holds the shared audio pressure
lease until exit. Upstream generator ownership is not suitable for
repeated allocation: unref deletes the outer generator but does not
release its raw state pointers. Instead the extended local MIT patch
adds a narrowly scoped started-context-checked STT reset, restoring
transformer tensor state, token cache and offsets; Mimi encoder reset
also clears its registered tensors and frame/token buffers.
No upstream binaries or checkouts changed.

The private socket protocol uses little-endian uint32 lengths:
READY handshake; R (one byte) resets/discards any prior phrase; exact
3840-byte PCM16 mono 24 kHz blocks (80 ms) return cumulative text;
zero-length request finalizes with 12 zero audio frames (0.96 s)
for the model's 0.5 s delay. Empty text replies are valid. No VAD
markers are inserted into text; Sound will remain owner of phrase
boundaries. Bounded to 375 input frames per phrase, 8192 bytes text,
16 resets per process, 30-second read timeout and 5-second write
timeout. No streaming ASR production supervisor yet. Trusted local
assets assumed by executable; qualification checks all four pinned
file digests, not an ongoing runtime asset validation guarantee.

Reproduction using existing staged files and two 24 kHz mono PCM16
WAV fixtures resident-1.wav and resident-2.wav from earlier TTS test:

    base=/media/myrqyry/Windows/AI-Storage/moshi-qualification/v0.8.0-beta
    out=$(mktemp -d "$base/stt-qualified.XXXXXX")
    bash tools/moshi-worker/build-qualified.sh "$base" "$out/moshi-stt-resident" stt
    python3 -B tests/verify-moshi-stt-resident.py "$base" "$out/moshi-stt-resident" "$base/reset-final.ZYRUqA"

RED: acceptance failed for missing native executable. GREEN: actual
CUDA A/B/A in a single PID, first run 1.114 / 0.498 / 1.007 s
processing 5.04 / 2.00 / 5.04 s audio. Repeat 1.087 / 0.498 /
0.982 s, same transcripts and 11 / 5 / 11 changing partials.
A = ' be quick brown fox jumps over the lazy dog.' (one word error);
B = ' Hello from Live Latent Lab.' Exact A repeat, distinct B.
Second test also verified four pinned file digests, missing model
refusal, real cold-init/pressure lock contention, partial phrase
discard followed by exact B, malformed frame refusal. Native process
exited; no live input or microphone. Evidence in
stt-qualified.vsjrpC/stt.log and stt-repeat.log on storage volume.
Actual TTS A/B/A regression rebuilt against extended patch, passed
admission/invalid-request and identical PCM assertions
(stt-patch-tts-regression.p3sxNf/tts.log). No full Sound matrix.

Processing timings exclude model startup and include explicit tail
silence computation, not paced microphone or OBS latency. Quality
and reset qualification limited to two synthetic speech recordings,
not broad ASR accuracy or multilingual coverage. No simultaneous
Moshi TTS/STT GPU qualification; exclusive audio pressure currently
prevents both workers holding admission at once. Next: integrate
supervised private socket backend into SttBackend and the actual
STT filter, validate 16-to-24 kHz conversion, bounded deadlines,
epoch cancellation, missing runtime diagnostics and typed partial/final
publication in real OBS. No production install, restart, download or push.

## OBS STT filter integration

The qualified Linux CUDA recognizer is now an explicit opt-in engine
**Moshi / Kyutai (native CUDA, experimental)** in the existing lll.sound
STT filter. Choose the local model root (containing Codes4Fun/), native
STT executable from the qualified build and upstream release library
directory. No model downloads or fallback. The plugin uses its existing
worker-owned SttBackend, capture queue, preroll/gate, caption history,
epoch cancellation, final sequence and v1/v2 transcript procedures.
No extra port, model on the audio thread or duplicate caption system.
The native process is launched via posix_spawn and an inherited private
socket; existing PosixChild owns termination/reap. Worker I/O uses
20 ms cancellation polling, 25 s readiness deadline and 8 s per
exchange deadline. These are not hard guarantees against uninterruptible
OS tasks. The worker uses the libobs resampler to convert the existing
16 kHz mono phrase stream to 24 kHz, collects exact 80 ms PCM16 blocks
and flushes the resampler tail with a bounded 80 ms zero pad before
native finalization. No frame conversion or process I/O in capture.
The adapter recycles before a 17th reset or at next phrase after 25 s
idle; the native child itself exits after 30 s without requests.
Ready reflects capture admission, not guaranteed resident weights
after idle. In-flight epoch cancellation retires the child when I/O
is interrupted; disable/detach closes it. No CPU fallback.

Each cold native launch now checks sizes and upstream manifest hashes
of the four required STT artifacts using OpenSSL EVP, before model load.
The explicitly selected executable/library and local model directories
remain trusted provisioned inputs; hashes are not a concurrent-writer
or arbitrary executable integrity guarantee. No model redistribution.

RED: new STT configuration tests failed to compile before the three
Moshi settings were added. GREEN: configuration, caption history,
preroll/capture, wake, SPSC ring and RT queue/heap tests passed.
Initial real OBS runs at 48000 and 44100 both passed; final updated
native checksum-validating and STT-only module builds repeated both.
Final artifacts/logs stt-verified.JVVCIJ/ and stt-obs.QP9MLQ/ on
Windows storage. Same-size corrupted configuration rejected before
inference. Final 48 kHz cold readiness 2749 ms, 13 partial changes,
first partial at 1060 ms of paced fixture, final inference 214 ms.
44.1 kHz cold readiness 2790 ms, 12 changes, first partial 1060 ms,
final inference 204 ms. Both recognized the fox sentence (punctuation
differs), final and partial caption routing, no dropped samples,
unchanged stereo dry audio, silence/mute suppression, missing model
diagnostic, actual CUDA0 status, disable during partial and no stale
final, re-enable recognition. The test reuses the existing real OBS
Nemotron streaming fixture in an explicit Moshi mode, without the
optional SA3 coexistence run. No microphone capture: paced generated
speech fixture only, not a general accuracy or latency benchmark.

Reproduce with the staged inputs (new scratch directory for outputs):
    bash tests/verify-moshi-stt-obs.sh MODULE DATA WORKER RELEASE_DIR MODEL_ROOT WAV NEW_WORK_DIR
The seven arguments are existing absolute paths; NEW_WORK_DIR must
be an empty existing directory. The test runs both OBS rates using
isolated libobs, not an installed production session.

Full effect matrix, actual Nemotron/Whisper/Parakeet inference
regressions, prolonged idle/recycle stress, natural microphone and
multilingual accuracy, package distribution and concurrent GPU
STT/TTS remain separate qualifications. Current exclusive audio
pressure lease prevents both Moshi native models residing together.
No installation, push, OBS restart or new model downloads.

## GPU residency and mixed-device feasibility

Measured native workers on the RTX 2070 SUPER (8192 MiB), with the
normal desktop/OBS-related workloads left in place. Both separate
CUDA measurement runs used the existing same-user cold-init and
exclusive pressure leases, actual inference, per-process NVIDIA
memory samples and process exit/reap. No forced concurrent GPU load.
The second native TTS process was explicitly refused while CUDA STT
held pressure; sequential handoff then succeeded.

| Run | Baseline free MiB | Ready worker MiB | Sampled peak worker MiB | Min free MiB |
| --- | ---: | ---: | ---: | ---: |
| STT initial | 5820 | 2420 | 2762 | 3057 |
| TTS initial | 5819 | 4200 | 4362 | 1457 |
| STT repeat | 5735 | 2420 | 2762 | 2917 |
| TTS repeat | 5683 | 4200 | 4362 | 1452 |

Sum of independently measured ready footprints 6620 MiB; sum of
sampled peaks 7124 MiB, already beyond observed available VRAM by
1304 MiB in the first run, without headroom. Separate peaks are an
estimate, not a simultaneous allocation measurement or guaranteed
upper bound. Other workloads fluctuate. The 100 ms sampling loop
plus nvidia-smi overhead may miss transient peaks. The current
5200/3500 MiB free checks are conservative admission thresholds,
not measured reservations. Do not remove or weaken the shared
GPU leases merely to make two model loads succeed. No changes
to shared Sight/Sound/Soma admission or OBS provider policy.

Explicit alternate experiment: the standalone STT executable now
accepts --cpu-qualification [4|8]. It loads only the existing
qualified release icelake CPU backend on supported x86-64 ISA,
sets four or eight threads, verifies the same model files, and
does not acquire GPU-only leases because it does not initialize
a GPU backend. Default invocation remains CUDA0 with the original
GPU admission checks and no fallback. This CPU mode is not
registered in OBS. The explicit qualification executable still
uses trusted local release files, not a general portable CPU pack.

RED: the original native STT rejected the explicit CPU argument.
GREEN: actual CPU STT and CUDA TTS loaded together, generated
transcript and valid non-silent WAV concurrently, and both
remained alive during the test. NVIDIA compute-process accounting
reported zero GPU memory for the CPU recognizer. TTS retained its
normal exclusive lease. Both children retired afterwards.

| Mixed run | STT audio s | STT wall s | TTS audio s | TTS wall s |
| --- | ---: | ---: | ---: | ---: |
| 4 threads initial | 5.040 | 8.252 | 5.040 | not separately measured |
| 4 threads repeat | 5.040 | 7.363 | 5.040 | 4.475 |
| 8 threads | 5.040 | 12.828 | 5.040 | 4.586 |

Each transcript had 11 changing partials and the same one-word
fox-sentence error as previous native STT tests. CPU processing
is slower than real time on this loaded Ryzen 7700 desktop for
both tested settings. Four threads was better in these runs;
this is not a controlled thread-scaling benchmark. No CPU
selection in production UI, sustained real-time or duplex claim.
The unchanged default CUDA STT path passed pinned asset,
content/phrase isolation, discard, corrupted asset and lock
contention regression after the CPU qualification addition.

Reproducible tests (existing qualified paths, no downloads):
    python3 -B tests/measure-moshi-cuda-residency.py STT TTS RELEASE MODELS WAV NEW_EMPTY_EVIDENCE_DIR
    python3 -B tests/verify-moshi-mixed-residency.py STT TTS RELEASE MODELS WAV 4
    python3 -B tests/verify-moshi-mixed-residency.py STT TTS RELEASE MODELS WAV 8

Evidence directories on Windows storage: residency.8Emlu4
(initial per-PID CSVs, mixed logs, CUDA regression),
residency-repeat.ASQ6o3 (checked-in measurement harness repeat).
Build directory named in last-stt-cpu-final.txt. The first
adaptation of the measurement script had an indentation error,
corrected before successful repeat.

Next viable investigation: lower-memory/lower-compute speech model
or an explicitly selected already-qualified lightweight CPU STT
engine alongside CUDA Moshi TTS, before testing real OBS coexistence.
PersonaPlex is a separate model/architecture and needs its own
memory and latency qualification; these two speech engines do
not constitute a full-duplex conversational model. No automatic
device fallback, installation, push, restart, additional downloads,
or full effect matrix run.

## Local weight quantization and memory qualification

The earlier residency work is preserved in df2c0ac. The pinned
Moshi API quantization flag affects safetensor conversion; preexisting
GGUF loads bypass that conversion. Added a small offline CPU-only
converter at tools/moshi-worker/quantize.cpp, using the same pinned
GGML release library. No downloads or changes to original models.
Scope: trusted local metadata-free Moshi GGUF caches, not a generic
GGUF quantizer. Q4_0/Q8_0 matrix conversion and transformer-only
variants; preserve tensor names, dimensions, norms/biases, tiny
STT extra heads, unsupported shapes, and non-selected tensors.
Row batches limited to 64, no nonfinite selected weights, new
destination only; do not run against concurrently modified inputs
or outputs. No production model picker or device fallback changes.

Before conversion, checked both original weight file SHA-256 values
against release manifests. Generated derivatives on Windows volume:
quant-stt.29SmB6/ under the existing qualification directory.

| Derivative | Bytes | Changed matrices | SHA-256 |
| --- | ---: | ---: | --- |
| stt-q4_0.gguf | 556768288 | 98 | 8a167883a22c508047998d6fe19d629d5f1218231dc2e86a88c746b7ca9801cd |
| tts-q4_0.gguf (rejected) | 1037250464 | 418 | 52032c44440c95090511e15687c241a69c42a6e4233c6e0ce7034ca8d904a11b |
| tts-q4-transformer.gguf | 2116111392 | 96 | 75001ef593068dc691e04f4c783d46720a649d468be5cc030b5de683062bcc0b |

The STT and TTS native test executables accept explicit
--q4-qualification PATH; STT can additionally take the existing
--cpu-qualification 4. Cold launches verify original and exact
derived model sizes/hashes. Default invocation still uses the
original weights, existing admission thresholds and leases. TTS
now accepts ONLY the transformer-only derivative in this
experimental mode, not the failed all-matrix artifact.
Neither selector is wired into OBS or the Python reader.

RED: previous converters/workers absent or rejected explicit new
modes. GREEN: tiny synthetic GGUF checks all four quantizer modes,
preserved tensor geometry, untouched depformer in selective mode,
norm/output head/unaligned data, nonfinite refusal, no overwrite.
Only Q4 modes tested with real model inference. STT Q4 recognized
fox fixture on CUDA and on CPU alongside original CUDA TTS:
5.510 s for 5.040 s, 11 partials, one word error, versus previous
7.363 s mixed BF16 CPU. Still below real time in that mixed run.
CUDA pressure refusal and sequential handoff continued to pass.

Aggressive all-matrix Q4 TTS initially passed non-silent A/B/A
PCM and peaked at 1840 MiB, but its output could not be transcribed
by original CUDA STT (empty partials/final), with high signal peaks
and RMS. Do not equate valid PCM with speech. That derivative is
retained as a rejected experiment, not accepted by current native
worker. Transformer-only Q4 retains acoustic depformer, conditioning,
embeddings and output projections outside transformer. Actual CUDA
A/B/A passed, 4.055 / 1.805 / 4.199 s generation for 5.120 / 2.080 /
5.120 s audio; A byte-identical and B distinct. Independent original
BF16 CPU STT recognized complete fox sentence and "hello from live
layton lab." Intended second phrase "Hello from Live Latent Lab."
Limited content acceptance, not subjective voice/quality equivalence.
Original CUDA STT content check was refused during transient VRAM
pressure (2065 MiB free observed afterwards); explicit CPU test
was used instead, no automatic fallback. Default original TTS
A/B/A regression passed after final selector change.

| Worker | Original peak MiB | Selected quantized peak MiB |
| --- | ---: | ---: |
| STT | 2762 | 1406 |
| TTS | 4362 | 2870 |
| Estimated sum | 7124 | 4276 |

Separate PID samples on same RTX 2070 SUPER. Final sequential
experiment baseline 5705 MiB free STT, 5838 MiB free TTS; 5738 MiB
free after both exited. Estimate gives approximately 1.4–1.5 GiB
headroom at observed baseline, not concurrent allocation evidence.
The shared exclusive GPU audio pressure lease was deliberately
retained, and second native worker still refuses while first holds
it. Other workloads caused large free-memory fluctuations; admission
still uses original conservative thresholds (3500/5200 MiB).
No simultaneous CUDA pair, offloading, production install or full
effect matrix qualified. Next: design one coordinated ownership
boundary for both models with bounded VRAM admission, preserving
the external Sight/Sound/Soma pressure contract; validate actual
concurrency and fail-closed behavior before exposing any option.

Reproduce in a new directory on existing model storage:
    c++ -std=c++17 -O2 -Wall -Wextra -I "$base/ggml-headers/include" \
      tools/moshi-worker/quantize.cpp "$runtime/libggml-base.so.0" \
      -Wl,-rpath,"$runtime" -o "$out/quantize"
    python3 -B tests/verify-moshi-quantize.py "$out/quantize"
    "$out/quantize" ORIGINAL_STT NEW_STT_GGUF q4_0
    "$out/quantize" ORIGINAL_TTS NEW_TTS_GGUF q4_0-transformer
Use already verified original files; the native workers pin exact
derived hashes from this qualified build, not arbitrary conversion
outputs. Test commands:
    python3 -B tests/verify-moshi-resident.py TTS RELEASE MODELS WAV_OUTPUT_DIR DERIVED_TTS
    python3 -B tests/verify-moshi-tts-content.py STT RELEASE MODELS WAV_OUTPUT_DIR
    python3 -B tests/measure-moshi-cuda-residency.py STT TTS RELEASE MODELS WAV EMPTY_EVIDENCE_DIR DERIVED_STT DERIVED_TTS

Evidence: quant-stt.29SmB6/cuda.log, mixed-q4.log,
both-quant.log (rejected all-matrix TTS memory measurement),
final-stt.yWp4cV/q4-tts-content.log (content failure),
tts-selective.WRnJ2m/{q4.log,content.log,content-cpu.log,residency.log},
selective-cuda.QPWIdv/ per-PID CSVs and default-tts.3Plkw3/tts.log.
No additional downloads, production install, restart or push.

## Coordinated simultaneous CUDA residency

Standalone qualification of the exact Q4 STT and transformer-only Q4
TTS derivatives from the preceding section. No OBS/reader selection
or general production supervisor added. The shared GPU admission
header and existing Sight/Sound/Soma lock names remain unchanged.

A trusted same-user test supervisor acquires the canonical exclusive
audio pressure lease, starts exactly two bounded native children
(TTS first, then STT), and passes the same open file description to
both. Each child independently acquires/releases the normal cold-init
lease. The explicit --pair-pressure-fd option is valid only with the
pinned Q4 candidate on CUDA. The native helper validates the private
runtime directory, owner/mode/link count, named inode and exclusive
lock state, rejects free/shared-only and independently opened busy
descriptors, and retains the inherited FD with CLOEXEC until exit.
No LOCK_UN while children live. A probe is not an authentication
mechanism against a malicious same-user launcher; this is a trusted
local qualification contract, not a service/security boundary.
Dropping the supervisor's descriptor or ending one member does not
release the shared reservation. Ordinary workers and pressure
observers remain excluded while either member holds it.

Conservative measured-host qualification gates: 5500 MiB initial
free, 5400 MiB TTS child load, 2300 MiB STT child load; periodic
NVIDIA memory polling terminates owned children below 768 MiB.
The last is a sampled abort threshold, not guaranteed VRAM reservation
or protection against asynchronous external allocators. Default
unpaired admission thresholds, checksums and CPU modes unchanged.
No changes to other GPU workloads. The actual test uses the normal
runtime lock domain; only model-free fixture tests use a private
temporary domain.

RED: missing helper and then unheld descriptor acceptance.
GREEN: model-free inherited lock lifetime, invalid descriptors,
free/shared-only and distinct busy descriptor refusal, canonical
cross-process admission regression. First real concurrent run:
both children CUDA resident, three streamed TTS requests alongside
paced 5.04 s STT input, A/B/A identical PCM, 11 partial changes each,
one STT word error, external ordinary worker refused, survivor
held lease and final exit released it. Combined sampled peak 4276 MiB,
minimum remaining free 1503 MiB. Final tightened helper rerun:

| Round | TTS first PCM s | TTS generation s | TTS audio s | STT first partial s | STT elapsed s |
| --- | ---: | ---: | ---: | ---: | ---: |
| A | 0.547 | 6.099 | 5.120 | 0.952 | 5.780 |
| B | 0.391 | 2.611 | 2.080 | 0.958 | 5.107 |
| A | 0.381 | 5.989 | 5.120 | 0.930 | 5.731 |

Final baseline 5832 MiB free, both ready 1829 MiB free, sampled
minimum 1325 MiB, peak combined 4276 MiB, no monitor faults.
Fourth TTS streaming request cancelled after first PCM; STT
remained alive and recognized the fixture in 5.104 s, 11 partials.
Survivor retained lock; last exit released it and 5797 MiB free
observed. No true microphone or OBS playback. TTS production
throughput is slower than real time under tested contention despite
quick first PCM; uninterrupted playback, adaptive prebuffer,
prolonged/multi-source stress and conversational turn-taking are
not qualified. No echo cancellation or PersonaPlex architecture
claim. Default original BF16 STT and TTS native A/B/A tests passed
against final binaries, including model corruption/admission/discard
and TTS invalid request cases. Full Sound effect matrix not run.

Reproduce using separately built qualified workers and a fresh
empty evidence directory:
    python3 -B tests/verify-moshi-cuda-pair.py STT TTS RELEASE MODELS WAV STT_Q4 TTS_Q4 EMPTY_EVIDENCE_DIR
Model-free tests:
    c++ -std=c++17 -O2 -I src tests/verify-moshi-pair-lease.cpp -o /tmp/moshi-pair-lease-test
    /tmp/moshi-pair-lease-test
    c++ -std=c++17 -O2 -I src/framework tests/verify-gpu-admission.cpp -o /tmp/moshi-gpu-admission-test
    /tmp/moshi-gpu-admission-test

Evidence on Windows storage: pair-qualified.0AqgNc/pair.log,
concurrent.DCmT7H/, pair-final.log, concurrent-final.2sgsm7/
(memory CSV and three WAV files), default-stt.log and
default-tts.r0YAoC/tts.log. Initial strengthened test edit had a
Python quoting typo and one missing C++ include path, corrected
before final build. No new model downloads, install, restart or
push. Next: design a production-owned coordinated local worker
lifecycle and test actual OBS STT/TTS coexistence, including
throughput/prebuffer, admission refusal, recovery and cancellation.

## Paired OBS STT and TTS

Supersedes the standalone-only limitation above. An explicit local
experimental route now exists in the actual Sound STT and TTS sources:

- STT: select Moshi / Kyutai (native CUDA, experimental), the qualified
  native executable, release library directory and original model root.
  Select the exact qualified stt-q4_0.gguf in **Paired Q4 STT weights**.
  Leaving it blank retains the ordinary original-model route.
- TTS: select Moshi, choose the local managed reader assets directory
  and enable **Paired Q4 CUDA recognition and speech (experimental)**.
  The reader runtime must already contain the updated qualified native
  executable, adjacent patched library, release runtime and Python
  adapter. Place or link the exact qualified TTS derivative at
  moshi/tts-q4-transformer.gguf inside those assets, alongside the
  existing original model tree. Enable **Stream speech as it generates**
  for incremental playback; otherwise retain whole-utterance playback.
  Blank assets cannot use the paired route or fall back to an external
  ordinary reader.

One in-process reservation owner permits exactly one listener role
and one speaker reader role. Sources sharing the same paired managed
reader root reuse the existing reader pool; another role claim is
refused. The role owners inherit the same canonical exclusive
open-file-description lock. Existing process owners retain
termination/reap responsibility; no extra service, port, model on
the audio thread, or modification of Sight/Soma lock files. Normal
managed reader SIGTERM unwinds its native request and reaps the child.
The lock remains held while active paired owners exist, even when
their model is idle or being recycled. Disable/destroy paired sources
to release admission. The inherited FD protects external admission
if a child briefly survives its owner; forced host/reader crash and
rapid replacement of orphaned children are not fully qualified.
The dedicated paired reader rejects unrelated engine requests. The
two exact quantized file digests are checked by native workers; the
original asset checks remain. No fallback or default model change.

Load order: the integrated test starts STT first, unlike the earlier
standalone test. Per-child paired minimum free VRAM gates are now
3900 MiB for TTS and 2300 MiB for STT. These are conservative
admission checks, not a fixed reservation of physical memory. The
standalone test's initial 5500 MiB and continuous external memory
monitor are not part of the OBS implementation. No guarantee against
uncoordinated external CUDA allocation. Concurrent cold starts can
fail closed on the existing nonblocking initialization lock; retry
after the other model loads. Existing unpaired 5200/3500 MiB
thresholds remain unchanged.

Paired playback starts after a bounded adaptive 2600–4000 ms PCM
prebuffer or a complete shorter response. The worker estimates
arrival rate from first PCM, excluding cold model loading, using
a 10-second planning horizon and one second of extra deficit margin.
Existing sample-clocked playback, two reusable bounded slots,
generation cancellation, and starvation failure remain intact.
Unpaired Moshi still uses 1200 ms; Zonos uses 400 ms. No invented
samples, time stretching, or guarantee of uninterrupted long speech.

Actual isolated combined STT/TTS libobs build and staged managed
reader, 2026-12-11, paced 5.04 s generated-speech fixture:
first 48 kHz fixed-buffer test and 44.1 kHz adaptive-buffer test
passed, followed by final scripted two-rate adaptive runs:

| Measurement | 48 kHz | 44.1 kHz |
| --- | ---: | ---: |
| STT cold readiness ms | 2408 | 2468 |
| TTS cold short utterance startup ms | 8867 | 8679 |
| Warm concurrent playback start ms | 3066 | 3080 |
| Partial updates | 12 | 13 |
| Captured playback frames (including cancelled utterance prefix) | 347488 | 319255 |
| Underruns | 0 | 0 |

The fox phrase produced a final transcript, with genuine overlapping
native synthesis and paced recognition. Audio remained non-silent
and finite; zero reported dropped STT samples. Stop cancelled an
audible third speech request, no subsequent stale audio, two
completed and zero failed. Removing TTS allowed STT to recognize
again; last role removal released the real pressure lock. Both
workers' sampled residency 2870 and 1406 MiB observed during the
initial 48 kHz test. No new measured simultaneous peak claimed
beyond preceding standalone test. The final test checks one
paired source per role; multi-source paired reader sharing, repeated
native recycling, rapid role switches and arbitrary long text are
separate acceptance cases. No live microphone, acoustic echo
cancellation, automatic dialogue routing or PersonaPlex claim.

RED: missing pair-session helper and missing prebuffer helper.
GREEN: pair slot sharing/exclusion/external contention/release;
six prebuffer policy cases; five Moshi policy tests including
dedicated reader refusal; four speech options and six retention
tests; STT config, caption history, preroll/capture, wake, SPSC
ring and RT queue/heap checks. Existing Zonos actual libobs
stream fault regression passed (wrong header, truncation,
underrun, receipt, recovery). Two final small fixes after the
paired walkthrough prevent external lease traffic on missing
paired assets and report missing selected Q4 STT file; rebuilt
combined module for default-route regression. Full effect matrix
and full original STT inference regression not repeated in this
slice.

Reproduce using existing explicit artifacts and new empty
scratch directory on Windows storage:
    bash tests/verify-moshi-pair-obs.sh MODULE DATA STT TTS RELEASE MODELS STT_Q4 TTS_Q4 PYTHON_ROOT WAV EMPTY_WORK_DIR

Evidence: pair-obs.m6KGPF/obs-pair.log, obs-pair-44100.log,
final.Eaoode/obs-48000.log and obs-44100.log, build-final2.log,
zonos-faults.log. This is an experimental integrated local route,
not a production package or installed OBS session. No download,
install, restart or push. Next: qualify actual long/multi-chunk
and recycle behavior, simultaneous source lifecycle faults,
conversation routing/echo policy and runtime packaging.

Final rebuilt module default original-weight WAV regression:
 /tmp/sound-moshi-obs.x1vo7R/obs.log, three completed, zero failed,
95968 captured first-utterance frames, 83413 nonzero, no invalid
samples, Stop cancellation and recovery passed.

## Paired OBS repeated turns and worker recycling

The optional extended 48 kHz fixture exercises an initial warm turn,
a concurrent spoken reply, Stop during audible output, three more
short speech requests on one native worker, then a two-chunk
197-byte reply crossing the native four-request recycling limit.
It repeatedly feeds the same paced generated-speech fixture to the
actual STT filter, waiting at most four additional seconds for each
final. This is repeated inference and interruption, not a natural
microphone conversation or an LLM dialogue.

Initial fixture aborted before recycle because it assumed every
recognition final must arrive before the end of the paced input.
After adding bounded final collection and transcript diagnostics,
the actual module reproduced a real speech failure: one 207360-frame
(8.64 s at 24 kHz) chunk completed, then the existing two-second
phrase-boundary timeout aborted the second chunk during native reload.
One failure and one underrun were reported; STT continued with correct
fox transcripts and zero dropped samples.

Fix: paired mode only gets a bounded 15-second phrase-boundary wait
to accommodate measured ~9 s cold startup plus up to four seconds of
PCM prebuffer. During this wait, the activity state reports generating,
then returns to speaking when sample-clocked playback resumes.
Ordinary Moshi and Zonos retain the two-second boundary wait. Mid-chunk
starvation, cancellation, no retry, no invented samples and existing
request limits remain unchanged. This does not hide or eliminate the
audible pause, and does not guarantee every possible long request.

RED: missing boundary budget policy and reproduced actual timeout.
GREEN: prebuffer policy including both boundary budgets; rebuilt
combined STT/TTS module and repeated actual 48 kHz extended fixture.
Three post-cancel short replies succeeded on native PID 1131264;
long reply completed across native replacement PID 1132354. Both
chunks delivered 207360 + 117120 = 324480 frames (13.52 s at 24 kHz),
with 7860 ms rebuffering at the linguistic boundary. Extended
long reply completed in 28336 ms including paced recognition loop.
Zero failed requests, underruns and dropped STT samples; correct
fox transcripts for sequences 2 through 8, and recognition after
speaker teardown. Last role released the canonical pressure lease.
The 48 kHz short baseline and Stop/recovery also passed in this
run. Not an acoustic echo, dialogue model, forced crash, STT 16-phrase
recycling, or extended 44.1 kHz qualification.

Run the same staged test with the existing 11 explicit input paths:
    SOUND_TEST_MOSHI_PAIR_STRESS=1 SOUND_TEST_MOSHI_PAIR_RATES=48000 SOUND_TEST_MOSHI_PAIR_TIMEOUT=200 \
      bash tests/verify-moshi-pair-obs.sh MODULE DATA STT TTS RELEASE MODELS STT_Q4 TTS_Q4 PYTHON_ROOT WAV EMPTY_WORK_DIR

Evidence on Windows storage: pair-obs.m6KGPF/stress-red.EDtIPE/
(first fixture), stress-diagnose.L9TITQ/ (actual boundary timeout),
stress-green.ZGVgEP/ (corrected actual module), each obs-48000.log;
boundary-red.log and stress-build.log. No installation or push.
Next: reduce the measured recycle pause by qualifying additional
resident utterance resets and removing redundant cold verification
work only if artifact identity and inference isolation are preserved.
Extended STT recycling and interruption specifically during boundary
wait remain separate qualification cases.

The existing Zonos libobs stream-fault regression also passed on the
rebuilt module (header, truncation, underrun, receipt, recovery); all
five Moshi policy tests and the prebuffer policy passed. Evidence:
pair-obs.m6KGPF/stress-zonos-faults.log.

## Extended paired TTS residency

The repeated-turn test above exposed an expensive model reload during
a multi-chunk reply. Retain the existing verified state reset and
qualify a bounded 16-request lifetime for the paired transformer-Q4
TTS worker only. Ordinary and standalone Q4 workers retain four
requests. The paired managed reader passes the explicit
--pair-extended flag; native accepts it only with the paired Q4
invocation. An older native executable refuses the flag, preventing
a silent cap mismatch. Update reader and native executable together.
No change to the 20-second reader idle eviction, native 30-second
idle timeout, 39-second per-request deadline, pressure/cold admission,
output bounds, reset or cancellation policy. Cold original and
derived artifact hashing remains unchanged; no identity-only
verification shortcut was introduced.

RED: previous real native binary completed four requests then closed
before the fifth; Python policy test failed at the four-request cap.
GREEN: all six Python policy cases, including paired cap/idle
retirement. Actual updated CUDA native binary completed 16 requests
in one PID (1141816), alternating two phrases and alternating WAV
and streamed PCM pairs. Each phrase was byte-identical across all
eight repetitions, different phrases distinct. 57.6 seconds total
generated audio. Per-request elapsed 1.73–1.83 s for 2.08 s audio,
3.97–4.05 s for 5.12 s audio (not concurrent with STT).
Post-request samples 1–15: GPU 2870 MiB each; RSS initially 837680 KiB,
stable 843196 KiB from request three onward. The 16th completed
successfully and process exited normally. These are sampled
post-request values, not peak or unbounded soak guarantees.
No default voice or original model change.

Actual extended 48 kHz libobs fixture repeated using the existing
verified STT/TTS module, updated Python reader and native TTS
worker. All six speech requests, Stop during audible playback,
recognition finals sequences 1–7 plus surviving listener after
speaker removal, final pressure release passed. The three short
post-cancel replies and both chunks of the 197-byte long reply used
the same native PID 1145871. The long reply produced the same
324480 frames (13.52 s), zero failures, underruns or dropped STT
samples. Boundary rebuffer fell from 7860 ms to 774 ms (separate
test runs), long fixture elapsed 28336 -> 21296 ms. A residual
subsecond buffering pause remains, not gap-free playback.
The 15-second paired boundary budget remains for eventual recycle.
The actual 16-request boundary in OBS, extended 44.1 kHz, longer
or more diverse speech, STT recycle, forced crash, cancellation
during boundary wait and dialogue/echo remain unqualified.

Reproduce:
    python3 -B tests/verify-moshi-resident-extended.py TTS RELEASE MODELS TTS_Q4 EMPTY_OUTPUT_DIR
Then run the preceding extended OBS command with the newly built
TTS executable. Artifacts and logs on Windows storage:
moshi-resident-extended.IeeDsr/{red.log,policy-red.log,build.log,
green.log,green/native.log,obs.WZrMzW/obs-48000.log}.
No production installation, downloads, restart or push.

Original BF16 native A/B/A, invalid request and admission regressions
also passed using the rebuilt worker (default.log).

## Paired OBS recognition recycling and interruption

Added an opt-in extended case to the existing isolated libobs probe,
using the unchanged combined STT/TTS module from the previous
qualification and the updated 16-request paired TTS native worker.
After the ordinary concurrent playback/Stop baseline, feed 17 paced
short recordings (2 s speech plus 2 s silence) and require a new
monotonic final for every phrase, zero dropped samples, and continuous
exclusive pressure ownership. Inspect only the isolated test process's
own children to confirm native STT PID changes. The first baseline
phrase counts toward the existing 16-reset limit.

Actual 48 kHz run: baseline final plus 15 additional phrases on
PID 1161871; additional rounds 16–17 (final sequences 17–18) on
replacement PID 1163701. All 17 additional finals passed content
checks ("hello" and "lab"). First additional phrase rendered
"Latent" as "Layton"; remaining 16 recognized the expected
"hello from live latent lab." No dropped samples. The paired reader
retained its pressure reservation while its native TTS model idled
out; this particular automatic STT recycle was not performed during
active synthesis.

Then request a new 103-byte TTS reply and wait until audible audio
is captured. Feed the first three seconds of the fox recording,
require a new partial without a final, disable STT, verify both
typed transcript views and the caption target are invalidated, and
verify the speaker retains the pressure lease. Re-enable recognition:
actual CUDA initialization 2527 ms, a different native STT PID and
a fresh final with no dropped samples. The independent speaker
completed the full 207360-frame reply (8.64 s at 24 kHz), without
underruns. Removing the speaker left recognition functional; final
teardown released admission. All three speech requests completed;
the initial explicitly stopped request was cancelled, not failed.
This is lifecycle interruption, not automatic voice barge-in or
acoustic echo cancellation.

Model-free STT configuration/caption/preroll/capture/wake, SPSC,
RT queue/heap, pair session and six reader policy tests passed.
No production behavior changed; this slice adds repeatable coverage.
Evidence: stt-recycle-obs.tMoFap/obs-48000.log and regressions/
on Windows storage. Actual isolated test exit 0, elapsed 122.69 s.
Run with one extended case at a time:
    SOUND_TEST_MOSHI_STT_RECYCLE_WAV=SHORT_24K_WAV \
      SOUND_TEST_MOSHI_PAIR_RATES=48000 SOUND_TEST_MOSHI_PAIR_TIMEOUT=220 \
      bash tests/verify-moshi-pair-obs.sh MODULE DATA STT TTS RELEASE MODELS STT_Q4 TTS_Q4 PYTHON_ROOT FOX_WAV EMPTY_WORK_DIR
The short fixture must be the qualified "Hello from Live Latent Lab."
recording; the fox fixture remains the baseline/interruption input.
Extended 44.1 kHz, automatic STT recycling during active TTS,
actual 16-request TTS recycle in OBS, acoustic input and dialogue
routing remain separate qualifications. No install, push or download.

## Optional recognition-triggered speech interruption

Added opt-in interruption for a local TTS source in Text from another
plugin mode, using the existing stable STT parent/filter UUID picker,
v2 partial transcript polling, current generation cancellation and
ticket retirement. Default off; direct final-only STT relay unchanged.
See docs/sound-signal-interop-v1.md for configuration and semantics.
Soma already uses local speech tickets; no Soma changes or automatic
LLM input were made in this slice. Headphones/isolated microphone
required for sensible use; acoustic/virtual echo is not detected.

RED: model-free policy test failed to compile before the helper
existed. GREEN: attachment/old partial baseline, repeated revisions,
new sequence, disconnect/reconnect, discarded partial, rollback and
explicit reset cases. Actual rebuilt combined STT/TTS module passed
isolated 48 kHz paired Moshi baseline followed by the new case:
configure plugin input, enable interruption and bind the actual STT
filter, enqueue a long local ticket and a second queued ticket,
wait for audible playback, feed the first three seconds of the fox
fixture, require both tickets cancelled before a new final, finish
recognition and verify no automatic speech, then explicitly enqueue
a fresh reply and require audio_submitted. Exactly one interruption,
zero failed requests, underruns and dropped STT samples; surviving
listener and final pressure release passed. Exit 0, 65.36 s.
The tested input is paced generated speech, not a live microphone.
No claim about end-to-end natural barge-in latency, acoustic echo,
LLM request cancellation or full duplex. Extended 44.1 kHz not run.

Actual libobs properties test passed default-off and local/cloud
visibility, including existing modes. Existing Zonos stream fault
test (header, truncation, underrun, receipt, recovery), six Moshi
policy cases and barge policy passed.
Reproduce with the existing 11 explicit inputs:
    SOUND_TEST_MOSHI_BARGE=1 SOUND_TEST_MOSHI_PAIR_RATES=48000 SOUND_TEST_MOSHI_PAIR_TIMEOUT=160 \
      bash tests/verify-moshi-pair-obs.sh MODULE DATA STT TTS RELEASE MODELS STT_Q4 TTS_Q4 PYTHON_ROOT FOX_WAV EMPTY_WORK_DIR
Only one extended case per run. Evidence on Windows storage:
moshi-barge.wVXUZs/{red.log,build.log,obs.BBz03j/obs-48000.log,
ux.log,zonos.log}. No installation, download, restart or push.
Next: explicit hands-free conversation routing in Soma with final-only
input admission, generation ownership and stale LLM reply suppression;
then separately qualify echo policy and actual local dialogue.
