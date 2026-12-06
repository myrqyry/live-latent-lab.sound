# Experimental PyTorch-free RVC template preparation

The trusted local checkpoint reader from the restricted Mobile RVC
dependency can now supply the existing pinned ONNX template importer.
This is an explicit experimental CLI path, not a replacement for
the existing weights-only PyTorch default or a new OBS UI option.

Build the separate extractor (Linux, C++17):

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror \
  -Ithird_party/mobile-rvc-reader tools/rvc-native-checkpoint.cpp \
  third_party/mobile-rvc-reader/pth_reader.cpp -o /absolute/rvc-native-checkpoint
```

Add `--native-reader /absolute/rvc-native-checkpoint` to the usual
arguments of import-rvc-template.py, prepare-rvc-streaming-package.py,
or prepare-rvc-import.py. The latter includes static specialization,
pinned shared graphs, native verification and atomic package
publication, including optional FCPE retrieval. The native path
still requires Python, NumPy, ONNX and ONNX Runtime for preparation.
No PyTorch import, network or CUDA initialization is needed for
preparation. No automatic fallback if native extraction fails.
The optional standalone extractor is built by the command above,
not installed by the plugin. The Python bridge is included in
experimental module data. Existing setup check still expects torch
for its ordinary default workflow.

The helper writes RVCW1 with bounded JSON metadata and ordered
named/shape FP32 little-endian tensor records. Python runs it in
a resource-bounded subprocess, reads an anonymous temporary file,
requires a complete successful stream and verifies record count,
names, dimensions, finite data and total expanded byte budget.
The restricted reader and checkpoint inputs remain trusted local
assets; resource limits are not a sandbox. Explicit 512 MiB
expanded tensor limit, 2 GiB process AS limit, 30 s CPU and 45 s
wall timeout. The parent loads the checkpoint once for native
rate selection and graph substitution. Common template pins,
all-key coverage, shape/finite checks and native gates are kept.
The package metadata identifies checkpoint_backend=native-numpy.
No real-time worker or callback code changes.

## Numerical and runtime qualification

RED missing native stream module, GREEN deterministic parser,
shape/count/duplicate/name/nonfinite/truncation and weight norm
geometry tests. Native helper builds with warnings as errors.
The actual three v2 F0 checkpoints were imported, using original
rate-specific templates, and compared with freshly generated
PyTorch-based imports of the SAME checkpoints. Initial attempted
comparison against the template itself failed for Miku because
its weights differ; that evidence is retained, not used as a
parity reference.

| Voice | Initializers | Changed from torch | Max initializer difference | Max seeded decoder absolute difference |
| --- | ---: | ---: | ---: | ---: |
| Miku 40 kHz | 354 | 104 | 2.38419e-7 | 3.98606e-7 |
| Soothsayer 32 kHz | 354 | 104 | 3.57628e-7 | 4.02332e-7 |
| Mabel 48 kHz | 354 | 104 | 2.38419e-7 | 4.88013e-7 |

All 1062 initializer checks passed rtol=2e-6, atol=1e-7.
Six graph topologies (protobuf excluding initializers) exact;
voice metadata exact. Three deterministic CPU ORT encoder and
seeded decoder input cases per voice, 18 primary output cases
plus nine exact auxiliary masks. Peak encoder difference <=1.908e-6;
worst decoder relative L2 <=2.498e-6. Native weights were already
byte-exact before normalization; NumPy reduction produces slightly
different FP32 rounding from torch._weight_norm. No byte-identical
graph or perceptual equivalence claim. Native import timings for
three graphs approximately 3.76/3.57/3.96 seconds on the external
drive, versus 1.78/2.17/1.79 seconds for the fresh torch imports.
Different cache/IO conditions, no speedup claimed.

Actual full CPU-only indexed Soothsayer preparation with an
import hook blocking torch in Python and its subprocesses
passed, static encoder specialization, pinned graph and native
retrieval verification included. Preparation report 13.01 s
(not a paired performance comparison). Actual isolated OBS
48 kHz host, existing FCPE retrieval helper and native-imported
32 kHz voice, live controls 5050 -> 8180 -> 0 applied within
generation 1, valid wet audio, exact 21600-sample dry delay.
1500 observed callbacks, p99 15.248 us, max 54.402 us,
zero queue faults/retries or observed allocations/frees/locks/
waits or >10 ms. Prepared package preserved and verified again at
~/loam/.cache/rvc-streaming-voices/soothsayer-native-import-indexed.

Existing precision reports cannot be reused: native normalization
changes the decoder digest. Actual old Soothsayer report rejected,
decoder digest unchanged. Generate new qualification reports against
native-imported graphs. Default torch template rejection suite
passes. Actual failing native helper rejects without publishing.
No mixed-precision qualification of the new graph, no production
installation, UI integration, full combined suite, Android build or
push. Native reader's remaining hostile-input limitations still
apply; see rvc-mobile-native-research.md.

Next: build/package the standalone helper and expose an explicit
native import backend in OBS, with corresponding dependency checks
and native-generated precision qualification. Keep default stable
until actual UI import and activation tests pass.

Evidence: `/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-native-template.jq3ZYu`.
