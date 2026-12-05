# Recoverable streaming RVC voice selection

2026-12-05. Experimental native streaming RVC. Follow-up to the
[offline library preflight](rvc-streaming-library-preflight.md).
The filter remembers the last successfully activated helper, model
directory and retrieval-control mode (after warm-up/reset and
successful pipeline restart). This snapshot is session-local, not
a second resident model or a guarantee of future CUDA capacity.

## Restoring a voice

After a new model selection fails or while it is still loading or
waiting for cooperative GPU admission, click **Refresh voice status**.
If a different previously activated voice exists, **Restore last
activated voice** becomes available. It restores those three fields
through the ordinary OBS source settings update, which cancels the
pending revision and starts normal CUDA activation of the previous
voice. Current pitch, wet/dry and retrieval slider values are retained.
The selected failed package is not deleted or rewritten. A successful
new activation replaces the remembered snapshot. Restore is disabled
when there is no earlier successful activation, when the active config
already matches it, or when the current voice is ready/idle.

The properties also show the typed worker fault; a gpu_headroom fault
explains that free GPU memory can change after offline verification.
Use Retry models if you intend to retry the selected voice rather than
restore the earlier one. Restore is explicit; the worker never mutates
saved source settings on its own. The control callback checks the
current settings tuple before applying the remembered configuration.
The new read-only source proc sound_rvc_streaming_restore_v1
reports available, model, helper, retrieval, generation and revision.
The generation describes the last successful activation, not an
independent running process or wet-audio identity guarantee.

The usual revision cancellation, single resident slot, child retirement,
cooperative initialization lease, hash checks, CUDA memory checks and
450 ms aligned dry fallback are unchanged. No duplicate GPU model,
silent CPU/cloud fallback, automatic rollback, resource reservation
or hard guarantee of wet continuity. The previous voice can still fail
to initialize if another GPU consumer takes memory; in that case the
existing explicit retry path remains available. No memory estimate or
new admission threshold was introduced, because offline verification
does not predict resident GPU allocations.

## Verification

RED: actual isolated libobs protocol test with an initial positive
wet marker and a replacement child that exits 20 (gpu_headroom).
The old module had no restore action: generation 1/1, failed to
restore. GREEN: real property button restores settings and prior
fixture marker, with a new generation, no retries/queue faults.
A second protocol fixture deliberately sleeps during initialization;
explicit Restore cancels that pending child before its warm-up
deadline. Both host rates tested. Protocol fixtures are not neural
inference or real GPU pressure.

Actual neural test: start indexed Miku FCPE with retrieval controls
enabled, then change to ordinary RMVPE helper and a missing model
directory. The real native worker rejects initialization, while the
previous indexed package remains the restore candidate. Explicit
Restore restores original helper, package and retrieval mode with
current pitch shift (+2) and wet mix. The test requires nonempty
stereo dry fallback during failure and mono wet output after restore,
generation 1/2 and zero retries/queue faults.

The first 48 kHz actual test did not meet that strict criterion:
model initialization fault correctly classified and Restore accepted,
but one wet underrun after reactivation caused another automatic
recovery (generation 1/3). Zero callback allocations/locks/waits;
2400 callbacks p99 10.429 us. Cause of the underrun not established.
Do not discard this failure. Two subsequent actual repeats passed:

| Host rate | Hops (before + after) | Processing median / max | Callback p99 | Faults / retries |
| --- | ---: | ---: | ---: | ---: |
| 48000 | 116 | 33.435 / 45.858 ms | 21.030 us | 0 / 0 |
| 44100 | 116 | 33.055 / 39.607 ms | 22.863 us | 0 / 0 |

Both exact dry marker delays (21600/19845 samples), 2400 callbacks
each, no observed allocation/free/lock/wait or over-10-ms callbacks.
44.1 kHz repeat one mostly-off-CPU slow wall callback (max 242.394 us,
CPU max 20.639 us). Hop traces complete, zero dropped rows; medians
cover both generations, not end-to-end latency. These trials exercise
real model-initialization rejection and actual restoration, not a
forced real GPU headroom denial.

Reproduction: tests/verify-rvc-streaming-obs.sh now runs both
restoration protocol fixtures. For an actual neural restoration,
use the instrumented probe and set SOUND_RVC_RESTORE_TARGET to a
missing test model directory, SOUND_RVC_RESTORE_HELPER to a qualified
ordinary helper, SOUND_RVC_RESTORE_FAULT=model_initialization, and
SOUND_RVC_RESTORE_INDEXED=1 when starting with the updated retrieval
helper and matching package. Supply the normal module/data/helper/
model/speech fixture arguments. Preflight >=5000 MiB free before
actual tests; no other workload interrupted. No installed OBS change.
Evidence in /tmp/rvc-restore-build/ (red.log, build.log,
build-final.log, fixture-*.log, real-48000.log, real-repeat-*.log).
Final UI text adds a fault explanation without changing inference
or restoration behavior. No full combined Sound suite or prolonged
mixed GPU workload recovery qualification in this pass.

Final module build and enhanced fixture assertions passed at both host
rates: dry stereo fallback during failed/pending selection, restored
positive wet marker, generation 1/2, exact dry marker alignment and
zero queue faults/retries. 2400 observed callbacks per host, p99
10.510/10.370 us (48/44.1 kHz), max 23.494/16.431 us, no observed
allocation/free/lock/wait or over-10-ms callbacks. Logs
fixture-final-48000.log and fixture-final-44100.log. Across these final
fixture trials and the two passing actual neural repeats: 9600
instrumented callbacks. The earlier actual failure is separate.

## Timing resilience follow-up

[Resident-model underrun recovery](rvc-streaming-resident-recovery.md) handles a reproducible late-but-valid response without reloading the model. The original intermittent restoration failure is retained; its root cause is not established.
