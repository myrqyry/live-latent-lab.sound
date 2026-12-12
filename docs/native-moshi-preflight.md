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
