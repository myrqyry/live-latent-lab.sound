# Local experimental spectral TTS

The unified `lll.sound TTS` source has a new "Vintage spectral voice
(local, experimental)" backend. Its operator-configured, same-user
worker invokes the local voice-synth-lab Rust text-voice executable.
No original voice bank, dictionary, DLL or generated audio is bundled.
No cloud request or automatic engine substitution is performed.
Use only assets you are authorized to use.

## Local-only managed runtime candidate

The local Linux build can supply both renderers and the dedicated
service launcher, using the packaged CPython interpreter. This is
**not cleared for public distribution**: the voice-synth-lab source
checkout lacks an explicit redistribution license. The optional
builder setting is disabled by default and rejected in CI.

Configure a Sound TTS build with the existing
`SOUND_READER_RUNTIME_DIR` and `SOUND_SPECTRAL_LOCAL_SOURCE` pointing
at the local voice-synth-lab checkout at
cc3224b18dac8293566f98ef8eee123ecb464a93. CMake rejects tracked changes
and other revisions, builds the two examples offline with the locked
Cargo dependency graph, and installs only the executables, launcher,
worker and local-only marker. No renderer source, bank, dictionary,
audio or third-party historical implementation is copied into the
package. The qualified Linux x86_64 renderer pair adds about 1.3 MiB.

For the TTS spectral backend or Vocal Synth, choose the parent folder
as **Local model directory** with these user-supplied files:

    spectral/bank.plgfmt
    spectral/cmudict.rep
    spectral/gotrax.plgfmt  (optional alternate voice)

Use only authorized assets. Both source types sharing the same
canonical model root retain one dedicated worker. A root or backend
change retires the previous route; last-reference destruction reaps
the service. Nonempty managed paths never fall back to the legacy
service. Blank paths retain the original explicit external mode.
The renderer subprocesses still have the existing bounded timeout;
abrupt host-death and nested child cleanup are not qualified.

Staged local acceptance used both real renderers and isolated HOME,
without external service startup. Speech completed four utterances;
the Vocal Synth score and lyrics/melisma paths completed three
plays. Both sources shared the same PID when configured at the same
root. Cancellation during playout, recovery, explicit Stop, and final
service reaping passed. The existing four renderer tests (including
the optional alternate bank) passed. This is functional qualification,
not a subjective fidelity or public licensing claim.

## Legacy private worker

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
is not overwritten. In legacy external mode no service is automatically installed or started.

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

## Dedicated Vocal Synth source

Build the pitched-score release example in the same voice-synth-lab
workspace and add the optional worker argument:

```sh
--pitched-renderer /path/to/voice-synth-lab/target/release/examples/pitched-score
```

The same tts build registers `lll.sound Vocal Synth`
(`lll.sound.vocal_synth_source`). It shares the worker and sample-clocked
playout with TTS but does not expose cloud engines, speech relay,
model leases, or automatic speech chunk splitting.

- Phoneme score: paste a .vscore's contents, e.g.
  `AA:250:196 REST:100 IY:250:220`. Glides use
  `AA:400:130.81:261.63`.
- Lyrics and syllable melody: enter lyrics and one group of Hz:ms
  pairs per syllable. For Daisy!, enter
  `196:250+220:200+246.94:300 261.63:400`.
  Plus joins notes on the same syllable. Speaking speed changes
  consonant timing, not note lengths; optional schwa approximation
  is explicit. Punctuation rests add to the melody duration.
- Play score / Stop are explicit source actions (play, stop).
  Changing the active score cancels obsolete playout. Source
  activation is required. No automatic playback on creation.

The worker validates input, obtains a resolved score through the
existing text planner for lyrics mode, then invokes the same pitched
renderer used by the standalone Qt instrument. No proprietary assets
are shipped. A missing pitched renderer rejects vocal requests
without affecting speech. The source is a bounded (30 s) rendered
score player, not a real-time MIDI instrument or embedded piano roll.

### Vocal qualification (2026-12-03)

Real isolated libobs 32.0.1 registry matched both TTS and Vocal Synth.
Private Dandy fixture: explicit score 28800 frames (0.600 s);
Daisy melisma 62880 frames (1.310 s). Three completed vocal plays,
zero bad samples; edit cancellation, recovery and explicit Stop
verified. Existing spectral speech path requalified: four completed,
zero failures, speed, approximation and cancel/recovery all pass.
Worker tests cover invalid notes, invalid mode and mismatched melody.

```sh
tests/verify-spectral-tts-obs.sh /path/to/module.so /path/to/text-voice   /path/to/private/bank.plgfmt /path/to/cmudict.rep spectral_vocal /path/to/pitched-score
```

No combined plugin installation performed (OBS was running).
No live MIDI, embedded timeline editor or subjective historical
fidelity claim. The standalone instrument remains the visual editor.

### Installed private service and combined qualification

2026-12-03: The local Linux user service lll-sound-spectral.service
was installed and enabled, with an owner-only runtime directory and
socket (0700/0600). Worker scripts are pinned to cbff9c1 in a private
local runtime directory; the unit explicitly references the existing
local Rust renderers, bank and dictionary. No proprietary data or
machine-specific service configuration is tracked. Other TTS services
were left running. The worker is active, health check passed, and
real socket responses contain 90480 speech and 62880 vocal frames.

The combined candidate copied from the DAC44 qualification build has
SHA256 406272db5bb3ca03f8c46bbf225b77c225af935fc9a6af257f6c6208aa95d5bd.
Its real libobs registry matched all 13 types for
stem_live;yamnet;tts;stt;diffusion;ddsp;rvc;codec_dac;fargan;codec_dac44.
Against the installed service, both spectral and vocal probes passed
(4 completed speech, 3 completed vocal, zero invalid samples,
cancel/recovery passed). This qualifies spectral integration and
registry preservation, not every other effect's full runtime.
Logs: /tmp/sound-vocal-combined.log and
/tmp/sound-vocal-combined.Icty4i/. The candidate was not installed:
OBS remained active. The existing installed module was unchanged.

### Multiple private voice banks

The worker accepts an optional `--gotrax-bank /path/to/Gotrax_1065.plgfmt`
alongside the existing `--bank` default (typically Dandy_1065). Both
TTS and Vocal Synth now expose the default and optional Gotrax voice.
Only configured bank IDs are accepted; no request-controlled file paths,
automatic fallback or bundled banks. Existing default voice settings
are unchanged. Selecting a different vocal bank invalidates old audio.
The optional entry remains visible even when the worker lacks its bank;
selecting it then explicitly fails rather than silently using Dandy.

Requires Voice Synth Lab renderer 8ae8b3a or later for the tested
Gotrax path. Long source regions and cumulative work are separately
bounded; output duration remains limited to 30 seconds. Both voices
passed real libobs speech (4 plays, 0 failures) and vocal (3 plays)
with cancellation/recovery, nonzero PCM and zero invalid samples.
Worker tests also compare distinct WAVs for the same request and exact
default recovery. No perceptual/historical fidelity claim.

For Gotrax use the optional seventh/eighth script arguments:
`spectral_vocal /path/to/pitched-score gotrax /path/to/Gotrax_1065.plgfmt`
(or `spectral` with a placeholder sixth argument). The combined
module must still be built and installed with OBS closed.

### Combined multi-voice qualification (2026-12-03)

Rebuilt the full Linux module from clean 7bbd706, with all previously
enabled effects and Scylla dock enabled. SHA256:
a47c6c7ce8a27a4c79bf0aba9ffa721f4cb729acf25fcb355d4e1ddd5ed4a806.
Exact copied candidate matched all 13 registered source/filter types.
Real libobs probes against the installed two-bank worker: Dandy and
Gotrax each completed four speech plays and three vocal plays, zero
invalid samples, cancellation and recovery passed. All five combined
build CTest cases passed (FARGAN core/OBS and DAC44 clock/live edits/OBS).
The Scylla dock was compiled into this candidate; its full interactive
regression suite was not rerun during this spectral qualification.

Private service uses a reversible systemd drop-in (20-gotrax.conf)
and pinned worker scripts from 0606f3d. Both banks verified over the
actual owner-only socket; service active and enabled. Prior service
configuration retained. Qualified binary and logs preserved locally
under ~/.cache/lll-sound-qualified/7bbd706-a47c6c7/.
OBS remained open; installed module was not replaced. Check for newer
parallel changes before installing any candidate.

### In-place bank switching regression

The combined a47c6c7 binary also passed the real libobs
`spectral_vocal_switch` probe against the installed two-bank service.
A single Vocal Synth source produced distinct captured audio for
Dandy and Gotrax, returned to the exact original captured sample
fingerprint when switching back, canceled an active three-second
note on a bank-only settings change, and recovered the previous
Gotrax output. Unknown voice IDs were rejected before queuing.
Log: ~/.cache/lll-sound-qualified/7bbd706-a47c6c7/voice-switch.log.
No production binary changes were required. The legacy combined
receipt installer does not cover this expanded effect set; use the
documented local atomic replacement workflow after OBS closes,
with a verified backup and exact candidate checksum.
