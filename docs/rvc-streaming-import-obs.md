# Prepare a local streaming RVC voice inside OBS

2026-12-05. Experimental Linux streaming RVC filter, not the legacy
GGUF RVC effect. Native OBS properties connect the existing pinned
checkpoint importer, encoder specialization, offline parity checks,
native integrity gate and optional retrieval index pairing.
No Python is used for live neural inference. Preparation still requires
an explicitly selected local Python environment with torch, NumPy,
ONNX and CPU ONNX Runtime, plus trusted compatible model assets.
No automatic dependency/model downloads or training.

## Setup and use

Build the experimental streaming effect as described in
[the OBS adapter guide](rvc-streaming-obs.md). Its data installation
now includes six maintained preparation scripts under rvc-import/.
The standard native helper is RMVPE; for FCPE and indexed FCPE build
the separately qualified helpers described in [pitch preparation](rvc-streaming-pitch.md)
and [retrieval](rvc-streaming-retrieval.md). Provide a compatible local
Python executable and the same private qualified runtime library path
used by the streaming module.

**Get upstream RVC model assets** opens the upstream repository; its raw assets are not complete streaming packages. Do not download or run whole runtime archives for this filter. Use trusted compatible checkpoints and the exact common graphs/templates described below.

For a Settings-enabled build, configure the library and preparation
dependencies once in [Streaming RVC shared setup](plugin-settings.md#streaming-rvc-shared-setup).
Enable management and Apply. The following table distinguishes the
per-job controls from the centrally configured dependencies. Open the
filter's **Prepare a local voice** group for the checkpoint, output,
pitch and backend choices; the shared dependency fields are hidden
when management is enabled.

| Field | Meaning |
| --- | --- |
| Trusted RVC checkpoint | Local compatible v2 F0 .pth; only use voices you have permission to use |
| Optional matching voice index | Trusted 768-dimensional IVF-Flat L2 .index; leave blank for ordinary conversion |
| New package directory | Absolute path that does not already exist, on a Linux filesystem supporting symlinks and atomic no-replace rename |
| Pitch model | RMVPE (default) or FCPE |
| Local preparation Python (shared setup or legacy Properties) | Explicit absolute executable in the prepared environment |
| Qualified common ONNX models (shared setup or legacy Properties) | Existing pinned ContentVec and RMVPE directory, including for FCPE preparation |
| Pinned 32/40/48 kHz templates (shared setup or legacy Properties) | Provide at least the exact pinned dynamic template for the checkpoint's native rate; other fields can remain empty |
| Pinned FCPE model (shared setup or legacy Properties) | Required for FCPE |
| Matching RMVPE / FCPE helper (shared setup or legacy Properties) | Native ordinary worker matching the selected pitch |
| Retrieval helper (shared setup or legacy Properties) | Updated native retrieval worker, required if an index is selected |

An index requires FCPE and both the ordinary FCPE and updated retrieval
helpers. The importer chooses the exact compatible template by native
rate and rejects incompatible architecture/metadata. It does not infer
that an arbitrary index belongs to a particular voice; explicitly
choose the matching index. Templates and shared files are user supplied,
not bundled. Keep them and the index in their stable local locations.

1. Click **Prepare voice package**. The currently active conversion
   continues while preparation runs on a separate CPU process.
2. Click **Refresh import status** to read the current state and bounded
   recent diagnostic output. The start button is disabled while running.
3. When ready, click **Use prepared voice**. This explicitly changes the
   helper and model directory through the existing revision/reload path.
   Indexed imports enable the compatible live retrieval controls.
   Existing dry fallback and generation invalidation still apply during
   activation. A successful package does not imply the GPU can load it.
4. **Cancel preparation** requests cancellation of the private import
   process group. Cancellation does not alter the active voice. A late
   cancellation may race with successful publication; never delete a
   completed output automatically. A forced kill can leave a hidden
   scratch directory, which is not a published package.

The import form is stored in filter settings; the job and result are
session-local. Imported packages survive OBS restart and can be selected
using the ordinary model-directory picker. The current implementation
has manual status refresh, not continuous progress percentages, an
automatic model library browser at the time of this qualification, or a guided first-time dependency
installer.

## Control and ownership

Only explicit property buttons launch or apply preparation. The
Qt-free native module uses a private worker thread and posix_spawn
argument vector (no shell), explicit interpreter, offline flags and
bounded CPU threads. It strips inherited loader/Python injection
variables and hides CUDA devices from the offline preparation process.
The process is not a security sandbox: use only trusted local executables,
scripts, checkpoints and model files. Bounded diagnostic tail (8 KiB),
180-second process deadline, SIGTERM with SIGKILL escalation, child
reaping and teardown cancellation. No inference or model I/O in the
audio callback. No background UI object access by the job thread.
Cancellation covers the process group, not independently detached
processes; the maintained scripts launch only synchronous child tools.

The combined entry point stages all output in a private temporary
directory beside the destination, verifies the native worker, owns
the voice encoder/decoder bytes even for indexed packages, copies
provenance, and publishes using Linux renameat2(RENAME_NOREPLACE).
No destination replacement even if an empty directory appears
concurrently. Shared graphs and the chosen index remain symlinks
to trusted local assets. Ordinary and indexed final packages retain
preparation.json, static-encoder.json and the existing voice manifest;
indexed packages add the retrieval manifest and report. Native job
requires successful exit, completion marker and expected package
metadata before marking ready; the live worker re-verifies on load.
No automatic activation or retry after an import failure.

Read-only proc sound_rvc_streaming_import_v1 returns status, detail,
output, helper and retrieval. Possible status values: idle, running,
ready, error, cancelled. This is preparation status, not inference
readiness. Existing inference/recovery and retrieval-control contracts
are unchanged.

## Verification and reproduction

Local job test: RED missing header; GREEN success, nonzero process
exit, duplicate launch rejection and cancellation. A follow-up RED
proved exit-zero-without-package was accepted; final GREEN checks
completion marker and package metadata. Mid-flight cancellation
fixture with a SIGTERM-ignoring descendant passed (descendant no
longer running, cancellation <2 seconds). Strict C++ build passed.

Combined CLI actually imported Miku 40 kHz + FCPE + matching index;
native verification succeeded again after publication. The final
package owns its encoder and decoder and retains provenance, with
no links into removed scratch. Miku graph hashes match the earlier
verified preparation.

Actual isolated libobs property-button tests, using privately staged
CMake installation data rather than a production install:

| Imported checkpoint / pitch / index | Host rate | Result | Callbacks | Callback p99 |
| --- | ---: | --- | ---: | ---: |
| Soothsayer 32 kHz / FCPE / matching index | 48000 | Passed | 3500 | 12.943 us |
| Mabel 48 kHz / RMVPE / no index (final completion guard) | 44100 | Passed | 3500 | 16.049 us |

Both started with actual Miku CUDA/FCPE wet conversion; the active
worker generation stayed at 1 through preparation and wet audio
continued. Explicit Use activated generation 2 with the new native
helper/package and nonempty mono wet output. Repeat import to the
existing directory failed and disabled Use without altering the
active generation. Exact dry marker 21600/19845 samples, zero
retries, input overflows, wet underruns, wet overflows and timestamp
gaps; zero observed allocations/frees/locks/waits or >10 ms callbacks.
Mabel trial had eight mostly-off-CPU slow wall callbacks (max 2039.750
us, max CPU 26.861 us), all below the packet budget.

Use tests/verify-rvc-import-obs.sh with explicit RVC_OBS_BUILD,
RVC_FIXTURES, RVC_IMPORT_BASE_WORKER, RVC_IMPORT_BASE_MODEL,
RVC_IMPORT_PYTHON, RVC_IMPORT_CHECKPOINT, RVC_IMPORT_SHARED,
RVC_IMPORT_OUTPUT (fresh), RVC_IMPORT_WORKER, RVC_IMPORT_PITCH and
RVC_IMPORT_TEMPLATE32/40/48 as applicable. For indexed FCPE provide
RVC_IMPORT_INDEX, RVC_IMPORT_FCPE, RVC_IMPORT_RETRIEVAL_WORKER and
RVC_IMPORT_PITCH=fcpe. Set SOUND_RVC_RATE=44100 or 48000.
The wrapper stages a private install, tests the job, compiles the
instrumented probe and checks actual source property actions with
the qualified runtime; skips on insufficient GPU headroom.

Evidence /tmp/rvc-import-ui-build/{red,false-success-red,job-final,
config,build,build-final,stage,stage-final,obs-import,obs-import-rmvpe}.log.
Combined CLI evidence in the external rvc-obs-import qualification
directory (path recorded in /tmp/lll-rvc-obs-import-root).
Prepared local packages obs-import-cli-miku, obs-import-soothsayer-ui,
obs-import-mabel-ui under the RVC cache. No assets committed.

No full combined Sound suite, long-duration mixed inference during
preparation, subjective listening or full desktop frontend visual
inspection. Actual libobs native property construction, button actions,
package generation and real voice activation are verified.

### Final indexed import and cancellation

The dedicated wrapper passed on the hardened module with actual
Soothsayer 32 kHz/FCPE/indexed preparation and a 48 kHz host.
The native property actions started preparation, disabled duplicate
launch, preserved Miku generation 1 during preparation, explicitly
activated generation 2, and rejected a repeat import. A separate
fresh import was started, allowed to run for 500 ms of streamed audio,
then cancelled using the OBS button. Job status became cancelled,
no destination was published, Use was disabled, and active generation
2 continued to produce nonempty wet audio. Exact 21600-sample dry
delay; 3950 instrumented callbacks p99 11.411 us, max 18.123 us;
zero observed allocation/free/lock/wait or >10 ms callback, zero
retries and all queue/gap counters zero. Evidence
/tmp/rvc-import-obs-test.BGBYrm/obs.log and stage.log.
Across the three actual isolated OBS trials: 10950 instrumented
callbacks. No new mixed Sight test or full frontend visual inspection.

## Local voice library follow-up

[Local voice library](rvc-streaming-voice-library.md) adds shared preparation setup, asynchronous discovery, checkpoint form filling and explicit prepared-package selection. The original import job and verification contract remain unchanged.

## Preparation setup check

[Check import setup](rvc-streaming-library-preflight.md) in the local voice library checks the selected Python dependencies and pinned assets without preparing a new voice. It does not replace the actual importer checks.

## Optional qualified mixed-precision decoder

[Precision import](rvc-streaming-precision-import.md) accepts a
trusted local passing CUDA qualification report bound to the exact
imported FP32 decoder and candidate bytes. Preparation remains
CPU-only, with no automatic switch or silent FP32 fallback.
