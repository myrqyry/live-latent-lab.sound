# Split ONNX RVC streaming candidate — 2026-12-04

**Status: real CUDA inference qualification passed outside OBS.** This is an experimental inference reference, not a new registered/installed filter. Existing audio.cpp worker and OBS transport are unchanged. See [architecture investigation](rvc-realtime-architecture-investigation.md) for the decision and prior offline-engine failure.

## Assets and provenance

All four FP32 ONNX graphs were exported from existing local assets using strict parameter loading and `torch.load(..., weights_only=True)` for the RVC and RMVPE checkpoints. No model downloads, system/venv package changes or redistribution. Local assets are not implicitly licensed for redistribution. Use only authorized voices. The previously qualified synthetic IBM 7094 v2 F0 checkpoint supplies the voice; speaker ID 0, 40 kHz native rate, 192 latent channels. The speech fixture is the same local synthetic 16 kHz mono recording used for earlier native qualification. No microphone or personal recording.

- Export reference: [SUC-DriverOld/rvc.onnx](https://github.com/SUC-DriverOld/rvc.onnx/tree/4de2fd8f895321c506db14df0c102a2f74820005), local `~/loam/rvc-onnx-probe`, clean at inspection. Use split encoder/flow and decoder export; no unsafe deserialization from its original loader. RMVPE implementation is local `~/loam/sayano_comfy_rvc/lib/rmvpe.py` at `9ff974aa30d391d99fcecfac51ffe0f7bc54dbe6`, clean at inspection. The qualification code imports the existing source, rather than vendoring upstream source. Check licenses before packaging or distributing.
- Export environment: existing `droplette-music/.venv`, Python 3.12, torch 2.14.0+cu130, onnx 1.24.0.dev20260928, transformers 5.17.0; legacy TorchScript export (opset 17, dynamo=False). Inference uses existing ONNX Runtime GPU 1.23.2 target and CUDA 12/cuDNN 9 runtime from previous DAC44 qualification. No PyTorch inference or export dependencies needed at runtime. The Python probe uses NumPy, librosa and soundfile for audio/benchmark work; not a production dependency recommendation.
- Source SHA256: ContentVec `4eda8a6ad16751c761c1740580f6d3736ec3470a2cf6e35fa4913e5d50a4e014`; RMVPE `6d62215f4306e3ca278246188607209f09af3dc77ed4232efdd069798c4ec193`; voice `bdeb8bd9e7a957c1e9fae107b79cbcaafa76210af50c3cccec813e44789490b1`; fixture `747483286a3153119cb7505ff7fc74dc94d34a09a24a8abe015ea2a4bba8de60`. Full source and graph checksums saved beside graphs as `source-SHA256SUMS` and `SHA256SUMS`.
- Evidence/model directory on external AI library: `Audio/rvc-streaming-qualification.ySTtwY/` (approximately 812 MiB graphs). Graphs are not committed. Files `hubert.onnx`, `rmvpe.onnx`, `voice.enc.onnx`, `voice.dec.onnx`, `voice.json`.

## Candidate geometry and checks

1.2 s rolling 16 kHz context; 150 ms block (15 frames at 100 Hz). RMVPE initially processes full context, then recent 480 ms (or longer if block requires it) with mel-domain reflection to a multiple of 32 frames; its F0 history advances by exact hop. Recompute HuBERT/ContentVec across bounded context (bidirectional attention), repeat features 2x, run full-context encoder/flow, then decode only needed output region plus bounded context margins. Nominal 60 ms trailing context, 30 ms crossfade, 10 ms SOLA search and up to 80 ms decode margins. Emit exact 6000 samples at 40 kHz each 150 ms hop. Geometry is a prototype; not measured end-to-end latency. Reference output is mono native voice rate; host-rate resampling and fixed-delay alignment remain to qualify in native OBS. Random latent noise seeded; generator source noise can still vary. No retrieval/index, v1, non-F0, alternate speakers, custom checkpoint reload, CUDA Graphs, FP16, I/O binding or native production adapter yet.

Three deterministic geometry tests cover pitch decode (including unvoiced), rolling pitch alignment and exact slice geometry for 100/150/250 ms. RED missing implementation, GREEN 3/3. The actual CUDA profile confirms all four sessions use CUDA first, with ORT session-level fallback disabled after creation and checked provider list. Profile contains CPU shape/control partitions; zero CPU execution of the explicitly inspected heavy op set (Conv, ConvTranspose, MatMul, Gemm, GRU, attention and normalization variants). This is not a claim that every operation runs on GPU. ORT emitted ScatterND duplicate-index warnings in decoder; these need parity investigation, and waveform quality has not been independently auditioned or matched against upstream PyTorch. Nonempty finite bounded audio and exact sample count are required, not sufficient for perceptual quality.

## Real RTX 2070 SUPER results

| Run | Hop | Blocks | Median total | p99 | Max | Scheduled misses | Result |
|---|---:|---:|---:|---:|---:|---:|---:|
| Initial paced (processing budget only) | 150 ms | 133 | 48.635 ms | 63.292 ms | 64.781 ms | not instrumented | pass |
| Strict paced | 150 ms | 133 | 49.895 ms | 70.986 ms | 72.891 ms | 0 | pass |
| Strict paced | 100 ms | 200 | 49.972 ms | 80.925 ms | 88.404 ms | 0 | fail headroom target (66.667 ms) |
| Mixed actual Sight CUDA | 150 ms | 167 | 50.874 ms | 60.113 ms | 61.597 ms | 0 | pass |

The strict clock begins after warmup, measures scheduled release lateness and actual completion against the per-block deadline, and requires p99 <= 2/3 of interval (100 ms for 150 ms hop), zero compute or scheduled misses, exact count, nonempty finite bounded audio. Initial profile run (3 measured hops plus warmup) passed separately. Mixed run uses separate private process groups and runtime paths, private Linux admission directory, no opt-in audio priority or adaptive cadence. Real Sight 1280x768 segmentation/flow/warping produced four CUDA sessions, three successful CUDA warp checks (2, 3, 1 GPU warps, no CPU warps or denials), real changed pixels and matte during audio streaming. Device peak memory 4153 MiB total including other applications; not RVC-exclusive memory. First mixed attempt failed argument validation due to a dot in generated label; fixed. Second run audio passed but Sight used CPU warp and failed strict video checks. Retried with private Linux lease and separate LD_LIBRARY_PATH per process, explicit warp settings; both passed. Cause of prior CPU warp not individually isolated. Compare old offline backend's 46/50 hops and one wet underrun in actual mixed run: encouraging, but different voice/backend, timing metric, workload revision and test layer prevent controlled speedup/latency claim. New probe doesn't run OBS audio callback, so no qualification of its queue stability. Longer sustained runs and full production path still required.

## Reproduce locally

Set paths to the authorized local assets and the pinned source checkouts. The external output folder must be new (exporter refuses to overwrite existing graph files). Use existing installed export environment, not the ORT GPU override for exporting. The argumentized exporter preserves the successfully run scratch export logic; the adapted CLI syntax is checked, but graph export itself was run through the original scratch script.

```sh
p="$HOME/loam/droplette-music/.venv/bin/python"
asset='/media/myrqyry/Seagate Hub/ComfyUI-Audio/models/rvc'
root='/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-qualification.ySTtwY'
# For a fresh export only, change root to a new directory.
# for mode in voice hubert rmvpe; do
#   HF_HUB_OFFLINE=1 TRANSFORMERS_OFFLINE=1 "$p" tests/export-rvc-streaming-onnx.py "$mode" \
#     --output "$root" --upstream "$HOME/loam/rvc-onnx-probe" \
#     --contentvec "$asset/_assets/hubert/content-vec-best.safetensors" \
#     --pitch "$asset/_assets/rmvpe/rmvpe.pt" \
#     --pitch-source "$HOME/loam/sayano_comfy_rvc/lib/rmvpe.py" \
#     --voice "$asset/library/IBM 7094 - Weights.gg Model/model.pth"
# done
d="$HOME/loam/.cache/dac44-onnx-c831ed0"
export PYTHONPATH="$HOME/loam/.cache/sound-onnx-gpu-20261122/target"
export LD_LIBRARY_PATH="$d/cuda-runtime:$d/cuda-deps/nvidia/cudnn/lib"
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=2 PYTHONDONTWRITEBYTECODE=1
speech="$HOME/loam/.cache/sound-rvc-native.oJtHXm/fixture.wav"
"$p" tests/test-rvc-streaming-geometry.py
"$p" tests/verify-rvc-streaming-onnx.py --models "$root" --speech "$speech" --profile --hop-ms 150
"$p" tests/verify-rvc-streaming-onnx.py --models "$root" --speech "$speech" --pace --hop-ms 150 --seconds 20 --label strict
"$p" tests/verify-rvc-streaming-sight.py --workspace "$HOME/loam" --models "$root" --speech "$speech" \
  --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" --hop-ms 150 --seconds 25
```

Evidence: `stream-150-1200-paced-strict.json` / `.wav`, `stream-100-1200-paced-strict.json` / `.wav`, `stream-150-1200-profile.json`, per-graph ORT profiles, `rvc-streaming-sight.fna2ok4v/summary.json` and timestamped audio/video logs; mixed output `stream-150-1200-paced-rvc-streaming-sight-fna2ok4v.wav`. No changes to production OBS or installed files. System disk remains extremely tight; avoid unnecessary dependency installs/build copies.

## Next gate

Preserve this 150 ms candidate and prove checkpoint/encoder/pitch/decoder parity (including dynamic lengths and actual voiced content) and perceptual boundary continuity. Then implement a separate native ONNX worker using the existing ORT C/C++ runtime; use explicit backend configuration and strict artifact manifest, reproduce the model contracts and geometry, retain existing OBS RT-safe capture and revision/cancellation/fail-dry. Verify 44.1/48 kHz native resampling, exact hop delivery, measured latency, real wet/dry output, reset and restart, longer mixed load, and teardown before replacing anything. The previous audio.cpp path remains an explicit legacy alternative, not a silent fallback. Do not claim 150 ms end-to-end latency from these inference results.

## Native follow-up

[Native worker qualification](rvc-streaming-native-worker.md) now records checkpoint parity, native FFT/mel parity, the private C++ worker and actual standalone/mixed CUDA tests. All 133/167 measured blocks met deadlines at 150 ms; native p99 62.6/63.1 ms. OBS adapter remains unimplemented.
