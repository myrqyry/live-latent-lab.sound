---
name: sound-signal-and-worker-automation
description: Use for LLL Sound STT/TTS or audio inference event/snapshot publication, native speak/stop actions, queue backpressure and cancellation. Not for deterministic DSP graph effects or arbitrary external speech service activation.
---

# Sound signal and worker automation

1. Read docs/sound-signal-interop-v1.md and docs/real-time-audio.md. Keep the existing in-process versioned typed pull contract and stable parent/filter UUID channel identity. Reuse src/interop/sound_signal_client.hpp and existing provider/worker machinery. No new network port, mandatory receiver or duplicated model instance.
2. Separate current final transcription from interim text, caller deduplication, output admission and audible speech completion. Follow current local speak/stop action contract in src/tts-source.cpp. Cloud speech is a separately explicit permission; discovery or local TTS destination selection does not authorize external microphone text processing. Preserve backend/voice/input generation invalidation and disable/deactivate stop behavior.
3. Keep audio-thread queues bounded, allocation/overflow checked and producer/consumer ownership correct. Inspect src/framework/ring-buffer.hpp and src/framework/live-stem-pipeline.hpp. No blocking worker call, synchronous model load or unbounded copy in audio callback. Drop/backpressure policies must be explicit and tested; preserve stop and teardown paths.
4. Test queue geometry/overflow with tests/verify-ring-buffer.cpp and tests/verify-rt-queues.cpp; verify real provider signals with tests/verify-sound-signals-obs.cpp and native speak/stop with tests/verify-tts-actions.sh and tests/verify-tts-obs.cpp. Use actual built module, data and available local model fixtures per docs/sound-signal-interop-v1.md. Distinguish real produced audio, accepted enqueue, unavailable backend and skipped inference. No unrequested model downloads, cloud fallback or production install.

Done: the actual intended local speech or signal path, cancellation, sequence identity, bounded queues and provider absence are verified; a passing queue test alone is not proof of audible output.

For provenance and designed behavioral cases see SOURCES.md and EVALS.md.
