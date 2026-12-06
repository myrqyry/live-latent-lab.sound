# Mobile RVC: native checkpoint extraction and ORT spin-stop

2026-12-05. Upstream MIT project
https://github.com/nasuiyile/mobile-rvc, pinned commit
0d392d20d67dcb1e167aace1aa14f7c1e362c016 (v0.1.11).
Read README, third-party notices, native decoder, checkpoint reader,
model importer, thread pool, runtime provider and harmonic source.
No upstream code vendored or linked into the production module.
The following are local qualification results, not claims about
Android device performance. Upstream reports emulator measurements;
physical phone operation is not independently established.

## Native checkpoint extraction

The upstream PthFile implements stored ZIP/ZIP64 and a limited
non-executing pickle interpreter. A pinned external checkout can be
built with the separate probe; no Python/PyTorch dependency in the
native extraction executable:

```sh
u=/path/to/pinned/mobile-rvc/android/app/src/main/cpp/engine
c++ -std=c++17 -O2 -Wall -Wextra -I"$u" \
  tests/probe-mobile-rvc-checkpoint.cpp "$u/pth_reader.cpp" \
  -lcrypto -o /tmp/mobile-rvc-checkpoint-probe
python tests/verify-mobile-rvc-checkpoint.py \
  --probe /tmp/mobile-rvc-checkpoint-probe /path/to/trusted/model.pth
```

The comparator requires identical original F16/F32 dtype, shape,
key set, config and SHA256 of contiguous FP32 tensor bytes against
torch.load(weights_only=True). Probe checks geometry and finite
values before reporting. Harness limits address space (2 GiB),
CPU time (15 s), wall time (30 s) and disables core dumps. These
are resource bounds, NOT a sandbox or a guarantee of parser safety.
Run only on known trusted local checkpoints. Unmodified upstream
parser is not hardened for hostile input: ZIP offset/name/extra-field
range validation, arithmetic overflow in sizes/strides, pickle
stack/memo/recursion and object graph constraints require review.
No production reader adoption or arbitrary model import yet.

| Existing v2 F0 model | Native rate | Tensors | Exact matches | Cached C++ ms | Cached torch ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Miku | 40000 | 457 | 457 | 123.02 | 121.82 |
| Soothsayer | 32000 | 457 | 457 | 121.23 | 114.71 |
| Mabel | 48000 | 457 | 457 | 125.13 | 114.22 |

All configs match. First native pass 1395/120/1454 ms, compared
to torch 126/113/113 ms, likely storage cache effects; no controlled
cold-cache timing. Both passes exact 1371/1371 tensor matches.
RED malformed digest accepted by summary parser, GREEN invalid
digest, shape, duplicate, missing count and completion checks.
Extraction alone does not reconstruct weight norm, transposes,
relative positions, native templates or the package's pinned
hashes. It does not eliminate the current Python ONNX preparation
path by itself. Existing safe weights-only importer unchanged.

## ORT scheduling experiment

Mobile RVC limits threadpool spinning between runs; local ORT
1.17.1 headers document session.force_spinning_stop, which stops
internal pool spinning after the last concurrent Run returns and
restarts it on the next Run. Added optional
RVC_ORT_FORCE_SPIN_STOP=1 to the existing streaming engine.
Default unchanged; no affinity/priority/scheduler modifications.
Native benchmark --spin-stop sets the option explicitly, otherwise
removes inherited setting; verifies actual worker log marker.
Linux /proc/PID/stat process CPU time (user+system, all threads)
sampled across the paced stress window; no warmup/teardown in this
interval. Worker CPU cores = CPU seconds / elapsed wall seconds.
Not GPU kernel timing. No production settings change.

Actual rebuilt static FCPE worker, ORT CUDA 1.23.2,
RTX 2070 SUPER, Miku 40k original FP32 package, same 16k speech
fixture, 150 ms hop, 15 seconds, order off/on/on/off. Free VRAM
5950/5951/5952/5942 MiB. Normal machine workloads not excluded.

| Mode | Hops | p50 ms | p95 ms | p99 ms | max ms | worker CPU s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Off | 100 | 33.202 | 35.486 | 36.998 | 42.163 | 3.32 |
| On | 100 | 32.145 | 35.681 | 36.494 | 37.780 | 3.28 |
| On repeat | 100 | 32.522 | 37.149 | 42.914 | 52.835 | 3.25 |
| Off repeat | 100 | 32.732 | 35.440 | 36.389 | 36.844 | 3.34 |

All 400 paced real socket conversions passed, zero processing
or scheduled misses, 600000 finite bounded output samples per
trial, wet output after resident reset and malformed frame
rejection. FCPE and RMVPE helper builds and FCPE pitch test pass.
Mean worker CPU seconds 3.33 -> 3.265 (~2% lower), modest and
not sufficient to establish a material win; repeat tail worsened.
Keep opt-in. Native socket benchmark only, not OBS integration
or mixed Sight qualification. No full combined suite rerun,
installation or push.

## Follow-up

Native import: harden a pinned reader with checked ZIP bounds,
bounded pickle state and tensor storage validation, sanitizer/
malformed-input tests; compare real template-produced graphs
before replacing anything. Consider a graph-template external
weight representation with portable weight packing. Keep native
NSF phase/source changes separate: upstream uses native sine
excitation and optional phase locking, but parity against our
seeded FP32 source and streaming stitching is not yet tested.
For Android/Meristem investigate portable engine and actual
on-device CPU/GPU/NPU measurements separately, without pulling
Shizuku/root audio routing into the normal app. Review third-party
notices before any distribution.

Local evidence preserved in `/media/myrqyry/Seagate Hub/AI-Library/Audio/mobile-rvc-evidence.D1X9LD`.
