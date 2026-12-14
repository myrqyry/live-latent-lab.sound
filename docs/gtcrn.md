# GTCRN speech enhancement (experimental)

An optional native CPU OBS audio filter for a speech microphone or recording.
It uses the streaming Sherpa-ONNX 2.0.4 GTCRN denoiser with one CPU inference
thread, 16 kHz internal mono speech, and a 44.1 or 48 kHz mono/stereo OBS host.
By default the wet signal is mono; stereo dry is preserved. Enable
**Independent stereo (two models)** to denoise left and right separately.
Each channel has its own recurrent inference state and resamplers, while
paired wet frames share one transport cursor and failure epoch. This
mode uses approximately twice the inference work and is available only
on a stereo host. Both models must pass the existing combined warm
admission budget. A mode change recreates the engines and invalidates
old wet audio; delayed dry continues until fresh wet audio is ready. The existing fixed-delay
worker pipeline keeps resampling, neural inference and allocation off the
audio callback. It establishes 120 ms of buffered dry delay once ready;
the wet signal has a small additional FIR resampling phase offset. Use the
wet/dry slider to control enhancement. Failed model loading starts in dry
bypass; a failure after readiness preserves delayed dry. Retry explicitly
or select the correct model. Disabling releases the model and invalidates
old wet audio. Re-enabling reinitializes it. No network or cloud fallback.

## Build and configure

Add `gtcrn` to the explicit Linux experimental `SOUND_EFFECTS` list.
Use the pinned renamed Sherpa 2.0.4 runtime from [Zipformer](zipformer-stt.md)
via `SOUND_ZIPFORMER_RUNTIME_DIR`. GTCRN requires the exact qualified
renamed Sherpa and ORT libraries; the old 1.12.40 pair is not compatible.
Install the runtime and module together, with OBS closed.

The supported model is the 535638-byte `gtcrn.onnx` from the official
[Sherpa GTCRN WASM package](https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4/sherpa-onnx-wasm-simd-v2.0.4-speech-enhancement-gtcrn.tar.bz2).
Archive SHA256:
`d03b56d2bd04d2ba69af44a62a63e5b0b7d83c6ab2f0f36566bd2ed0df4b05b5`.
Extract the model from the packaged data file at zero-based offset 1045
(length 535638 bytes). Model SHA256:
`e77603ac0c23dac3227dd2d7135b3a585cbee2679048aecfa886657d3ae1b534`.
Keep the upstream [GTCRN MIT license](https://github.com/Xiaobin-Rong/gtcrn/blob/main/LICENSE)
with any model redistribution. No model or runtime binaries are committed.

At 44.1 or 48 kHz with mono/stereo audio, add **lll.sound GTCRN Speech Enhancement
(experimental)** to an audio source. Click **Download & install model** to fetch the pinned 523 KiB ONNX into the configured model library. Refresh download progress, then click **Use installed model** after verification. The direct upstream download and manual picker remain alternatives. Refresh
status and adjust wet/dry. Select independent stereo if the source
needs separate left/right enhancement. Multichannel, GPU and Windows/macOS
are not supported by this initial filter.

## Verification

The native streaming API consumes 256-sample 16 kHz hops, initially needs
512 input samples, and flushes the full waveform. The direct 4.88-second
fixture had native noise-only RMS 0.00112 and maximum observed post-warm
hop time 2.43 ms. The browser result differed by PCM RMS 0.00014.
The production adapter test checks invalid model admission, exact streaming
frame geometry, reset, nonfinite input and noise reduction.

The staged 44.1 and 48 kHz libobs filters each processed 670 wet hops
with zero underruns, noise-only RMS 0.000376 and 0.000390 respectively,
nonzero speech energy and mono wet equality within floating-point tolerance. Dry mix and missing-model fallback were exact
stereo delayed dry; disable/re-enable resumed processing. The initial combined build CTest passed 17/17. After adding 44.1 kHz,
16/17 passed during the concurrent audio experiment; the unrelated DAC44
75 ms warm-up gate missed by 1.607 ms. Its unchanged isolated rerun passed. These are synthetic test results,
not subjective listening, broader noise or live-stream endurance evidence.

Independent stereo acceptance on the final staged module passed at both
sample rates, with 1004 processed neural hops per channel, zero
underruns, and zero measured crosstalk energy on alternating left-only
and right-only synthetic speech. Mono mode remained unchanged at both
rates. Dry mix and fault fallback were exact. The paired-transport
regression checks epoch revocation, mono compatibility, overflow and
partial underrun. The combined regression suite passed 18/18.
These tests do not establish live-microphone endurance or subjective quality.

For native tests, configure `SOUND_GTCRN_TEST_MODEL` and
`SOUND_GTCRN_TEST_PCM` (16 kHz float32 mono with the qualified synthetic
noise/speech timing). The OBS test in `tests/verify-gtcrn-obs.cpp` takes
the staged module, its data directory, verified model, and the same
synthetic audio resampled to float32 mono at the host sample rate, and
an optional host rate (44100 or 48000, default 48000). Append
`stereo` to exercise the independent wet path with alternating left-only
and right-only speech.
At 44.1 kHz the resamplers operate on exact 20 ms blocks (882 host
samples / 320 model samples), with a bounded accumulator bridging
256-sample model hops. No fractional-hop rounding accumulates.


## Speech recognition caution

Noise suppression does not guarantee improved transcription. A paired
synthetic experiment used the same seven-word utterance with white noise,
low-pass colored noise and harmonic hum at three noise levels each.
The existing PulseVAD/Moonshine native CLI pipeline had 10 total word
edits without enhancement and 11 with enhancement across the nine clips.
Two pairs improved, four worsened and three were unchanged. Some enhanced
clips triggered additional VAD regions with spurious short transcripts.
An independent Whisper tiny.en comparison also gave mixed results.
This small single-utterance experiment is not a benchmark of general
speech recognition quality. GTCRN remains an optional audio filter;
no automatic STT or Auri preprocessing is enabled.
