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
