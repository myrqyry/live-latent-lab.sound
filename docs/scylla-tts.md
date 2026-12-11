# Scylla’s Band in LLL.Sound

Select **Scylla’s Band (local LiteRT CPU)** in the existing
**lll.sound TTS** source. This is an optional Linux local worker
using the existing TTS transport and source ID. No additional source
registration, Python inference on the OBS audio thread, public HTTP
listener, model download, or cloud fallback.

## Relocatable runtime package candidate

The Linux x86_64 package can now include separate pinned V2 and V4
native runtime packs alongside the existing private CPython interpreter.
The V2 source is a32552b28021a60eeb9ebab10f644b08e5cea0a5 and LiteRT
2.3.0; V4 uses 2753ac1eb72fd4623915da4d8d12fcc6bfca7058 and LiteRT
2.2.0. Each uses eight hash-locked wheel dependencies, its own native
library and isolated import paths. The build helper exports only tracked
Scylla Python sources and upstream licenses, verifies the qualified
native library digest and installs dependencies without altering the
user's environment.

    bash tools/build-scylla-runtime.sh v2 /builder/scylla-v2 /builder/libscyllasband_preview.so /builder/reader-pack /builder/new-scylla-v2
    bash tools/build-scylla-runtime.sh v4 /builder/scylla-v4 /builder/libscyllasband_native.so /builder/reader-pack /builder/new-scylla-v4

Configure the existing Sound reader package with
`SOUND_SCYLLA_V2_PACK` and/or `SOUND_SCYLLA_V4_PACK` set to the
respective builder output paths. CMake checks the lock, recorded source
revision and native library hash. It installs the selected runtime
alongside the shared interpreter and omits model weights.

The installed launcher takes the generation, local bundle, designs
directory, preview scratch location and private socket. It clears
developer Python and library paths and loads the matching LiteRT
library from the package:

    /installed/data/reader-runtime/run-scylla v2 --bundle /models/v2/litert --design-dir /local/designs --preview-root /local/scratch --socket /private/socket/speech.sock

### Automatic OBS service ownership

Select Scylla in the speech source, choose V2 or V4, and set **Local
model directory** to the parent containing the appropriate qualified
bundle:

    /models/reader/scylla/v2/manifest.json
    /models/reader/scylla/v4/manifest.json

Each generation directory contains the corresponding complete LiteRT
bundle (a symlink to an existing bundle is supported). No runtime
library or Python path is needed. The optional **Voice designs
directory** defaults to the existing Sound scylla-designs config
directory. The optional **Preview scratch directory** should be an
existing writable local volume with space for temporary model graphs;
blank uses the private runtime directory. The service owns a private
scratch subdirectory and removes it after the child is reaped, including
forced termination while the host is still running.

Configured Scylla sources retain a service even off-program so that
the Voice Explorer can use them; model loading remains lazy on first
request. Sources sharing the same canonical bundle, generation,
designs and scratch roots share one service. A generation or model-root
change retires the old route; the last reference reaps the worker.
V2 and V4 remain separate and no migration is implicit.

In Voice Explorer, choose the configured Scylla source in the existing
target picker before discovery. Select the same generation. The dock
takes a bounded lease on the selected source's service on its request
thread; startup and the HTTP request do not run on the UI thread.
Saved designs are bound to their originating route; mismatched
generation or changed model configuration requires rediscovery/saving
rather than applying a stale design. Existing text and expression
settings are preserved by Apply. Leaving the model directory blank
retains the external worker; no managed failure falls back. The dock
with no selected target retains its original external route.

The staged test uses actual installed binaries, fresh HOME, and
explicit model paths:

    bash tests/verify-staged-scylla-runtime.sh build v2 /models/v2/litert /large/scratch
    bash tests/verify-staged-scylla-runtime.sh build v4 /models/v4/litert /large/scratch

Set `SOUND_TEST_MANAGED_SCYLLA=1` for automatic source startup and
shared-worker/reaping acceptance. The same flag on
`tests/verify-scylla-dock.sh` tests a selected managed source with
the staged package's data directory (set `SOUND_SCYLLA_PACKAGE` to
its reader-runtime directory and `SOUND_SCYLLA_PREVIEW_ROOT` to a
large local scratch directory).

License files from the pinned source and dependency wheels are retained;
full redistribution review, native source rebuild, independent-host
acceptance and hosted CI acquisition remain release gates.

## Legacy external-worker configuration

For the default **V2** generation, use the Scylla v2 hardening/Voice Studio implementation with dynamic
conditioning, multi-parent recipes, and expressive styles (local
checkpoint a32552b or equivalent). It requires the exact qualified
14-voice v2-20261020-apple LiteRT export and native library with
`scyllasband_synthesize_dynamic`. See
[the Scylla fork](https://github.com/myrqyry/scyllasband/tree/v2-hardening)
for runtime setup; the additional Studio checkpoints must also be
present. Do not substitute v3/v4 or the older ten-voice export into this worker.

Set explicit trusted paths to your Scylla checkout, its virtual
environment, native library, pinned source model and persistent JSON
design directory. Use the virtualenv's Python path without resolving
its symlink to the system Python:

```bash
SCYLLA=/path/to/scyllasband
BUNDLE=/path/to/qualified-v2-14/litert
LIB=/path/to/libscyllasband_preview.so
DESIGNS=/path/to/voice-designs
mkdir -p "$DESIGNS"
install -d -m 700 "$XDG_RUNTIME_DIR/lll-sound-scylla"
PYTHONPATH="$SCYLLA" "$SCYLLA/.venv/bin/python" tools/scylla_tts_worker.py \
  --bundle "$BUNDLE" --library "$LIB" --design-dir "$DESIGNS" \
  --threads 2 --socket "$XDG_RUNTIME_DIR/lll-sound-scylla/speech.sock"
```

Run from the Sound repository root. Keep the worker running while
using Scylla. The private 0600 Unix socket is the same-user boundary;
the parent must be owner-only and the worker refuses to overwrite an
existing socket. Startup verifies the source manifest and explicit
paths. The first speech request prepares a private temporary dynamic
model and keeps the compiled CPU runtime resident until worker exit.
There is no automatic model retention/eviction policy for this worker.
The temporary copy is roughly the size of the source export; allow
sufficient runtime-dir space and RAM. For persistent use, configure a
separate user systemd service with RuntimeDirectory=lll-sound-scylla,
RuntimeDirectoryMode=0700, UMask=0077 and the explicit command above.
No other speech worker needs restarting.

## Optional V4 worker (measured delivery)

Run a separate worker with the qualified v4-20261106 LiteRT bundle
and the Scylla qualification checkout (2753ac1 or equivalent, with
the native punctuation timing extension). Keep V2 on its original
socket, Python environment and runtime. No implicit migration.

```bash
SCYLLA=/path/to/scyllasband-v5-qualification
BUNDLE=/path/to/v4-20261106/models/litert
LIB="$SCYLLA/.build-v4/libscyllasband_native.so"
DESIGNS=/path/to/voice-designs
PREVIEW=/path/to/large/local/volume
install -d -m 700 "$XDG_RUNTIME_DIR/lll-sound-scylla-v4"
PYTHONPATH="$SCYLLA" "$SCYLLA/.venv/bin/python" tools/scylla_tts_worker.py \
  --generation v4 --bundle "$BUNDLE" --library "$LIB" \
  --design-dir "$DESIGNS" --preview-root "$PREVIEW" --threads 2 \
  --socket "$XDG_RUNTIME_DIR/lll-sound-scylla-v4/speech.sock"
```

Select V4 in the source properties and separately in the Voice Explorer.
The source uses the corresponding private socket. Generation mismatch
fails closed; the dock will not change an existing Scylla source from
one generation to another on Apply. Switching the dock generation clears
its current selection/profile/collection state without deleting saved files.

V4 Custom expression exposes intensity, pace and model pitch (each
-2..2, with independent Auto flags), plus the existing optional EQ.
The old V2 expression settings remain stored but inactive in V4.
V4 pitch is a model control, not an offline pitch shift. The 0..500 ms
punctuation floor is optional, scaled by punctuation type and speed;
it cannot shorten already-long pauses. Zero preserves default timing.
Style schema 2 is specific to measured delivery; v2 style files are
not silently translated. Preference profiles are source-manifest-bound.
Recipe weights can be reused as new audition starting points, not as a
guarantee of identical voice identity or sound across generations.

Trained voices and one-hot endpoints use the original resident model.
One additional resident prepared blend is reused by conditioning key;
new weights replace that private temporary bundle. This is static graph
preparation, not V2 dynamic conditioning. First use of a novel blend may
take several seconds and requires disk space; use the large-volume
preview root. SIGTERM closes the worker and cleans its temporary bundle
on normal shutdown. Crashes or SIGKILL can leave temporary files.
Both workers use local CPU LiteRT; no singing, GPU or streaming upgrade
is claimed by this integration.

## Source properties

- **Trained voice:** select one of 14 trained speakers.
- **Two-parent mix:** Voice is parent A; choose Parent B and its linked
  contribution (0–1). Independent conditioning replaces the linked
  contribution with identity, prosody and vocoder ratios.
- **Three-/four-parent mix:** choose additional distinct trained
  parents C and D. Each additional share takes a fraction of the
  whole mix, shrinking earlier weights proportionally. For example,
  B=0.5, C=0.5, D=0.5 produces A/B/C/D weights
  12.5%/12.5%/25%/50%. Independent mode exposes the same nested
  ratios for each conditioning group. All mixtures stay convex;
  duplicate parents or incompatible locales are rejected. The
  original two-parent settings and imported recipe modes are unchanged.
- **Imported Voice Studio design:** select a saved schema 1/2/3 recipe
  JSON within the configured design directory. The editable Design
  selector lists IDs from a selected absolute JSON file (up to 32
  designs / 64 KiB); select one or enter its ID manually. The file
  pickers start in the plugin's scylla-designs config folder when
  available. Relative paths still work for synthesis, but need a
  manually entered ID. Missing, oversized, symlinked or invalid
  catalog files leave the selector empty without replacing the saved
  ID. The worker remains the authority for validating recipes.
  A mixture can contain two to four original trained parents. No static
  model export or recompile per ratio is necessary for V2. V4 prepares a
  private static blend when weights change. Both absolute paths
  inside the directory and paths relative to it work. Files outside it
  and missing/invalid designs fail; use saved immutable recipe files.
- **Shared language:** Auto matches the design's default when possible,
  otherwise the first shared locale; an explicitly unsupported locale
  fails. Speed, seed and Heun steps are per-source synthesis settings.
- **Expression (V2):** Neutral, Soft, Assertive, Warm, Bright, Lower pitch,
  Higher pitch, Custom, or File. Custom exposes native energy, tension,
  valence and assertiveness, plus optional pitch (-4 to +4 semitones)
  and weight/resonance/air EQ (-6 to +6 dB). File loads a saved Studio
  style JSON in the same design directory. Local FFmpeg is required
  only for non-neutral DSP; pitch requires Rubber Band. EQ is not
  learned breathiness or formant synthesis.

Click Speak to audition inside OBS, or use the existing monitored text,
STT relay or plugin text-signal input. These are offline per-chunk
renders followed by sample-clocked playback, not a real-time voice
conversion filter. Stop or a source/backend change invalidates stale
playback; it does not forcibly interrupt a running native worker
render. Every accepted request uses explicit model/voice/options, and
a missing worker or invalid recipe fails without fallback. OBS splits
long text using its existing UTF-8-safe chunk policy.

The optional native dock below supports saved collections, random discovery,
acoustic comparison, explicit selected-candidate feedback and profile-guided exploration. Save a selected design or style into the worker's design
folder, then import it in OBS. Ratings do not implicitly change an OBS
source. The dock can save new preference snapshots without overwriting older files.

## Verification

```bash
python3 tests/verify-scylla-worker.py
SOUND_SCYLLA_BUNDLE="$BUNDLE" SOUND_SCYLLA_LIBRARY="$LIB" \
  PYTHONPATH="$SCYLLA" "$SCYLLA/.venv/bin/python" tests/verify-scylla-worker.py
tests/verify-scylla-obs.sh /path/to/live-latent-lab-sound.so \
  "$SCYLLA/.venv/bin/python" "$BUNDLE" "$LIB" "$SCYLLA"
```

The real worker tests check trained and one-hot exact WAV parity,
independent blend and imported three-parent PCM, styled pitch direction,
invalid path/design/locale rejection and recovery. The real libobs
probe checks all 14 choices and mode-dependent property visibility,
trained speech, styled independent blend, native three-/four-parent mixtures, imported recipe/style, Stop
and recovery with finite monotonically timestamped audio. Recipe picker
qualification covers valid IDs, missing files, invalid/duplicate IDs,
oversized JSON, symlinks, and selecting a style file by mistake. The Linux
combined build preserves the previous optional effects; no Windows,
macOS, GPU Scylla or subjective listening qualification.

## Native Voice Explorer dock

Build the existing TTS-enabled configuration with
`-DSOUND_SCYLLA_DOCK=ON`. This optional Qt/OBS frontend dock is
registered as **lll.sound Voice Explorer**; it does not register a
new source or filter. Use the updated Scylla worker from this
checkout. The dock uses the same explicit private Unix socket and
resident model as the TTS source.

Choose a locale, 2–4 parents, 1–6 candidates, discovery seed,
Familiar/Exploratory/Balanced concentration and a short passage
(1–300 UTF-8 bytes). Optionally choose a saved Voice Studio preference
profile within the worker's design directory. Discover renders each
candidate at neutral expression, seed 5, four Heun steps and normal
speed; it orders the resulting recipes by the existing descriptive
acoustic contrast heuristic. Changing the input fields does not
retroactively change the last completed batch. Select a candidate
to read pitch, centroid, duration and voiced-frame estimates.
These are not perceptual quality scores.

Audition explicitly renders the selected recipe with that batch's
original passage and locale and plays its temporary WAV using a local
paplay/pw-play/aplay executable. This bypasses the OBS TTS source;
desktop audio capture can still capture it. Stop terminates local
playback and suppresses stale results, but cannot forcibly interrupt
native inference. One bounded asynchronous request per dock; the
worker itself serializes requests, so a discovery batch may delay
ordinary TTS requests. Avoid exploration during timing-sensitive
speech. No background or automatic auditions.

The worker reuses the Studio's bounded in-memory WAV cache for
neutral Voice Explorer discovery, variation, collection rendering and
auditions. It retains at most 48 recordings and 16 MiB of WAV data
(excluding metadata); entries are keyed by the complete neutral
preview specification and effective conditioning. Renaming a design
does not invalidate identical conditioning. Changing the passage,
locale or effective weights selects a different key. Entries are
evicted least-recently-used and cleared when the worker closes.
Repeated discovery still measures the cached recordings. Ordinary
TTS source speech does not use this cache, and no audition cache is
written to disk. Cache misses and static export still share the
serialized worker.


Enter a new JSON filename and Save selected design. The worker
validates the recipe and creates a new file inside its configured
design directory; existing files are never overwritten. Choose an
existing TTS source and Apply saved design to source. Only explicit
Apply updates that source's backend, recipe, design and locale.
Its text, expression, speed, input mode and other settings are
preserved; these may differ from the neutral audition. No automatic
speech is requested by Apply (existing monitored text/relay behavior
is unchanged). Saved collection operations are described below. Stored conditioning and static model export are available in the dock.

The Qt widget and real-model worker qualification is:
```bash
tests/verify-scylla-dock.sh /path/to/live-latent-lab-sound.so \
  "$SCYLLA/.venv/bin/python" "$BUNDLE" "$LIB" "$SCYLLA"
```

The test uses a private temporary worker and actual native inference,
with a playback-boundary recorder rather than audible speech.
It verifies asynchronous discovery, actual descriptive metrics,
saving, source isolation, exclusive filename handling, WAV delivery
and suppression of cancelled results. The separate worker test
checks exact audition vs imported recipe PCM, deterministic discovery,
profile-guided candidates and invalid request rejection.


### Feedback and nearby voices

Select a candidate and press **Like**, **Reject** or **Clear rating**.
Each explicit vote creates a uniquely named `feedback-*.json` profile
snapshot inside the worker's design directory. The Guidance field
automatically points to that snapshot for subsequent discovery.
With an empty Guidance field, a new profile is started; otherwise the
chosen profile is loaded and the selected design's same-locale rating
is updated. Older profiles remain untouched. Use the file picker to
reopen a previous profile after restarting OBS. Clear affects the new
snapshot only, not the history. Listening or saving a recipe does not
count as feedback. Profiles store recipes and ratings, not audio or
audition passages. Choose **Review saved profile** to inspect its designs, locales and
likes/rejects. Select any historical entry and **Remove selected saved
rating** to create a new snapshot without that rating. Changing the
Guidance path clears the old review selection. Profile inspection is
read-only and does not synthesize audio. Snapshot files accumulate
until explicitly managed.

**Explore variations** generates 1–6 candidates around the selected
design using the discovery seed and neighborhood percentage. It
preserves the selected batch's passage and locale and the recipe's
trained parent set. Each conditioning group moves toward a seeded
random convex vector by the requested fraction; zero preserves the
effective weights. Results use the same neutral synthesis settings
and descriptive acoustic contrast ordering as ordinary discovery.
The selected candidate is not silently changed in any OBS source.

### Saved voice collections

Leave the collection path blank to start a new collection, or browse to
a schema-1/2/3 Studio recipe within the configured design directory and
choose **Open collection**. The list shows the voice IDs and their shared
locales. Opening a collection is read-only and does not run inference.

**Add candidate** appends the currently selected audition candidate.
Duplicate IDs are rejected; up to 32 designs per collection. **Rename**
changes the selected stored design's ID to the supplied new ID without
changing its conditioning; **Remove selected** removes that design.
Each edit writes a new uniquely named `voices-*.json` snapshot and
selects it. Older files are preserved, including files already used
by OBS sources. Clearing or switching the collection path invalidates
the old selection. Collections contain no audio or model weights.

Choose a stored voice and supported locale, then **Render selected
saved voice** to measure it using the current passage and neutral
audition settings. Audition or explicitly Apply the saved design
to a TTS source without needing a separate recipe export. Applying
does not change source text or expression. Keep saved recipe files
immutable while referenced by a source. Static model export is available in the dock; direct
two-to-four-parent editing also remains available in TTS source properties.

### Editing saved conditioning

Select a voice in an opened collection and choose **Edit saved voice
weights…**. Choose two to four distinct trained parents and enter
relative nonnegative weights. Each enabled group is normalized to a
convex sum of one; zero-sum and invalid groups are rejected. Linked
weights apply unless Identity, Prosody or Vocoder is individually
checked. The original values are loaded at full numeric precision,
and unchanged two-parent legacy recipes retain their scalar format.
New parent slots start at zero. The worker validates the complete
design and common locales before writing a new collection snapshot.
The voice ID and other collection entries are unchanged. Cancel
does not save. An existing source referencing an older snapshot
continues using it until you explicitly render and apply the new one.

### Static model export

Open a nonempty collection, enter a new bundle directory name, and
choose **Export static bundle**. The local worker builds an ordinary
LiteRT bundle containing all 14 trained voices plus the collection's
custom designs. It uses the qualified source model and the same
conditioning-table exporter as Voice Studio. Exports are placed in
the design directory's `exports/<name>` subdirectory. Existing
destinations and invalid directory names are rejected. The worker
checks free space against a conservative staging estimate and a
2 GiB reserve before copying; this is a preflight check, not a
filesystem quota. Export never replaces the active model or source,
downloads models, or removes existing assets. Temporary export
staging is cleaned by the bundle builder.

Export is an explicit asynchronous dock operation, but shares the
serialized worker with ordinary speech. It cannot be cancelled
through Stop once submitted. If the connection times out, inspect
the named destination before retrying. The finished bundle preserves
speaker conditioning only; delivery presets and DSP styles remain
separate runtime settings. Use the returned directory with a
compatible ordinary Scylla runtime. The active Sound worker continues
using its dynamic preview model. Actual exported-voice PCM parity
is covered by the real worker qualification.

### Expressive audition presets

After discovering voices or rendering a saved voice, select an
**Audition expression** (Neutral, Soft, Assertive, Warm, Bright,
Lower pitch, Higher pitch) and click **Audition**. This uses the
same local synthesis and optional pitch/EQ processing as the
source's matching built-in preset, with the original comparison
passage, locale, fixed seed, steps and speed. Discovery and contrast
metrics remain neutral. Like, Reject and Clear rating are available
only with Neutral selected; historical rating management is unchanged.
The bounded audition cache distinguishes the effective expression.
Saving and applying a voice still changes conditioning only, not
the destination's expression, text or speed. Custom/File styles
remain available in the source properties, not in this preset picker.


## V4 qualification (2026-12-07)

Real native worker tests: two passed, covering request validation, exact
default/endpoint PCM, longer punctuation floor, per-request isolation,
custom expression, nontrivial blend, imported recipe, native PCM parity
and graph reuse. Real V2 worker suite: four passed, including its complete
explorer/profile/export/collection/cache behavior.

Actual libobs V4 source test: trained, two-, three- and four-parent
mixtures, recipe/style import, property visibility, stop/recovery, six
completions and zero failures/invalid samples. The V4 dock qualification
covers discovery, WAV handoff to the isolated player, save, mismatch refusal,
apply, and stale selection invalidation. The full V2 dock regression also
passed. The dock test substitutes only the audio player boundary, not model
inference. No subjective listening claim.

The complete 12-effect module was rebuilt with pinned Micro VAD dependencies
from the existing Windows-drive checkout, preserving installed registration
IDs. Ten non-neural combined CTests passed. See the local deployment log
for final neural tests and installation status. No model generation changes
to existing sources; no cloud fallback.
