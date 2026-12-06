# Import a qualified mixed-precision RVC decoder in OBS

The experimental streaming RVC filter's **Prepare a local voice**
group now accepts an optional qualified mixed-precision decoder
report. Leave the field empty for the existing FP32 preparation.
This is an explicit per-voice choice, not a global precision toggle,
automatic conversion of arbitrary checkpoints, or a change to the
shared ContentVec/FCPE/RMVPE model pins.

## Local qualification, then offline import

1. Prepare an ordinary FP32 package for the trusted checkpoint using
   the existing workflow, or use an existing matching package.
2. With sufficient free GPU memory, use the local CUDA-enabled Python
   environment to run the existing benchmark against the package's
   decoder. For example:

   ```sh
   python tests/benchmark-rvc-decoder-precision.py \
     --decoder /absolute/fp32-package/voice.dec.onnx \
     --output /absolute/new-qualification-directory
   ```

   The qualification directory must be new. This produces
   report.json and candidate-unseeded.onnx together, plus separate
   seeded diagnostic graphs and profiling evidence. The benchmark
   now emits schema rvc-decoder-precision-v1, source and candidate
   SHA256, exact candidate byte count, ORT version, eight numerical
   cases and observed heavy CUDA/CPU operator counts. Older reports
   without a candidate digest must be regenerated. A report is
   trusted local evidence, not a signed attestation or a listening
   test. Do not use arbitrary reports or untrusted voice assets.
3. In OBS select the same checkpoint, ordinary matching helper,
   common models and templates as usual. Optionally select its
   matching index and retrieval helper. Choose the qualification
   report in **Optional qualified mixed-precision decoder report**.
   Use a new output package directory. Select Prepare voice package.
4. Refresh status; once ready, select Use prepared voice to activate
   explicitly. The active voice stays unchanged during preparation.
   Clear the report field when preparing a regular FP32 package or
   a different checkpoint. A mismatched report fails rather than
   silently reverting to FP32.

The import job remains CPU-only (CUDA_VISIBLE_DEVICES empty) and
offline. It checks the versioned report, exact seeded reference
repeat, all eight finite numerical gates (relative L2 <=0.02,
maximum absolute difference <=0.02), and positive inspected heavy
CUDA / zero heavy CPU counts for both models. The source SHA256 must
match the fresh imported decoder and manifest. Copy the candidate
bytes into the private staging package, verify the size and digest
of the copy, then replace only the scratch decoder and update the
manifest and preparation provenance. Native --verify-package runs
again. If indexed, the ordinary retrieval packager binds the
updated decoder hash to the same index and verifies the resulting
package. The final package owns both voice graphs; no dependency
on the qualification scratch directory remains. The versioned
report is copied as decoder-precision.json for provenance.

Failure or cancellation before publication leaves no new visible
package; existing no-replace atomic publication and explicit
activation semantics remain. Filesystem and live GPU headroom
requirements remain unchanged. A native offline digest gate
cannot guarantee GPU activation or perceptual quality. No second
GPU model loaded by the import process, no silent CPU inference
fallback. No new inference-time precision branch or audio callback
work. The installed preparation module is included alongside the
existing scripts in experimental module data.

The CLI equivalent is tests/prepare-rvc-import.py with the usual
arguments and optional --precision-report /absolute/report.json.
The setup checker covers ordinary dependencies, not the optional
report; actual import validates the report against the actual
export. Prepared packages appear through the existing library
scan, and the normal native verification and Use action apply.

## Verification (2026-12-05)

Deterministic report test RED missing importer helper, GREEN valid
report/copy and six negative variants (wrong source or candidate
digest, failed report, missing cases, nonfinite metric, wrong schema).
Existing native job tests pass success, rejection, duplicate launch,
false-success and cancellation. Experimental module build and
private staged installation pass.

Actual Soothsayer 32 kHz decoder qualification on RTX 2070 SUPER,
ORT 1.23.2: eight seeded cases pass, exact reference repeat,
4032 inspected heavy CUDA events per model, zero heavy CPU,
median 12.347 -> 5.083 ms. Source SHA256
dcc19ac65b0898d0cc793af4b0386ff6550fee1f1a2bcb75f9a060126ff64433,
candidate 03ef2f6d988a07ccf76cfbcc6c61cc7a4abacfb772c3fddfe1cac81d0bf36023.
The later benchmark source-byte binding hardening was syntax
checked; the original source was unchanged for this report.

Actual isolated libobs 48 kHz: starting Miku FCPE package,
prepare Soothsayer from real .pth with index and qualifying report.
First trial failed its fixed probe waiting window: preparation
was still running at the check, subsequently published a package,
but the probe did not activate it. 3950 callbacks, zero queue
faults or retries; existing voice preserved. The probe now waits
in bounded additional streaming chunks and checks continuity.
Second actual trial passed prepare/explicit Use generation 1/2,
duplicate rejection, cancellation without publication and old
voice continuity. 3950 callbacks, p99 12.213 us, maximum 41.920 us,
exact dry delay 21600 samples, no observed allocation/free/lock/
wait or >10 ms, zero queue faults and retries. Final package
owned both voice graph files, retained the exact report and bound
candidate hash to retrieval manifest; native verification passed
after moving it to the local library:
~/loam/.cache/rvc-streaming-voices/soothsayer-mixed-qualified-indexed.

Separate actual CPU-only CLI control reproduced the original
FP32 decoder digest with no precision report. Wrong source
report failed and no target directory was published. External
evidence AI-Library/Audio/rvc-precision-matrix.ybiUjx/
precision-import-evidence and soothsayer-import-v1.
No production module installation, live OBS configuration change,
push, full combined suite or subjective listening. This path
requires a separately generated CUDA qualification report;
in-OBS conversion/qualification itself is not implemented.

## Prepare an optimized copy directly from the voice library

2026-12-05. For an existing original prepared package, no checkpoint
or template reimport is needed. Set **Decoder qualification library**
to a trusted local directory containing versioned report.json and
candidate-unseeded.onnx pairs. Scan the ordinary prepared-package
library and select the original package. **Prepare optimized copy of
selected package** uses the matching library helper, configured local
Python and existing asynchronous CPU-only import job. Set an optional
explicit report override in the library group to bypass discovery.
The default output is the selected package path with -mixed appended;
an absolute new output path can override that. Save shared setup
explicitly to retain the qualification root (not report/output).
Refresh import status, then use the existing **Use prepared voice**
button. No automatic activation.

Discovery walks only the explicitly supplied qualification root,
including directories up to depth three, skipping hidden entries
and directory/report symlinks; at most 4096 entries. It screens
bounded versioned report metadata, source digest, numerical and
operator-count gates, and candidate presence/size. Exactly one
matching report is required; multiple matches (even identical
candidates), no match, unreadable scan or entry limit fail rather
than choosing arbitrarily. Select a narrower root or explicit
report. Final copy verifies candidate digest; discovery alone
is not integrity verification. Older unversioned reports are not
accepted. No automatic GPU qualification or model download.

The source is verified by its matching native helper before copying,
then the new owned encoder/decoder and metadata are verified again
before atomic no-replace publication. Common models and optional
index retain resolved local asset links. The original package
remains unchanged; indexed copies update the retrieval manifest and
provenance for the candidate digest. Older verified packages with
no preparation.json receive minimal derived-package provenance.
Packages already carrying decoder-precision.json are rejected.
No CUDA load during preparation. Source and destination filesystem
assets must be trusted local files; this is not an authenticity
or adversarial filesystem sandbox.

CLI: tests/prepare-rvc-precision-package.py --source <original>
--worker <matching helper> --output <new path> with either
--qualification-root <root> or --report <report.json>.

### Qualification

RED missing discover_report; GREEN bounded discovery tests cover
matching, nonmatching and failed reports, directory symlink skipping,
ambiguous and limited scans. Existing report validation tests pass.
Experimental module build and staged installation pass; native
catalog unit test passes.

Actual isolated libobs 48 kHz with Miku FCPE live: select the original
Soothsayer retrieval package (32 kHz native), discover its v1 report
from the external qualification root, create optimized indexed copy,
explicitly activate generation 1/2, reject duplicate output and
preserve selected voice. All checks pass, 2700 observed callbacks,
p99 10.798 us, max 47.321 us, exact 21600-sample dry alignment,
zero queue faults/retries or observed callback allocations, frees,
locks, waits or >10 ms callbacks. Source FP32 and candidate SHA256
confirmed unchanged/matching respectively. Separate actual CPU-only
CLI ordinary (non-indexed) copy with explicit report passes native
verification and owns both graph files; attempted recursive precision
copy rejected without publication. No listening test, production
install, normal OBS restart, full combined suite or push. Evidence
in external AI-Library/Audio/rvc-precision-matrix.ybiUjx/
precision-clone-evidence; isolated scratch outputs under
/tmp/rvc-precision-clone.Ic3jqT.
