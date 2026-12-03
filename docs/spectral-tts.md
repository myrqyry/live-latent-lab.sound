# Local experimental spectral TTS

The unified `lll.sound TTS` source has a new "Vintage spectral voice
(local, experimental)" backend. Its operator-configured, same-user
worker invokes the local voice-synth-lab Rust text-voice executable.
No original voice bank, dictionary, DLL or generated audio is bundled.
No cloud request or automatic engine substitution is performed.
Use only assets you are authorized to use.

## Private worker

Build the text-voice release example in voice-synth-lab, then start
the worker with explicit local paths:

```sh
install -d -m 700 "$XDG_RUNTIME_DIR/lll-sound-spectral"
python3 tools/spectral_tts_worker.py \
  --renderer /path/to/voice-synth-lab/target/release/examples/text-voice \
  --bank /path/to/private/spectral-bank.plgfmt \
  --dictionary /path/to/private/cmudict.rep \
  --socket "$XDG_RUNTIME_DIR/lll-sound-spectral/speech.sock"
```

Use a Sound build including the tts effect. Select the spectral backend
and configured private voice bank. Pitch ratio and speaking speed
are independently adjustable from 0.5 to 2.0. Missing schwa approximation
is explicit and off by default. Unknown words and unsupported records
fail rather than silently falling back. The source uses existing
clocked off-thread audio transport, source actions and local-only
text routing; the dedicated worker has no model-retention lease.
Requests are split into at most 96 UTF-8 bytes by the native source,
subject to the renderer's stricter expanded phoneme and duration
bounds. Each request launches a bounded 15-second local subprocess
without shell, validates its 48 kHz mono PCM16 WAV, and deletes the
temporary output. Stopping OBS playout cancels the request on the
source side; a running renderer can still finish within its timeout.
The socket directory must be owner-only, and an existing socket
is not overwritten. No service is automatically installed or started.

## Qualification (2026-12-03)

Isolated Linux TTS-only module built against local libobs 32.0.1.
Actual Dandy_1065 private bank, local dictionary and renderer tested.
The real OBS source picker, pitch/speed and explicit approximation
controls pass. First capture 90,480 frames, 67,927 nonzero samples,
1.880 s clock span, zero nonfinite/timestamp errors. Four completed
utterances, zero failures, cancellation during playout and recovery
verified. Worker options and strict unknown/missing-vowel rejection
also tested. Run:

```sh
tests/verify-spectral-tts-obs.sh /path/to/module.so \
  /path/to/text-voice /path/to/private/bank.plgfmt /path/to/cmudict.rep
```

The independent spectral voice lab also supports pitched phoneme
scores, dictionary syllable melodies and melisma. A separate vocal
instrument source/dock should share that renderer and clocked
transport; it is not implemented in Sound yet. This is experimental
speech generation, not verified Chipspeech parity or a real-time
MIDI instrument. No full combined plugin install was performed:
the existing OBS instance was running. Existing TTS services and
installed module were left untouched.
