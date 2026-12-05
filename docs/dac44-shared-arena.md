# Shared compact CUDA arena qualification — 2026-12-05

The previous compact mode reduces per-session allocator growth. This
additional optional mode registers an environment-owned CUDA arena
using ORT CreateAndRegisterAllocatorV2 and opts all four sequential
sessions into session.use_env_allocators. See the
[ORT allocator API](https://onnxruntime.ai/docs/api/c/struct_ort_api.html)
and local API17 headers. Arena config requests 2 GiB maximum and
kSameAsRequested; that is a configured arena bound, not a measured
whole-worker/device VRAM cap. No change to device ID, TF32, convolution
search, graphs, bindings, transport geometry, delay or precision.
Sessions and GPU encoder tensors are destroyed before the environment.
No cross-process or cross-filter allocation sharing.

The literal flag SOUND_DAC44_SHARED_ARENA=1 requires **all three**
existing opt-ins: live crop, partial encoder and compact arena. Other
combinations explicitly fail startup instead of changing the requested
mode or silently switching to CPU. Offline callers and existing defaults
are unchanged. The shared marker is emitted only after actual session
creation, and added to the optional child trace filename; its binary
layout remains unchanged.

## Isolated exact PCM qualification

Actual CUDA, ORT 1.23.2, RTX 2070 SUPER, pinned crop and seed/partial
models, same shifted speech fixture and all 17 integer/half qualities.
Four alternating sequential trials (compact/shared/shared/compact),
100 requests per worker, 20 warm excluded from timing. 99 real encoder
reuse calls each. Initial research and integrated trace-marker repeat
both passed bit-exact PCM across the 80 measured calls per trial.
No process was stopped to obtain GPU headroom.

| Integrated repeat | Resident VRAM MiB | Transport p50/p95/p99/max ms |
| --- | ---: | --- |
| Compact | 854 | 23.162 / 39.942 / 41.811 / 41.811 |
| Shared | 740 | 23.192 / 37.137 / 38.351 / 38.351 |
| Shared | 740 | 25.725 / 40.595 / 42.091 / 42.091 |
| Compact | 854 | 22.176 / 31.860 / 40.945 / 40.945 |

114 MiB (13.3%) lower steady resident VRAM; sampled peak is also
854 vs 740 in these trials. No demonstrated speed improvement.
No assertion of allocator-internal high-water marks; background
GPU load varies. Initial research exact PCM and timings are also
preserved, not combined with the final repeat.

Reproduce with the rebuilt native worker and trusted prepared
model root, qualified CUDA runtime search path, and the existing
48 kHz speech fixture:

```sh
python tests/benchmark-dac44-arena.py "$helper" "$model_root" "$speech" "$evidence/arena.json" --shared
python tests/verify-dac44-shared-arena-rejections.py "$helper" "$model_root"
```

Explicit launch option:

```sh
SOUND_DAC44_LIVE_CROP=1 SOUND_DAC44_LIVE_ENCODER=1 SOUND_DAC44_COMPACT_ARENA=1 SOUND_DAC44_SHARED_ARENA=1 obs
```

Use a rebuilt matching helper and the existing verified model package.
Unset only SOUND_DAC44_SHARED_ARENA to restore compact per-session
behavior. Keep shared off by default. The isolated benchmark uses
at least 4096 MiB initially free; no claim about minimum hardware.

## Three-workload qualification

Same rebuilt DAC44 helper in both runs, fixed-shape FCPE RVC worker,
two XL Sight CUDA filters, resident canvas and both optional warp
admission improvements enabled. Fifteen seconds sustained motion,
21 seconds DAC44 audio and 35 seconds RVC stress. Both isolated
three-process runs passed strict retired-trace, actual host overlap,
wet output, no-fault, no-fallback and survivor checks.

| Metric | Compact (cfc0nuda) | Shared (msvksel5) |
| --- | ---: | ---: |
| DAC44 helper VRAM MiB | 920 | 740 |
| Global sampled peak MiB | 4400 | 4222 |
| DAC44 motion p50/p95/p99/max ms | 24.213 / 37.218 / 42.785 / 45.591 | 25.644 / 39.366 / 45.714 / 47.568 |
| RVC motion p50/p95/p99/max ms | 38.649 / 58.147 / 60.450 / 62.646 | 38.939 / 58.665 / 63.676 / 64.557 |
| DAC44/RVC stress hops | 223/233 | 223/233 |
| CUDA motion warps A/B | 53/97 | 53/90 |
| Three-way host overlap ms | 53.284 | 191.772 |

180 MiB (19.6%) lower DAC44 resident footprint under this workload,
slightly higher observed latency, both within the existing timing
contracts. The distinct actual overlap and motion counts preclude
causal timing or failure-rate conclusions. No GPU-kernel overlap,
perceptual, lower-memory hardware, single-process OBS or long-duration
qualification. All nine executable hashes matched. Seven incompatible
flag combinations rejected by actual helper; child trace test RED
missing constructor field, GREEN actual file/trace contract. Both
four-test Python trace suites passed. No full Sound CTest suite rerun.
Native candidate built separately with the same ORT runtime and
headers; old qualified parent/probe unchanged. No installation or push.

For reproduction use the earlier
[RVC/DAC44/Sight harness](rvc-dac44-sight-contention.md) with
`--dac-worker "$helper" --dac-arena shared --motion-seconds 15
--audio-seconds 21 --rvc-seconds 35`, and repeat with compact mode.
Guard >=5500 MiB initially free. Evidence on Windows:
AI-Storage/benchmarks/dac44-shared-arena-20261205,
including both isolated ABBA series, both mixed JSON/trace/log
directories, hashes, rejected-config log and original research patch.
