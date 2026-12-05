# Local streaming RVC voice packages — 2026-12-04

> **Current follow-up (2026-12-05):** the initial 40 kHz-only/pending
> qualification notes below describe historical checkpoints.
> Later [multirate](rvc-streaming-multirate.md),
> [static encoder](rvc-streaming-static-encoder.md) and
> [session shape](rvc-streaming-session-shapes.md) work qualified
> alternate local 32/40/48 kHz voices with actual CUDA and isolated OBS.
> The fixed 40 kHz wire contract and 450 ms OBS delay are unchanged.
> No installation, broader voice compatibility or production release
> is implied.

**Experimental package compatibility; alternate voice CUDA/OBS qualification pending.** The original 40 kHz IBM 7094 graph quartet remains supported without a manifest. The new worker additionally accepts an explicitly selected trusted local export directory containing a strict `voice.manifest`. This removes the compiled-in single-voice hash restriction while retaining the exact RVS1 audio contract: v2 F0, 768 feature channels, 192 latent channels, speaker 0, 40 kHz output, 150 ms hops. 32/48 kHz native voices, v1/non-F0, retrieval and multiple selectable speakers are not implemented. The inventory found local v2 F0 checkpoints across 32/40/48 kHz and one missing version metadata; no assumption of compatibility for that checkpoint.

## Package contract

`tests/package-rvc-streaming-voice.py` accepts the original pinned ContentVec/RMVPE directory and a local split voice export created with `tests/export-rvc-streaming-onnx.py voice`. Checks metadata and upsampling factor, graph input names/types/rank/fixed dimensions, required outputs, ONNX checker and absence of external tensor data. It refuses existing output directories, creates a private staged directory and publishes the completed package. Default symlinks avoid duplicating common graphs; use `--copy` explicitly on filesystems without symlink support. Runtime common graph SHA256 pins unchanged. Voice hashes are verified against a bounded strict ASCII manifest (literal first line `RVS1-VOICE-V1 40000 192 768 0`, then lowercase SHA256 and exactly two spaces plus `voice.enc.onnx`, `voice.dec.onnx`, in order, final newline). Unknown, malformed, nonregular, oversized or incompatible manifests and mismatched graph hashes fail closed. No manifest means original compiled voice pins only; it does not accept arbitrary hashes implicitly. Runtime graph files must resolve to regular files and are capped at 512 MiB while hashing. Existing output shape/finite checks and CUDA admission remain unchanged. A local checksum manifest is **not** a signature, license assertion, security sandbox, or evidence of quality/performance. Only load trusted local graphs; hand-built manifests can bypass offline graph checks, and concurrent asset replacement is not hardened. The native `--verify-package DIRECTORY` command checks the actual integrity gate without opening ORT sessions or initializing CUDA. It is not inference qualification.

## Actual alternate export and verification

Existing local Hatsune Miku V3 v2 F0 40 kHz checkpoint, strict weights-only loading, 192 latent channels, 109 embedding rows, speaker 0. Exported both voice graphs with existing environment; no downloads, unsafe pickle loading, weight redistribution, new dependencies or changes to shared graphs. External drive rejected symlinks; local package uses symlinks to the original common external graphs and new voice graphs. Export data and auditions: `/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-voice2.gAMdbj/` (~109 MiB). Package: `~/loam/.cache/rvc-streaming-voices/miku-v3-40k/` (~28 KiB before inference artifacts). Encoder SHA256 `aad86ef854353874ef63b0c35c71c0ce02319f229c2f84601591ad52503f13a0`; decoder `37ab6fdf649e6355cbc44146b4f3d848fa6ac9affc10810e45a394dacaebd848`. The tool-created package is selected as the existing model-directory setting once a rebuilt helper is explicitly used. No models in Git.

- Actual ONNX vs checkpoint CPU parity 15/15 across 100/120/200 frames; ContentVec relative RMSE <=1.35e-6, RMVPE <=8.68e-7, encoder/flow <=4.47e-7; voiced decisions agree, mean voiced F0 error <0.000034 Hz, decoder averaged log-mel spectral correlation >=0.9999589. Actual log external `checkpoint-parity.log`; report in initial local staging directory referenced by `/tmp/lll-rvc-voice2-stage`. Not waveform identity or listening assessment.
- Manifest RED missing parser; GREEN strict native unit and geometry, strict native build `-Wall -Wextra -Werror`. Actual worker verification accepted original and alternate, rejected alternate without manifest, wrong digest, unsupported 48k profile, path entry, oversize, mixed pair. Evidence `/tmp/rvc-voice-manifest-red.log`, `/tmp/rvc-stream-voice-build2.log`, `/tmp/rvc-stream-package-gate.log`. Reusable `tests/verify-rvc-streaming-packages.py` runs the actual worker (not mocked). Python geometry 3/3.
- Explicit offline CPU reference audition using the same speech and streaming geometry, 30 emitted 150 ms blocks after initial 60 ms trim: `audition-ibm.wav` and `audition-miku.wav`, each 180000 samples/4.5 s at 40 kHz, RMS 0.11910/0.10959 and peak 0.71878/0.74418. Nonempty finite bounded output; no subjective listening evaluation. This is **not** a native CPU fallback, realtime performance claim or OBS validation. Native helper remains CUDA only. GPU memory fluctuated between roughly 2.4 and 5.8 GiB free; actual planned CUDA trials were skipped at preflight free 3954 and 4356 MiB (qualification preflight 5000 MiB; runtime startup guard remains 4000). Other GPU jobs not interrupted. No positive alternate-voice native CUDA or OBS run in this pass; full Sound suite not rerun, no install/push. Previous original model's actual qualification preserved.

## Reproduce

Use the original authorized local graph directory and a newly exported trusted split voice directory. The package tool is explicitly local, not a downloader. No redistribution of voice models implied.

```sh
p="$HOME/loam/droplette-music/.venv/bin/python"
shared='/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-qualification.ySTtwY'
voice='/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-voice2.gAMdbj'
package="$HOME/loam/.cache/rvc-streaming-voices/miku-v3-40k"
# Fresh directory only; existing package was already created.
# "$p" tests/package-rvc-streaming-voice.py --shared "$shared" --voice "$voice" --output "$package"
d="$HOME/loam/.cache/dac44-onnx-c831ed0"
export RVC_ORT_INCLUDE="$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1/include"
export RVC_ORT_LIBRARY="$d/cuda-runtime/libonnxruntime.so.1"
export RVC_BUILD_DIR=/tmp/rvc-stream-voice-build
export LD_LIBRARY_PATH="$d/cuda-runtime:$d/cuda-deps/nvidia/cudnn/lib"
tests/build-rvc-streaming-worker.sh
python3 tests/verify-rvc-streaming-packages.py --worker "$RVC_BUILD_DIR/rvc-streaming-worker" --legacy "$shared" --alternate "$package"
speech="$HOME/loam/.cache/sound-rvc-native.oJtHXm/fixture.wav"
# Actual CUDA performance and provider placement, when enough GPU memory is free:
"$p" tests/verify-rvc-streaming-native.py --worker "$RVC_BUILD_DIR/rvc-streaming-worker" --models "$package" --speech "$speech" --profile
"$p" tests/verify-rvc-streaming-native.py --worker "$RVC_BUILD_DIR/rvc-streaming-worker" --models "$package" --speech "$speech" --seconds 20
# Audition is explicitly CPU; choose a new output path.
# "$p" tests/render-rvc-streaming-audition.py --models "$package" --speech "$speech" --output "$voice/another-audition.wav"
```

Next: complete actual alternate CUDA profiling, paced native and 44.1/48 kHz libobs wet-tail qualification, model revision/hot swap and listening tests. Then qualify 32/48 kHz native decoder output with worker-side rational conversion to unchanged RVS1 40 kHz transport; no timing contract change until measured. No deployment until qualified.

## Native-rate follow-up

[Multirate implementation and qualification](rvc-streaming-multirate.md) extends the manifest to 32/40/48 kHz, preserves the fixed wire contract and records actual native CPU reference outputs and parity. The 40 kHz-only restriction above describes the initial checkpoint; alternate CUDA/OBS qualification is still pending.

## Current preparation workflow

See [streaming pitch alternatives and one-command checkpoint preparation](rvc-streaming-pitch.md) for the integrated local importer, explicit FCPE helper and latest qualification. Earlier measurements above remain historical evidence.
