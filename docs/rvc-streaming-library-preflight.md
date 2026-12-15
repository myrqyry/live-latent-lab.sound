# Streaming RVC library setup and package checks

2026-12-05. Follow-up to [local voice library](rvc-streaming-voice-library.md).
The experimental OBS library now separates discovery, offline integrity
verification and explicit activation. All checks use the existing local
process-job infrastructure and qualified local runtime paths. No network
downloads, GPU model initialization, extra neural sessions, or work in
the audio callback during checks.

Configure dependency paths in [Streaming RVC shared setup](plugin-settings.md#streaming-rvc-shared-setup)
when managed mode is enabled. The scan and verification jobs read
the current shared paths at action time. Changes do not restart
an active voice; rerun checks after changing dependencies.

## Controls

- **Check import setup** checks the selected local Python environment,
  imports torch, NumPy, ONNX and ONNX Runtime, checks availability of
  the CPU execution provider, hashes the pinned shared ContentVec and
  RMVPE graphs, checks each supplied dynamic template against its
  exact pinned profile and rejects duplicate rates. For FCPE it
  additionally verifies the pinned FCPE graph. The corresponding
  ordinary helper and any specified FCPE retrieval helper must be
  executable local files. This does not execute a checkpoint, convert a
  voice, initialize CUDA, test the actual helper variant, or guarantee
  preparation will work for every checkpoint. At least one pinned
  template is required. Helper selection uses the appropriate library
  helper, falling back to the explicit preparation helper only when
  that library helper is empty. The last setup check refers to the
  settings at the time it was started; rerun after editing dependencies.
- **Verify selected package** uses the selected configured native helper
  with --verify-package or --verify-retrieval-package. This is the
  actual existing native SHA256 and (for retrieval) restricted index
  verification gate, not a metadata-only scan. The current voice is
  left alone. No CUDA admission check is performed.
- **Refresh library status** shows the bounded diagnostic output and
  state of both jobs. **Cancel checks** requests cancellation using
  the existing private process-group mechanism and does not change
  the active voice.
- **Use verified package** requires a successful check for the same
  package directory, helper, retrieval mode and current active model
  revision. The current catalog roots must still match. Unverified,
  failed, running or mismatched checks cannot change the selection.
  The successful check is consumed on Use. Reverify for subsequent
  selections. Existing manual helper/model controls and explicit use
  of a newly prepared package remain available as before.

Checks run in separate worker threads using explicit arguments, a
bounded 8 KiB output tail, offline environment flags and a 180-second
deadline. The job requires both successful process exit and an exact
completion-marker line. No permission to run arbitrary untrusted code:
only configure trusted local executables and model assets. Shared
setup is still saved only by explicit Save; check results are session
local. The setup checker is included in experimental module data
installation alongside the preparation scripts.

This is not atomic GPU handoff or a guarantee that verified files are
immutable. The worker verifies again on activation. A file replacement,
CUDA headroom change or other runtime failure between checks and
activation may cause the new helper to fail and retain aligned dry
audio. No automatic rollback or duplicate resident GPU model is added.
Do not replace linked model assets during use.

## Verification

RED: missing read-only check job method. GREEN: strict C++17 process
test covers successful marker, missing marker, false substring marker,
ordinary import success/failure, false-success rejection, duplicate
launch and descendant cancellation. Actual experimental module build
and staged installation passed. Python syntax and shell syntax passed.

Actual isolated OBS on 48 kHz host using Miku FCPE live CUDA and the
local prepared indexed Soothsayer package:
all six new checks passed (unverified Use rejected, missing FCPE setup
rejected, valid setup, wrong native helper rejected, actual package
verification, stale helper check rejected). Existing preference
round-trip, scan, form filling and wet continuity during checks passed.
The explicit verified Use changed the selection, but the new CUDA
helper failed with gpu_headroom as concurrent workload reduced available
memory. Generation remained 1/1; full activation trial failed. No
automatic retry or queue faults. Exact dry marker 21600 samples;
4300 observed callbacks p99 11.401 us, max 23.283 us, no observed
allocation/free/lock/wait or >10 ms callback. Evidence
/tmp/rvc-library-obs.7qkVwg/obs.log. Do not treat this as a successful
neural handoff. No competing process interrupted.

A second isolated libobs trial at 44.1 kHz used explicit temporary
protocol fixture wrappers: each --verify-* invocation exec'd the
corresponding actual native worker against actual local packages,
while live socket conversion used the deterministic protocol fixture.
The actual Python setup checker and graph hashes were unchanged.
All six checks passed, explicit Use activated fixture generation 2,
all four queue/gap counters and retries zero, exact 19845-sample dry
marker. 3100 callbacks p99 11.712 us, max 22.402 us, no observed
allocation/free/lock/wait or >10 ms callback. Evidence
/tmp/rvc-preflight-fixture.UXxC8T/obs.log and its three private wrapper
scripts. Fixture only for live inference, not a CUDA voice-quality or
end-to-end GPU activation result.

Reproduction: tests/verify-rvc-library-obs.sh now exercises the new
setup and package checks; supply the qualified FCPE model and Python
environment in addition to the previous library variables. The
ordinary RMVPE target variant remains supported by the test. It is
not newly qualified at 44.1 kHz with neural conversion. Job test:
compile tests/verify-rvc-import-job.cpp with -I src, C++17, pthread
and strict warnings; pass tests/rvc-import-job-fixture.py.
Evidence /tmp/rvc-preflight-build/{red,build,build-final}.log.
The final build also clarified the status text. No full combined Sound
suite, production preferences change, installation or publication.

## Explicit restore follow-up

[Recoverable voice selection](rvc-streaming-restore.md) adds a session-local last activated configuration and explicit restore for failed or pending selections. CUDA capacity remains unreserved; earlier preflight activation failure remains valid evidence.
