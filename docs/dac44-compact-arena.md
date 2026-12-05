# DAC44 compact CUDA arena — qualification

2026-12-05. Both the GPU-resident partial encoder and cropped
decoder remain opt-in. This independent option changes the ORT
CUDA arena growth policy from the default to kSameAsRequested.
It does not reduce the per-session 2 GiB arena limit, quantize
weights, enable TF32, alter convolution search, change the
85-ms transport deadline or 480-ms fixed audio delay, or add
GPU serialization. All CUDA provider keys are submitted together.
The live helper selects it only for literal
`SOUND_DAC44_COMPACT_ARENA=1`; default is unchanged. Offline
Codec callers remain unchanged. Actual mode is recorded in the
qualification child trace filename after sessions load; original
trace row format and reuse bitset are unchanged.

## Isolated actual worker comparison

Same RTX 2070 SUPER, actual prepared seed/partial and crop models,
ORT 1.23.2 CUDA. Four sequential workers (default, compact,
compact, default), 100 requests per worker over shifted speech PCM,
all 17 integer/half codebook qualities. First 20 calls excluded
from processing percentiles. Actual 99 reuse calls per worker,
complete child traces, finite PCM and bit-exact output across the
three repeats vs first worker, including the 80 measured calls
per trial. Memory queried by exact helper PID through nvidia-smi;
host RSS from /proc. Sampled peaks at approximately 250 ms plus
steady sample, not allocator high-water marks or aggregate GPU
memory. No other processes terminated.

| Mode | Steady VRAM MiB | Steady RSS MiB | First reply s | Transport p50/p95/p99/max ms |
| --- | ---: | ---: | ---: | --- |
| default | 1250 | 813.40 | 1.367 | 24.053 / 38.842 / 40.943 / 40.943 |
| compact | 854 | 802.34 | 1.404 | 25.821 / 39.752 / 46.277 / 46.277 |
| compact | 854 | 800.62 | 1.274 | 23.817 / 39.546 / 40.243 / 40.243 |
| default | 1220 | 812.53 | 1.325 | 23.946 / 38.042 / 42.964 / 42.964 |

366–396 MiB (30–32%) less steady helper VRAM; no clear latency
improvement, and tail timing may be slightly worse. Host peak
RSS varies; no claim of peak host-memory savings. Uncontrolled
external GPU activity; these are small sequential experiments.
Initial exploratory four-run evidence also preserved (default
1034–1226 MiB, compact 854 MiB); final experiment uses a single
provider options update with the complete key set, and supersedes
the initial result for qualification.

Evidence: `/media/myrqyry/Windows/AI-Storage/benchmarks/dac44-arena-20261205/`.
`arena-final.json` and logs contain all results. Eight configured
DAC44 CTests and four Python trace analysis tests passed. The
trace-name test failed before the new constructor option was
implemented and passed after. This is not the entire plugin suite.

Reproduce in Sound repo, using the prepared model root:

```sh
r="$HOME/loam/.cache/dac44-onnx-c831ed0"
export LD_LIBRARY_PATH="$r/cuda-deps/nvidia/cudnn/lib:$r/cuda-runtime:/usr/local/cuda-12.9/lib64"
"$HOME/loam/comfyui/.venv/bin/python" tests/benchmark-dac44-arena.py \
 "$r/obs-build/sound-dac44-native" "$model_root" "$r/speech48.f32" "$evidence/arena.json"
```

## Mixed Sight/Sound qualification

Same six executable hashes before and after; actual partial encoder,
cropped decoder and resident XL Sight canvas selected in all four
runs. 20 seconds dual-source alternating motion, 26 seconds audio,
default/compact/compact/default. Each completed 1,248,000 audio
frames and 277 hops, complete traces, no transport/pipeline fault,
no observed CUDA warp fallback, actual resident pairs and all
video output/retirement assertions passed. Per-helper VRAM samples
are taken by PID from the actual child trace filename, restricted to
the motion interval. Each trial's sampled resident value was
constant during motion. The original JSON mislabeled the percentile
keys with _ms; the enclosing memory field is MiB, and future
runner output uses _mib. Raw measurements are unchanged.

| Trial | Mode | Motion hops | Cache reuses | CUDA warps A/B | Helper VRAM MiB | Whole-hop p50/p95/p99/max ms |
| --- | --- | ---: | ---: | --- | ---: | --- |
| q13kl7xl | default | 213 | 212 | 70/127 | 1240 | 23.352 / 30.073 / 31.663 / 36.314 |
| g44g7r2r | compact | 213 | 212 | 69/125 | 920 | 23.525 / 29.134 / 30.219 / 33.036 |
| 76h9up9a | compact | 214 | 213 | 70/128 | 920 | 23.899 / 28.913 / 30.371 / 33.320 |
| jsis3viu | default | 213 | 212 | 68/124 | 1220 | 24.776 / 29.734 / 32.507 / 35.181 |

Pooled nearest-rank percentiles:

| Metric | Default p50/p95/p99/max ms | Compact p50/p95/p99/max ms |
| --- | --- | --- |
| total_ms | 24.078 / 29.734 / 32.507 / 36.314 | 23.707 / 29.066 / 30.324 / 33.320 |
| encode_ms | 12.404 / 15.614 / 17.256 / 22.397 | 12.092 / 15.479 / 16.889 / 17.528 |
| decode_ms | 10.436 / 13.010 / 14.635 / 17.891 | 10.308 / 12.768 / 14.355 / 15.116 |
| child_compute_ms | 23.379 / 28.878 / 31.848 / 35.421 | 23.010 / 28.223 / 29.735 / 32.056 |
| header_wait_ms | 23.412 / 28.969 / 31.874 / 35.492 | 23.037 / 28.380 / 29.766 / 32.287 |

Actual helper memory reduction 300–320 MiB (24.6–25.8%).
No clear adverse latency effect in these short mixed trials, and
no demonstrated comparative failure-rate improvement. Global GPU
load and executed warp counts vary. No multi-hour soak, low-VRAM
hardware test, production installation or default change.

Run with both prepared packages and explicit arena choice:

```sh
SOUND_DAC44_LIVE_ENCODER=1 SOUND_DAC44_LIVE_CROP=1 SOUND_DAC44_COMPACT_ARENA=1 obs
```

Mixed reproduction from Sound repo:

```sh
python3 tests/verify-sight-sound-contention.py \
 --workspace "$HOME/loam" --dac-probe /tmp/lll-hop-trace-probe \
 --sight-runtime "$HOME/.config/obs-studio/plugins/live-latent-lab-sight/bin/64bit" \
 --phase mixed --resident-canvas on --motion-seconds 20 --audio-seconds 26 \
 --dac-encoder partial --dac-decoder crop --dac-arena compact \
 --dac-model-root "$model_root" --evidence-dir "$evidence"
```

Repeat with default. Check >=4096 MiB free before launching;
do not stop unrelated GPU workloads. Full logs, helper-vram.json,
child traces, pooled-summary.json and hashes are in the evidence
directory above.
