# Native codec.cpp speech backend (Linux)

The existing lll.sound TTS source offers **Soprano (native GGUF / codec.cpp)**.
It uses the existing owner-only reader socket, model leases, speech queue,
clocked playback, settings-generation cancellation and STT/plugin signal
relay. No cloud fallback and no additional source type. Seed, temperature
and top-p are exposed. Soprano has no selectable named voices; the source's
default is mapped to an omitted upstream voice parameter. Use normalized
English text. The source splits input into at most 160 UTF-8 bytes; this
is chunked whole-utterance synthesis, not incremental token-to-OBS streaming.

The reader launches and owns one resident native v0.1.0 tts-server child.
No independently started codec server is required. Its private GGML runtime
does not link into OBS or the Python reader. The child listens only on
127.0.0.1 with a per-process random authentication key. Its environment
uses the matching release's lib directory, and native logs are drained
without retaining speech text. Linux parent-death signaling stops an orphan
child even on reader termination. Models load on first request, share the
existing active-source lease/retention policy, and unload with the child.
A failed runtime is removed; a later request can recreate it. The source
cancels obsolete playback, not an already-running native inference instantly.

## Configuration

Use the pinned local CPU or Vulkan release and the Soprano model pair
described in [the qualification receipt](codec-cpp-qualification.md).
Append these options to the existing reader invocation (keep its other
backend arguments):

    root="$HOME/loam/.cache/codec-cpp-v010-qualification"
    device=vulkan
    --codec-cpp-server "$root/$device/codec-v0.1.0-bin-linux-x64-$device/bin/tts-server" \
    --codec-cpp-backbone "$root/models/Soprano-1.1-80M.Q8_0.gguf" \
    --codec-cpp-model "$root/models/codec-Q8_0.gguf" \
    --codec-cpp-device "$device"

The four option lines are arguments, not a standalone shell command.
Use device=cpu with the matching CPU release. Deploy native_codec_cpp.py
alongside tts_worker.py. The reader accepts the configuration only in
reader mode, with all three paths supplied; incomplete configuration or
missing runtime/model fails rather than falling back. Vulkan readiness
requires actual Vulkan backbone-device selection in native startup output;
individual operations may still execute on CPU. CPU/Vulkan is currently
selected for the shared reader, not individually per OBS source. The
existing reader setup remains necessary; this change does not install or
restart it. Runtime and model licenses are distinct; weights/binaries are
not committed.

The native API streams WAV with sentinel size fields. The adapter requires
a complete bounded HTTP response (chunked framing or exact content length),
checks the known streaming header, canonicalizes a valid mono 24 kHz PCM16
WAV and rejects silence, malformed/truncated data and excess output.
It does not expose the child listener or auth key to OBS clients.

## Verification (2026-11-29)

Existing qualified release: actual local 118 MB Soprano Q8 pair, Ryzen 7
7700 / RTX 2070 SUPER. In the previous resident-server sample, five warm
requests yielded 0.187797 s CPU and 0.091011 s Vulkan median for 2.304 s
of generated speech. These are synthesis times, not playback times, quality
comparisons, or cold startup guarantees. See the separate qualification
receipt for independently recorded runs and DAC roundtrip experiments.

Run real model worker tests and OBS integration using the existing TTS
candidate build (no installed service changes):

    cmake -S . -B /tmp/sound-codec-interop-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSOUND_EXPERIMENTAL=ON -DSOUND_EFFECTS=tts
    cmake --build /tmp/sound-codec-interop-build -j2
    python3 tests/verify-codec-cpp-worker.py "$root" cpu
    python3 tests/verify-codec-cpp-worker.py "$root" vulkan
    tests/verify-codec-cpp-obs.sh /tmp/sound-codec-interop-build/live-latent-lab-sound.so "$root" cpu
    tests/verify-codec-cpp-obs.sh /tmp/sound-codec-interop-build/live-latent-lab-sound.so "$root" vulkan

Real CPU and Vulkan worker tests passed: fixed seed repeat, distinct text,
same resident process, option/voice validation, corrupt WAV rejection,
crash failure then real recovery, lease release and child eviction.
Actual libobs TTS source tests passed for both devices: UI selection,
speech audio capture with finite samples and monotonic timestamps, three
completed utterances, setting change, cancellation and re-enable recovery.
Existing option, retention and UTF-8 text tests pass. Test build is TTS-only;
combined-runtime contention, full suite, subjective speech quality,
Windows/macOS and other codec.cpp model families are not qualified.
No installation, service restart or push.
