# lll.sound

Native audio processing and inference tools for OBS Studio.

> **v0.3.0 experimental source-preview candidate.** Linux x86_64 / OBS 32.2.0 is the tested target. No production installers or bundled model weights. The baseline and expanded builds are deliberately separate.

**Start here:** For a first local caption and voice, follow the
[Whisper and managed Piper setup](docs/local-speech-preview.md).
The `public-linux` preset below builds the smaller YAMNet candidate.
For other speech backends and buffered stems, follow the
[expanded Linux instructions](docs/expanded-build.md). See the
[release status](RELEASE_STATUS.md) for observed tests and unresolved issues.

## Linux x86_64 candidate

All entries use the `lll.sound` prefix in OBS.

| Filter or source | Function | Build profile |
| --- | --- | --- |
| Native YAMNet (experimental) | Audio classification; dry stereo passthrough | Both |
| [Buffered stem / Stem Output (experimental)](docs/stem-api.md) | CUDA HTDemucs shared four-stem stereo mix and independent OBS sources, fixed 12-second delay | Expanded |
| [RoFormer stems (experimental)](docs/stem-api-v2.md) | CUDA Mel-Band vocals and residual instrumental, shared mixer/routing, fixed 2.1-second delay; optional resident native CUDA GGUF worker | Expanded |
| STT | Select Whisper, Parakeet, streaming Nemotron or experimental [Moshi CUDA](docs/native-moshi-preflight.md#obs-stt-filter-integration); [standalone CPU runtime package](docs/stt-runtime-packaging.md); optional [Zipformer CPU](docs/zipformer-stt.md); rolling captions | Expanded |
| TTS | Select Kokoro ONNX/native CUDA, experimental Moshi CUDA, Piper, Chatterbox Nano/native Turbo CPU, Soprano GGUF, Zonos3 Mini, Scylla’s Band, spectral voice, TikTok or Edge | Expanded |
| [Vocal Synth (experimental)](docs/spectral-tts.md#dedicated-vocal-synth-source) | Local pitched phoneme scores or lyrics, optional private spectral renderer and voice banks | Expanded TTS |
| [Audio Diffusion](docs/audio-diffusion.md) | Local Stable Audio 3 music/SFX, continuous playback, capture and transformation, two-prompt envelopes, experimental four-prompt XY conditioning canvas, prompt/LoRA automation, optional resident SAME-S morph/texture and overlapping live wet output | Explicit opt-in |
| [Neural Timbre (DDSP)](docs/ddsp.md) | CPU-native monophonic timbre transfer, 11 instruments, live morph and independent harmonic/noise synthesis | Explicit opt-in |
| [Voice Conversion (RVC CUDA)](docs/native-rvc.md) | Native GGUF voice conversion, custom RVC checkpoints, optional FAISS retrieval, pitch shift and SOLA | Explicit opt-in, staged |
| [Streaming RVC CUDA](docs/rvc-streaming-obs.md) | Separate native split-ONNX voice conversion, 150 ms blocks, compatible local v2 F0 packages at 32/40/48 kHz, fixed 450 ms dry delay; optional FCPE and retrieval helpers | Explicit experimental `rvc_streaming` |
| [Neural Codec (DAC44)](docs/native-dac44-filter.md) | Native isolated CUDA 44.1 kHz codec, 48 kHz host, fractional codebook quality, latent freeze/morph, fixed 480 ms delay | Explicit experimental `codec_dac44` |

**Experimental MeanVC2:** [isolated CPU sidecar and OBS bridge qualification](docs/meanvc2-qualification.md). The opt-in builder-provisioned CPU package manages its own sidecar; supply a compatible checkpoint and authorized reference speech. The legacy external socket remains available. Not a baseline effect.

**Streaming RVC:** separate from the legacy GGUF filter. See [one-command local checkpoint preparation and pitch comparisons](docs/rvc-streaming-pitch.md), [multirate qualification](docs/rvc-streaming-multirate.md), [static encoder](docs/rvc-streaming-static-encoder.md) and [session shape optimization](docs/rvc-streaming-session-shapes.md). RMVPE remains the standard helper; the FCPE build is explicit and experimental. [Native feature retrieval](docs/rvc-streaming-retrieval.md) is a separate explicit FCPE helper/package with [live retrieval strength and unvoiced protection](docs/rvc-streaming-retrieval-controls.md) when explicitly enabled. [Prepare a local voice inside OBS](docs/rvc-streaming-import-obs.md) with offline checkpoint conversion, pitch selection, optional matching index and explicit activation. The [local voice library](docs/rvc-streaming-voice-library.md) remembers shared setup, discovers candidates and selects matching helpers with [offline setup and package verification](docs/rvc-streaming-library-preflight.md) and [explicit voice restoration](docs/rvc-streaming-restore.md).

**Audio Diffusion:** the optional native SA3 dock supports transactional
prompt envelopes and a four-corner XY canvas with static or time-varying
conditioning. Native CUDA four-second clip generation and real Qt dock
interaction were previously exercised; sustained multi-lane generation
and musical/perceptual quality remain unqualified.
See [four-prompt morph canvas](docs/audio-diffusion.md#four-prompt-morph-canvas-experimental).
Persistent source type IDs use the permanent namespace, without legacy aliases;
see [source type IDs](docs/source-type-ids.md).

### Speech and shared signals

Add one **lll.sound TTS** source and select its speech backend in the
properties. Each engine remembers its own voice. There are no separate
per-engine source registrations. **Test voice (on source output)** auditions an idle, active local manual-input source through the normal OBS audio mix (not privately). **Refresh speech status** reports activity without interrupting text edits. See [voice audition and speech activity](docs/zonos3-tts.md#voice-audition-and-speech-activity).

| TTS backend | Execution |
| --- | --- |
| Kokoro, Piper | Local ONNX inference through the reader worker |
| [Kokoro native GGUF CUDA](docs/native-kokoro.md) | Optional isolated native worker with the same local reader socket |
| [Moshi / Kyutai native CUDA](docs/native-moshi-preflight.md#sound-reader-integration) | Explicit local provisioning, fixed qualified voice, bounded resident TTS with opt-in incremental playback; [paired CUDA STT/TTS](docs/native-moshi-preflight.md#paired-obs-stt-and-tts) |
| Chatterbox Nano | Local inference through its worker |
| [Chatterbox Turbo native GGUF CPU](docs/native-turbo.md) | Optional CPU-only built-in-voice native worker with expressive text tags |
| [Zonos3 Mini](docs/zonos3-tts.md) | Resident local CUDA GGUF speech, neural steering, reference voice and continuous PCM playback |
| [Soprano native GGUF (codec.cpp)](docs/native-codec-cpp.md) | Isolated native CPU or Vulkan reader backend, built-in voice |
| [Scylla’s Band](docs/scylla-tts.md) | Local LiteRT CPU: V2 by default; opt-in V4 with its own worker and socket, generation-specific Voice Explorer selection, measured expression and punctuation controls |
| [Vintage spectral voice](docs/spectral-tts.md) | Optional private local renderer |
| TikTok | Third-party Ottsy cloud synthesis; native HTTPS and in-process MP3 decoding |
| [Bark Small](docs/native-bark.md) | Experimental local native CUDA-hybrid reader worker |
| Edge | Online speech service through its configured local socket worker |

TikTok does not require a localhost Python proxy or an FFmpeg executable;
the TTS build links FFmpeg shared libraries. It still sends text to an
external service.

Edge and TikTok prefetch one subsequent text chunk while the current
chunk plays, preserving the sample-clock boundary when it arrives on
time. A genuinely slow response may still pause playback; the log
reports `SOUND_TTS_PREFETCH_REBUFFER` with the delay. Stop cancels playback
and cancels any outstanding client transfer. Each chunk is requested
once; a cancellation may occur after the next chunk has already been
sent to the selected cloud provider. No provider fallback is introduced.

### Builder-managed local runtimes (experimental Linux packages)

For the qualified optional packages, the builder provisions the runtime;
end users select their compatible local models instead of installing Python
or configuring a separate speech service. Existing external worker settings
remain supported where documented. Managed helpers start with their owning
source/filter when provisioned; a separate service is not part of the
intended ordinary setup. Edge still uses its configured socket service,
and legacy external endpoints remain optional where a managed path exists.
The complete automatic-start requirement is open; see [release status](RELEASE_STATUS.md#required-service-lifecycle-acceptance--2026-12-14).

- [Kokoro/Piper and native speech reader](docs/reader-runtime-packaging.md)
- [Independent Chatterbox Nano CUDA](docs/nano-runtime-packaging.md)
- [Scylla V2/V4 speech](docs/scylla-tts.md)
- [STT runtime packaging](docs/stt-runtime-packaging.md)
- [Local-only spectral speech and Vocal Synth](docs/spectral-tts.md)

These are source-build candidates, not released installers. Some engines
remain developer-only, and model/runtime redistribution clearance,
independent-host testing and broader platform qualification are separate
gates. See [release status](RELEASE_STATUS.md) for the exact tested paths.

An experimental [Neural Codec (DAC) filter](docs/native-dac-filter.md) uses an isolated codec.cpp Vulkan worker, overlapping reconstruction, adjustable codebook count, and discrete token Scatter, Hold, Freeze and Reverse effects. It is not enabled in the default build.

The [DAC44 Latent Lab](docs/dac44-latent-lab.md) is a native offline
44.1 kHz ONNX workbench for continuous codebook quality, latent morph/freeze,
and validated packed tokens. Its separate opt-in [native OBS filter](docs/native-dac44-filter.md)
uses an isolated CUDA worker, rational 48 kHz host-rate conversion,
continuous latent freeze/morph, and aligned dry fallback.

**Optional GPU optimizations (2026-12-05):** [decoder crop](docs/dac44-decoder-crop.md),
[device-resident partial encoder](docs/dac44-encoder-specialization.md),
and [compact CUDA allocation](docs/dac44-compact-arena.md) are separately
selectable. In matched dual-XL Sight trials, adding the partial encoder
to the cropped decoder reduced median live processing from 28.92 to
23.94 ms; the later compact-arena comparison measured 23.71 ms
and 920 MiB helper VRAM versus 24.08 ms and 1,220–1,240 MiB.
These are local worker measurements, not microphone-to-speaker latency
or minimum GPU requirements. Model specializations require separately
prepared, checksum-pinned graphs. The crop is numerically close but not
bit-identical to the full decoder; partial encoder categorical parity
passed on the tested fixtures. All three flags remain off by default.
See the [combined setup and limitations](docs/native-dac44-filter.md#experimental-optimization-setup).

For prerecorded music, [offline caption interchange](docs/music-caption-export.md) exports canonical singing-first timings as WebVTT or SRT.

STT can publish captions and speech events. An opt-in [native translation stage](docs/native-translation.md) translates completed phrases into separate OBS captions without Python or services. The expanded profile also
supports STT-to-TTS relay and [shared audio/speech signals](docs/sound-signal-interop-v1.md).
Local TTS sources in **Text from another plugin** mode can optionally
[interrupt speech on new microphone recognition](docs/sound-signal-interop-v1.md#optional-recognition-triggered-interruption-local-plugin-input).
Select the stable STT channel and enable the interruption option (off by default).
New valid partial recognition cancels active and queued local speech tickets;
it does not enqueue speech or cancel an LLM request. Use an isolated microphone
and headphones; echo detection is not implemented. The paired native Moshi
48 kHz test passed with generated speech; live acoustic barge-in and extended
44.1 kHz remain unqualified.

Sending recognized speech to cloud TTS requires explicit opt-in. In STT Properties, **Refresh recognition status** reports model/runtime failures and actual device; YAMNet offers **Refresh classifier status** with requested and selected delegates. See [STT diagnostics](docs/sound-signal-interop-v1.md#stt-runtime-guidance) and [YAMNet setup](docs/yamnet-setup.md).

YAMNet requires a separately supplied compatible MediaPipe 1.2.3 runtime
and classification model. Follow the [verified asset setup](docs/yamnet-setup.md).

The baseline profile includes only YAMNet. Deterministic microphone modeling now lives in [HyperDSP](https://github.com/myrqyry/hyperdsp). The expanded
profile registers YAMNet, the three stem types, STT, TTS and the dedicated Vocal Synth source. Audio Diffusion
requires a separately qualified SA3 runtime and the explicit diffusion gate.
DDSP requires its separately qualified LiteRT runtime/models and ddsp gate.
Other historical effects stay quarantined.

## Plugin preferences

Enable the optional native Settings integration with
`-DSOUND_SETTINGS_PAGE=ON` (the Audio Diffusion dock build enables it by
default unless explicitly disabled). In OBS, open **Settings → Live Latent Lab →
lll.sound** to select starting folders for model and runtime file pickers
and access backend-specific model, setup and licensing resources.
Fresh installations use one writable `models/` directory and a separate `runtimes/` directory under the plugin configuration folder. Model pickers create and open the relevant family subfolder in the default library on first use; existing custom family folders and valid legacy overrides are respected. The folder preferences are editable browsing defaults, not automatic model selection or downloads. Shared runtime dependencies are configured by backend in the same tab; a configured path is used by every corresponding instance on its next update or creation. Streaming RVC provides a separate opt-in shared library and preparation setup. Duplicate dependency fields are hidden when their central settings are active.
Apply/OK saves preferences; Cancel discards unapplied changes.
Existing sources retain their own selected models and devices. Resetting a shared dependency restores the automatic or saved instance path. Applying preferences does not restart active workers.
See [plugin settings integration](docs/plugin-settings.md).

## Build and stage

Requirements: CMake 3.28+, Ninja, C++17, pkg-config, compatible libobs and
OBS frontend development files. Target OBS 32 on Linux; Windows and macOS
are not qualified. No model downloads or system installation are automatic.

```sh
cmake --preset public-linux
cmake --build --preset public-linux
cmake --install build-public --prefix "$PWD/stage"
```

Close OBS before installing. The staged package contains the plugin under
bin/64bit and locale assets under data. Do not overwrite a working plugin
until it has been backed up. The public candidate does not register
obsolete development-only speech sources.

For the four-entry expanded preset, use the
[expanded build instructions](docs/expanded-build.md). For additional opt-in effects, see [Audio Diffusion](docs/audio-diffusion.md),
[Neural Timbre](docs/ddsp.md), [legacy Voice Conversion](docs/native-rvc.md), and [Streaming RVC](docs/rvc-streaming-obs.md)
for their runtimes, models, build gates and acceptance tests.

## Verify

```sh
SOUND_MEDIAPIPE_LIB=/path/to/libmediapipe-1.2.3.so \
SOUND_YAMNET_MODEL=/path/to/yamnet.tflite \
./tests/verify-public-linux.sh
./tests/verify-quarantine.sh
```

The test builds a new module and exercises actual OBS registration,
classification, missing/invalid model handling, stale expiry and 44.1/48 kHz
stereo passthrough in isolated libobs. It requires xvfb-run. Neither test
edits normal OBS scenes or installs to the user profile.

### Qualification scope

The default public preset is YAMNet-only. The expanded preset selects
stem_live, yamnet, tts and stt; additional effects require explicit
build selection. The December 14 local 17-effect candidate registered
20 source IDs and passed focused model-setup and TTS playback checks.
The seven-effect combined acceptance record is historical, with
intermittent Parakeet 44.1 kHz lifecycle and SA3 retry observations.
Full live acceptance, clean-host provisioning and distribution rights
remain separate gates. See [release status](RELEASE_STATUS.md).

[Release evidence and history](RELEASE_STATUS.md) · [Model settings audit](docs/model-settings-audit.md)
· [Build checks](https://github.com/myrqyry/live-latent-lab.sound/actions)

The [December 15 Actions run](https://github.com/myrqyry/live-latent-lab.sound/actions/runs/49517630919) at `9f3a392` passed the Linux OBS 32.2.0 source-preview qualification. The shared caller pins engine
`092e14e32c65b9447bc0a572e789edcf4074ac91` and verifies the small YAMNet
profile, native registration, quarantine, bounded audio queues, worker
lifecycle contracts, STT configuration, public links, settings-enabled
variant and both configured/fresh Qt-free property-picker defaults.
The hosted log records 35 independent model-free test groups; seven
is the configured minimum, not the entire executed suite.
It uploads a model-free test archive and corresponding source, not an
expanded installer. Actual classification requires the external assets above.

## License and distribution

GPL-3.0-or-later for original project software. See [LICENSE](LICENSE), [NOTICE](NOTICE.md) and the [dependency/distribution inventory](docs/distribution.md). External model and runtime terms are separate. Full expanded redistribution and clean-machine provisioning remain unqualified.

See the [model settings coverage audit](docs/model-settings-audit.md) for backend-specific controls, fixed runtime contracts and remaining gaps.

### Experimental FARGAN speech resynthesis

An opt-in Linux speech-resynthesis filter using the pinned Opus 1.6.1
FARGAN model and existing buffered worker pipeline. It can coexist with
the expanded Sound profile, including DAC44. Wet output is mono, with
stereo delayed dry mixing and nominal 200 ms buffering. See
[FARGAN build and qualification](docs/fargan.md).

### Optional RAVE latent morph

[RAVE Latent Morph](docs/rave.md) is an opt-in Linux/CUDA effect with eight latent offsets, sine/triangle LFO, ALSA MIDI CC modulation, wet mix, synthesized stereo width and fixed 24576-sample delay (512/557 ms at 48/44.1 kHz). It uses a separate resident worker (managed by OBS or externally launched) and explicitly supplied model; not part of the default build. A separately gated 85.3 ms context mode uses a dedicated shape-stable CUDA worker at 48 kHz with the exact qualified checkpoint; see the experimental limitations and qualification in the linked documentation.

### Local audio-to-MIDI utility

[Basic Pitch transcription](docs/basic-pitch.md) is an optional standalone native ONNX utility for offline recordings. It exports timestamped polyphonic notes as MIDI, with explicit CPU or hybrid CUDA selection. It does not register an OBS effect or modify existing audio sources.

### Local speech enhancement

[GTCRN](docs/gtcrn.md) is an experimental Linux CPU streaming denoiser for 44.1/48 kHz OBS mono/stereo sources, with wet/dry control, optional independent stereo enhancement and a fixed buffered dry delay.

### Local pitch analysis

[CREPE pitch tracking](docs/crepe-pitch.md) is an opt-in Linux audio
passthrough filter with a resident native ONNX worker and a shared typed
pitch/confidence signal. Explicit local model and device selection
are required; no model download or cloud fallback.

### Neural Inference (Anira)

[Neural Inference](docs/neural-inference.md) is an opt-in Linux worker-based
processor for local stateful ONNX and TorchScript audio models, including HyperDSP's planar
NNComp exports. It uses independent stereo state, a fixed aligned wet/dry
delay, measured runtime admission and explicit model selection.

### Neural Capture

[Neural Capture (NAM)](docs/neural-capture.md) is an opt-in native CPU
audio effect for trusted local LSTM NAM captures, with prewarmed model
loading, measured admission, independent stereo state and dry/wet gain
controls. The initial release admits only bounded LSTM models at their
declared training sample rate; WaveNet is not yet supported.

- [Neural Resonator](docs/neural-resonator.md): local shape/material prediction, polygon editing, and stereo resonant audio.

See [native Bark](docs/native-bark.md) for the experimental local expressive TTS backend.
