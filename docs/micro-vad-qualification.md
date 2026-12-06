# Native Micro VAD OBS candidate

Opt-in Linux candidate: filter `lll.sound Micro Voice Activity (experimental)`,
source ID `lll.sound.micro_vad`. Select `SOUND_EXPERIMENTAL=ON` and include
`micro_vad` in SOUND_EFFECTS. Default build remains unchanged.
The 34328-byte MicroWakeWord v2 VAD is embedded only in the selected
candidate after configure-time SHA-256 verification. No runtime model
download, Python, subprocess, GPU or shared LiteRT dependency.

A dedicated worker owns the fixed-point frontend, 64 KiB reserved tensor
arena, recurrent interpreter and OBS mono resampler. Audio callback
returns the original packet, downmixes a bounded stack block into the
existing single-producer ring, and wakes the worker. No model execution,
resampler, heap allocation or mutex on the callback. This is a source
code contract, not instrumented callback latency/allocator proof.
Capture epoch invalidation after queue overflow, missing channel data or
timestamp discontinuity (>50 ms difference) recreates the model and
resampler. The ring holds up to one second at the configured rate.
Errors leave audio passing through unchanged and observations unavailable.
A filter recreate is required after fatal initialization/inference error.

Read-only procedure `sound_micro_vad_read_v1`: available, score (0..255,
trailing mean of up to five raw model scores), scores (cumulative count),
dropped_samples, status. Results expire after 500 ms without publication;
this is worker publication freshness, not a source timestamp guarantee.
No automatic mute, speech gate, triggering or signal-broker integration.
Do not use it to suppress ASR input: comparative tests showed misses in
noise and activations on music. The filter has an explanatory properties
panel but no visual meter yet.

## Provenance / build

Same frontend and stream logic qualified in Meristem 9cf111930 and
1ea75e7b7; TFLM c30ea54c20a5ca2c0ac5d43280c61ceef78e7fb0,
pymicro-features 96bd69cfad79aa67697e176570d3dd87052c3def,
ESPHome micro-wake-word-models 40ff33f57f8fc6ad71a75ef085abbf742495b225.
VAD SHA-256 7aa4db6d5fb7c5358609f6931e7847d303c16a43d178638bc14104f50d7eff5f.
Build trusted pinned TFLM host PIC archive:
```sh
make -f tensorflow/lite/micro/tools/make/Makefile -j3 TARGET_ARCH=host_pic \
  ADDITIONAL_DEFINES='-fPIC -DKERNELS_OPTIMIZED_FOR_SPEED' microlite
```
Then run:
```sh
tests/verify-micro-vad-obs.sh "$TFLM_ROOT" "$FRONTEND_ROOT" "$VAD_MODEL" \
  "$TFLM_ROOT/gen/linux_host_pic_default_gcc/lib/libtensorflow-microlite.a" "$WORK_DIR"
```
Pin checks do not authenticate arbitrary archive contents or local
source modifications. Use freshly built trusted inputs. Apache-2.0
upstream code/model and included third-party licenses (including KissFFT)
must be retained for redistribution; release packaging/license review
remains open. No redistributable package was produced.

## Real libobs acceptance

RED: preexisting module did not provide the new source registration.
GREEN: native candidate compiled and loaded with marker
SOUND_MICRO_VAD_20261206; real libobs 32.0.1 fixture on yuzu-mint.
Three seconds upstream speech converted into stereo with a 2:1 channel
ratio, preceded by one second of silence; idle gap 700 ms and one more
second of silence. Both sample rates passed:

| OBS rate | Silence peak smoothed score | Speech peak | Scores before gap | Dry frames | Expiry/recovery |
|---|---:|---:|---:|---:|---|
| 48000 | 4 | 255 | 131 | 240000 | pass |
| 44100 | 4 | 255 | 131 | 220500 | pass |

Audio capture observed all five seconds of frames and retained stereo
channel ratio within 1e-6. Not an exhaustive sample-by-sample null test.
Independent default quarantined build also compiled with no Micro
dependency. Candidate module approximately 371 KiB on this host.
No full suite, combined-effect build, sustained callback allocation
probe, GPU-contention test, or interactive GUI/live source validation.
OBS was already running; did not replace the installed combined module,
restart OBS, modify scenes, or push. Next qualify combined build and
publish the advisory activity as a typed Sound signal for consumers.


## Shared Sound signal and paired YAMNet acceptance (2026-12-06)

The filter now registers the existing Sound v1 broker and publishes a
classification endpoint with the producer-specific read procedure.
`latest` or `category=Voice activity` yields score / 255, availability,
label and sequence. It does not impersonate YAMNet's Speech category or
alter its taxonomy. Source/filter UUID routing, independent readers,
read-only access and fail-closed disable/removal/expiry follow existing
Sound conventions. Earlier qualification above predates this broker.

RED: independent client could not discover the filter. GREEN: actual
separately loaded libobs client module found the endpoint, read via
both provider and consumer brokers, rejected unknown category/stream,
and rejected disabled, stale and detached endpoints. Standalone
48/44.1 kHz runs both passed. The paired test also builds
`micro_vad;yamnet` and attaches both real models to the same stereo
source. Qualified MediaPipe 1.2.3 runtime and official YAMNet model
hashes match docs/yamnet-setup.md. Both sample rates passed:

| Rate | VAD silence/peak | YAMNet Speech score | VAD scores before gap | Dry frames |
|---|---|---:|---:|---:|
| 48000 | 4/255, 255/255 | 0.96875 | 132 | 240000 |
| 44100 | 4/255, 255/255 | 0.941406 | 132 | 220500 |

Both returned separate inventory rows and valid independent snapshots.
All six broker checks passed at both rates; expiry/recovery and dry
stereo checks also passed. Reproduce the paired variant with the same
verification script by setting both SOUND_MICRO_TEST_YAMNET_LIB and
SOUND_MICRO_TEST_YAMNET_MODEL. Unset both for the standalone candidate.

No changes to HyperDSP/Soma/shader consumers. Their actual UI routing,
full expanded-effect combined profile, release licenses, sustained
resource tests and interactive installed OBS acceptance remain open.
No install, restart, scene edits or push.
