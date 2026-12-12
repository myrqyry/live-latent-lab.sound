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
