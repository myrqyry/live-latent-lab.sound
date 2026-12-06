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

## OBS backend integration (2026-12-06)

The experimental streaming RVC module now builds the standalone
sound-rvc-native-checkpoint executable, stages it under rvc-import,
and includes the upstream MIT license. Checkpoint preparation backend
selects PyTorch weights-only (default) or Native C++ + NumPy
(experimental). Native uses the bundled extractor, not an inherited
PATH lookup, and does not fall back on failure. Both preparation
and the library Check import setup action respect the explicit
backend. Save shared setup can retain the backend choice. The native
setup check requires NumPy, ONNX, ORT CPU provider, the executable
and exact RVCW1 protocol marker, rather than torch. This marker
checks the executable protocol, not arbitrary checkpoint validity.
All prior pinned model and template checks remain in force.

RED dependency test missing backend selection. GREEN native setup
with Torch import forbidden and protocol mismatch rejection. Native
weights parser tests, experimental module build and private staged
installation pass. Existing process-group job tests pass.

Actual isolated libobs 48 kHz, real active Miku FCPE, trusted
Soothsayer 32 kHz indexed checkpoint, staged helper. Explicit
local Python wrapper blocked torch imports including preparation
subprocesses. Native and torch options present, invalid backend
rejected, actual native dependency check ready. Preparation passed,
active voice continuity maintained, explicit activation generation
1/2 passed, duplicate output rejection and cancellation without
publication passed. 4950 instrumented callbacks, exact 21600
sample dry delay, no queue faults or retries. p99 24.185 us,
max 4622.343 us, CPU max 32.161 us; 25 mostly off-CPU slow
wall observations. No observed allocations/frees/locks/waits or
callbacks >10 ms. Preparation metadata 5.544 s (not a controlled
speed comparison); decoder bytes match previous native CLI import.

Fresh actual CUDA decoder qualification of the native-imported
package: all eight seeded cases pass, exact reference repeat,
4032 heavy CUDA events per model, zero inspected heavy CPU events,
median 12.511 -> 5.560 ms, maximum 15.885 -> 6.490 ms.
Worst relative L2 0.002385, maximum absolute error 0.001362.
Source digest
1f6653bcf8aaf932870f63eae525cb1555ed802e2e85a2196b796799bda32634,
candidate digest
10a2b75ef033184aed19c9091997aaa995b3ba406e64b635e7ad7211862eae6a.
Qualification used CLI, not the live OBS qualification button;
no simultaneous neural qualification claimed. Indexed optimized
copy prepared and native verification passed. Separate actual
OBS CUDA controls test on that mixed package passed at 48 kHz:
1500 callbacks, p99 18.485 us, max 96.209 us, generation unchanged
during retrieval adjustments, exact dry alignment, zero queue
faults/retries and observed callback alloc/free/lock/wait/over-budget.
Optimized package preserved and reverified in local library as
soothsayer-native-import-indexed-mixed; previous original native
package remains unchanged. Qualification evidence under
obs-native-qualification and obs-native-evidence in the external
evidence root above.

Default Torch path retained; this pass did not rerun a full
default import or the combined suite. Native remains experimental,
requires trusted inputs and Python graph tooling. No production
install, normal OBS restart, listening test or push.
