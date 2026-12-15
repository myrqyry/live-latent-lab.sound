# Local voice library for streaming RVC

2026-12-05. The experimental streaming RVC filter has a **Local voice
library** group above its existing [Prepare a local voice](rvc-streaming-import-obs.md)
group. This is a local catalog and shared setup, not a new inference
runtime, model downloader or automatic model activation service.

## Configure once

New filters automatically discover the installed ordinary RMVPE worker at
`data/rvc-streaming/sound-rvc-streaming-native`. It fills the live worker,
RMVPE library helper and import worker defaults. The FCPE and retrieval
helpers are discovered if present in the same directory. The configured
`rvc_voices` and `rvc_streaming` model-library locations supply initial
raw and prepared roots; shared setup and saved filter settings override
these defaults. In managed mode the central paths take precedence,
including empty entries; the active model/helper pair is not replaced. No voice is selected implicitly. CUDA runtime availability
and preparation dependencies remain separate requirements.

Use **OBS Settings → Live Latent Lab → lll.sound → Streaming RVC — shared
setup** to configure library and preparation paths once for all instances.
Enable shared management and Apply. The individual filters then use the
central paths on their next library action, with no live voice or worker
restart. Their duplicate path fields are hidden. The settings tab also
explains how to return to legacy setup without losing scene values.

When shared management is disabled, use the legacy per-filter setup:
choose a checkpoint library directory and a prepared-package library
directory. In the import group configure the local Python interpreter,
common models, pinned templates for the supported rates, FCPE graph
if desired, and updated retrieval helper if using indexes. In the
library group configure the ordinary RMVPE and FCPE helpers. The
existing explicit helper/model pickers remain available.

In legacy mode, **Save shared setup** stores these dependency paths, roots and the
import pitch selection in the existing plugin preferences.ini under
RVCStreamingLibrary. It leaves other preference sections intact.
New filter defaults inherit the saved setup; explicitly saved source
settings take precedence. **Load shared setup** explicitly updates
the form in an existing filter. Neither action changes the active
model or worker, starts preparation, or selects a checkpoint. The
shared setup does not store active voice, selected checkpoint, index,
destination or wet/dry and pitch-shift controls. Use absolute paths
to trusted local assets. Saving is explicit, not automatic. The legacy buttons are hidden in managed mode.

## Discover and use

1. Click **Scan local libraries**, then **Refresh library status**.
   Discovery is performed on a separate thread. The two directory
   roots are independently bounded to 4096 visited entries, three
   directory levels below the root, and 256 candidates per list.
   Hidden entries and symlink directories/files encountered during
   traversal are skipped. Linked regular model/index assets inside
   a candidate package are allowed, as in the existing packager.
   Unavailable roots and bounded/incomplete traversal are reported.
2. A checkpoint candidate is a nonempty bounded .pth file; the catalog
   does not deserialize checkpoints or determine architecture. An
   adjacent same-stem .index is suggested only if its first eight
   bytes match the 768-dimensional IVF-Flat header. This is not a
   semantic voice association or full index validation.
3. Choose RMVPE or FCPE in the import form, select a checkpoint
   candidate, then **Fill preparation form**. This fills the checkpoint,
   chooses the configured helper for the selected pitch if available,
   fills the index candidate only for FCPE, and suggests an output
   directory under the prepared root. Review the paths and explicitly
   prepare. An existing destination is refused by the importer;
   change the output name rather than overwriting a package.
4. The prepared list shows package directory, native sample rate,
   RMVPE/FCPE and index status. It parses bounded regular voice
   manifests and checks required local asset presence, exclusive
   pitch-model type, and retrieval manifest binding. It does not
   hash multi-hundred-MiB graphs while scanning. Select a candidate
   and click **Use selected package**. The helper is selected from
   the corresponding configured path and must be executable.
   Stale catalog roots, missing helpers or missing voice graphs
   are rejected without updating the active selection.
5. Explicit Use requests a model revision; the native worker performs
   its existing hash/geometry checks on activation. It may fail and
   use aligned dry audio. Catalog membership is not an integrity
   guarantee or readiness indication, and Use is not a transactional
   pre-verification or rollback guarantee. Indexed packages enable
   the updated retrieval controls; ordinary packages disable them.

The catalog is session-local and rescanned explicitly. No scans or
filesystem access occur in the audio callback. No automatic index
pairing during inference, downloading, importing, deletion or cache
eviction. A scan may wait on a slow or unavailable filesystem;
destruction cancels traversal between entries and joins the scan
thread, but a blocked OS filesystem call has no hard deadline.
Trusted local roots only; concurrent asset replacement is not hardened.
Manifest-free legacy packages remain selectable with the manual picker,
not the catalog. The native importer's checkpoint/manifest restrictions
remain unchanged.

## Verification

RED missing catalog header; GREEN native fixture tests for sorted
discovery, same-name/header matching, malformed retrieval binding,
ambiguous pitch type, hidden and symlink entries, scan limit and
unavailable roots, plus asynchronous completion. Strict C++17 build.
Actual metadata scan of the local checkpoint library and prepared
cache: 17 checkpoint candidates (13 same-stem index header matches),
21 package candidates, not truncated. Initial external-drive scan
took 11.63 seconds including command overhead; no synchronous catalog
scan is done by the properties callback.

Actual isolated libobs property tests (disposable configuration):

| Trial | Host rate | Callbacks | Callback p99 |
| --- | ---: | ---: | ---: |
| Protocol fixture (initial build) | 48000 | 2100 | 17.293 us |
| Real Miku FCPE to indexed Soothsayer CUDA (hardened build) | 48000 | 2100 | 12.153 us |

Both preserved unrelated preferences, saved and loaded the shared setup,
inherited paths into new source defaults without active voice or
checkpoint selection, discovered raw candidates and filled the form,
and selected/activated the target helper/package only by explicit Use.
The real trial also rejected stale roots and missing helper, retained
generation 1 while scanning, then activated generation 2 with nonempty
mono wet audio. Exact 21600-sample dry marker delay, zero retries and
queue faults, no observed allocation/free/lock/wait or callback above
10 ms across 4200 observed callbacks. Initial fixture trial had one
mostly-off-CPU slow wall callback (max 2387.569 us, CPU max 26.190 us).
Real trial max callback 19.798 us. The fixture does not establish
neural performance; the real trial does establish actual indexed
helper activation. The 44.1 kHz ordinary RMVPE selection follow-up
was skipped at 3500 MiB free VRAM. No other workload interrupted.

Reproduce the unit using a strict C++17 -pthread build of
tests/verify-rvc-library.cpp with -I src. With two absolute directory
arguments it scans actual local metadata and prints candidates.
tests/verify-rvc-library-obs.sh stages a private module install, uses
a fresh libobs config, and tests actual property actions. Required
environment variables are listed in the wrapper; set
RVC_LIBRARY_TARGET_PITCH=rmvpe or fcpe for ordinary target selection,
otherwise indexed FCPE is expected. Optional template32/48 and
FCPE model paths use RVC_LIBRARY_TEMPLATE32, RVC_LIBRARY_TEMPLATE48
and RVC_LIBRARY_FCPE_MODEL. No production configuration or install
was changed. Test evidence /tmp/rvc-library-build/red.log,
/tmp/rvc-library-fixture.mPb7ZU/obs.log,
/tmp/rvc-library-real.CQFp5U/obs.log and private preferences/stage logs;
ordinary follow-up wrapper /tmp/rvc-library-obs.OUAELa.
No full Sound suite, complete desktop visual inspection, or additional
import-and-convert trial using the catalog-filled form. Earlier actual
native import qualification remains valid historical evidence.

## Offline preflight follow-up

[Setup and package checks](rvc-streaming-library-preflight.md) add read-only dependency validation and mandatory offline native verification before the library Use action. The metadata-only discovery and prior qualification remain historical evidence. CUDA activation can still fail independently.
