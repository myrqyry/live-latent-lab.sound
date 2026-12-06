# Zonos3 Mini local speech (Linux)

Select **Zonos3 Mini (local GGUF / llama.cpp CUDA)** in the existing Sound TTS
source. No additional source, dock, service, or build variant is needed.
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
splits text into at most 160 UTF-8 bytes per request and collects a bounded
whole WAV; this is not incremental streaming playout. Cancellation retires
stale audio, not necessarily in-flight inference immediately.

## Runtime and assets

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
not an external speech provider. The existing reader socket stays unchanged.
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
