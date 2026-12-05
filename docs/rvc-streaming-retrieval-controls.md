# Live retrieval strength and unvoiced protection

2026-12-05. Follow-up to the [native IVF-Flat retrieval helper](rvc-streaming-retrieval.md).
The experimental retrieval build now accepts live settings. No new model
files, additional neural sessions, callback locks or wire audio geometry.
The standard RMVPE worker remains the standard build. The existing
retrieval package format and fixed default 50% blend remain compatible.

## OBS controls

Use the updated retrieval helper built with
`tests/build-rvc-retrieval-worker.sh` and a matching verified retrieval
package. Enable **Enable live retrieval controls (requires compatible
helper)** in the existing experimental streaming RVC filter.
This explicit mode selection restarts the helper once. Keep it disabled
for older or ordinary helpers. The two sliders only take effect with
the mode enabled. Changing either slider thereafter does not change
the model revision or reload the worker; the latest pair is applied
before the next worker-side conversion block. Zero strength bypasses
the CPU index search while neural conversion continues (the index
remains resident). The current wet queue still has its normal latency.

- **Retrieval strength**: 0–100%, default 50%.
- **Unvoiced feature protection**: 0–100%, default 0%, preserving the
  previous behavior. Protection interpolates retrieved features back
  toward the original ContentVec features for each unvoiced 10 ms
  pitch frame, after 20 ms features have been expanded to the 100 Hz
  encoder grid. Voiced frames are unchanged by protection. At 100%,
  unvoiced features are exactly original. This is not a separate
  consonant classifier, unvoiced PCM bypass, or proven perceptual
  quality improvement.

The slider pair is quantized to integer percentages and published
as one atomic value. Nonfinite settings revert to defaults and
out-of-range settings clamp. The worker coalesces changes and sends
them only when the desired packed value changes. Warm-up applies
current settings before inference and recovery starts a new generation
with the latest settings. Reset clears neural streaming history but
retains the settings. No callback reads, allocations or model I/O added.

## Versioned control message

RVS1 retains the 20-byte request, 16-byte reply, existing convert/reset
commands, and exact 2400/6000 sample geometry. New explicit command
`retrieval_controls_v1=3`: frames=0, semitones field repurposed for
`strength_percent * 101 + protection_percent` (0–10200).
No PCM follows. Sequence validation is identical to existing commands.
Success reply echoes sequence with status=0, frames=0. Only a retrieval
build handles this command; ordinary helpers reject it with exit 4.
Older helpers also reject the new command, so do not enable the mode
with them. Disabled mode sends only the existing messages.

New source proc `sound_rvc_streaming_retrieval_v1` exposes enabled,
desired and applied packed values and worker_generation. Applied is
-1 while disabled/not ready; a value indicates acknowledged settings,
not an assertion that all already queued wet samples use them.
Generation increments on successful activation. No change to the
existing source status/recovery proc contracts.

## Verification

RED missing controls header. GREEN all 10,201 settings combinations
round-trip, invalid geometry/range and sequence rejected, slider
quantization/clamp/default checks, full/partial/zero protection and
voiced feature identity tests. Standard worker build wrapper now runs
the control unit; geometry, voice manifest and 32/40/48 kHz regressions
passed. Separate actual experimental OBS module build passed.

Actual libobs deterministic protocol fixture at both 44100 and 48000:
initial 50/0 settings, change to 80/100 then 0/0 while wet audio is
streaming. Distinct fixture wet markers confirm applied settings reach
the worker and affect output after queued audio drains. All three
acknowledgements correct, generation 1/1, exact 450 ms dry marker
alignment (19845/21600 samples), zero retries and all queue counters
zero. 1500 instrumented callbacks per run, p99 10.509/9.658 us, zero
observed allocations/frees/locks/waits or >10 ms callbacks.

Actual Miku neural CUDA/FCPE retrieval worker, 48000 host: same live
transitions and ack values, stable generation 1/1, nonempty mono wet
audio in all three phases including zero-strength search bypass.
Exact 21600-sample dry delay, zero retries and queue faults, 1500
callbacks p99 9.737 us, max 12.443 us, zero observed alloc/free/lock/wait
or >10 ms callbacks. No human audition or exact waveform equality
claim. The deterministic marker test proves transport behavior; actual
neural test verifies accepted controls and continued conversion,
not improved target voice similarity.

Evidence: /tmp/rvc-controls-build/{red,config,build,fixture-44100,
fixture-48000,real-48000,standard-build-final}.log. Build directory
/tmp/sound-rvc-controls-obs-build. Existing local model assets reused.
No installation, model redistribution, full Sound suite, real neural
voice swap, or subjective perceptual quality claim in this pass.

### Additional native checks

Actual private-socket tests (`tests/verify-rvc-retrieval-control-wire.py`)
passed on the CUDA retrieval helper: acknowledged both extreme setting
pairs, reset and further valid settings; invalid packed value (10201)
and nonzero control frame count rejected with exit 4. Ordinary standard
CUDA helper also rejected a well-formed control command with exit 4.
Existing ONNX ScatterND warning remains; no claim that it is fixed.

Actual Soothsayer neural CUDA/FCPE retrieval worker at 44100 host
passed the same live setting sequence: generation 1/1, nonempty mono
wet output in all phases, exact 19845-sample dry delay, zero retries
and queue faults. 1500 callbacks p99 9.117 us, max 26.168 us, zero
observed allocation/free/lock/wait or >10 ms callback. Across both
fixture and both neural trials: 6000 instrumented callbacks.
Evidence /tmp/rvc-controls-build/{wire,real-44100}.log.
The existing OBS qualification wrapper now includes both deterministic
control fixtures; full wrapper not rerun in this pass. Real native
Mabel live-control trial, mixed Sight trial with changing settings,
endurance and subjective quality remain open.

## OBS preparation follow-up

See [Prepare a local voice inside OBS](rvc-streaming-import-obs.md) for the integrated offline preparation job, optional index pairing and explicit activation. Earlier evidence above remains historical.
