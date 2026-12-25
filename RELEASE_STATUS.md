## Model acquisition and standalone link qualification — 2026-12-24

The DDSP installer verifies the full instrument directory and feature
extractor before enabling the explicit model-selection action. Missing
or mismatched files are named, and incomplete packs never masquerade as
ready. The installed previous module reproduced the incomplete-pack
failure; the independent DDSP-only candidate rejected the partial pack,
accepted the existing complete 12-file pack, and passed the selection
action in actual isolated OBS. The standalone model-installer consumers
link libcurl even when GTCRN/RVC are not selected. The original DDSP-only
build had six unresolved curl symbols; the corrected DDSP and
Zipformer-enabled STT-only builds have none. An offline local model-set
regression also checks missing/corrupt/complete sets and preservation of
the existing files. The native Zipformer cache installer verification
passes with all four pinned model files and explicit selection. Actual
Zipformer CPU speech recognition in isolated OBS passes at 48 and 44.1
kHz, including 30 distinct partials at each rate, rolling captions, dry
audio, mute and missing-model recovery.

This qualifies acquisition and standalone linkage on the local Linux
runtime. It does not qualify fresh network downloads, new weights,
music generation, a full expanded-profile reinstall or hosted CI.

## Standard Linux package — 2026-12-19

One supported Linux preset stages Sound Settings, three stem source/filter
types, YAMNet, STT, TTS and Vocal Synth. Native OBS 32.2.0 verified all seven
registrations and Settings; packaged MediaPipe discovered automatically for
real YAMNet classification, with unchanged dry stereo at 44.1 and 48 kHz.
Whisper caption routing and its missed-model recovery passed at both rates.
Managed Piper audition, playback, shared worker startup, forced worker
recovery and reaping passed against the same staging tree. The model-free
quarantine fixture passed independently. No model weights were included.

The existing 17-effect workstation configuration was rebuilt from the same
source using its established runtime settings. All 20 native registered
Sound IDs matched the installed module exactly; Piper audition and normal
playback passed in isolated OBS with the existing managed reader. The
standard archive is not a replacement for that local installation's
additional capabilities. Runtime redistribution, independent-host
validation and inference across every engine are not verified by this pass.

## Local Linux speech candidate — 2026-12-19

The exact staged Linux x86_64 package passed the native OBS 32.2.0
verification script in disposable profiles. Whisper ran on CPU at
44.1 and 48 kHz, wrote the recognized speech to a Text (FreeType 2)
source, preserved the dry audio, and recovered after an invalid model
path. Packaged Piper audition and normal text-source playback produced
real PCM without starting a service by hand. Two OBS sources shared one
reader; forced test-worker exit triggered one replacement, a second
speech capture and cleanup of both processes. Settings and explicit
model-library overrides passed.

The archive was compared against the CMake staging tree and verified
with a local SHA-256 receipt. It includes no model weights and does not
replace the expanded installation. Other platforms, a second host and
runtime redistribution are not qualified by this pass.

## Managed reader recovery source preview — 2026-12-17

The Linux OBS 32.2.0 preview driver passed all 36 model-free groups
locally with the machine’s OBS 32.2.0 SDK/runtime at the managed reader
recovery candidate `2b138c6`. In isolated libobs, two TTS sources shared one test-owned
reader, recovered to a single replacement after forced child exit,
produced a second nonzero PCM capture, and reaped both workers.
The zero-capacity planar queue regression passed in the same run.

The exact five-file YAMNet-only test package and corresponding source
archive passed checksum verification. The TTS build is a separate
verification target; neither package includes speech models, a Python
environment, or optional inference runtime packs. Source preview
qualification is not hosted CI confirmation, broad TTS compatibility,
or redistribution clearance for separately provisioned assets.

## Source-preview and shared setup qualification — 2026-12-15

At 9f3a392, [hosted Linux source preview](https://github.com/myrqyry/live-latent-lab.sound/actions/runs/49517630919)
passed all 35 independent model-free test groups, including the
Settings-enabled variant and both Qt-free model-picker configurations.
The workflow's seven-group minimum is only a floor. Binary and exact
corresponding-source archive checksums passed.

A separate fresh local Release build of the Qt-free and Settings-enabled
YAMNet presets passed module registration, conditional shared runtime
preferences, configured/fresh model pickers, quarantine, and public
repository URL checks. The real Qt-free five-file package passed exact
inventory, asset byte comparisons, archive readback and dependency
exclusions. Local libobs pkg-config metadata reports 32.0.1; the
resolved native runtime reports 32.2.0. This is not another pinned
hosted SDK qualification.

The expanded preset's 13 TTS backend entries require their respective
runtime/model assets or explicitly selected cloud provider. Provisioned
managed readers and stem workers have automatic child lifecycle paths;
Edge still resolves its socket service. The no-manual-service product
requirement is not closed. No new model execution, full expanded
acceptance, local installation, OBS restart or redistribution approval
is established by these checks.

## Combined model-setup candidate and local installation — 2026-12-14

Rebuilt the same 17-effect profile as the installed Dec 9 module using
its existing Windows-drive build tree. Prior binary matched the active
installation SHA-256. New candidate at 4beae49 preserved all 20 registered
Sound source IDs, passed isolated filter-link/RAVE mode tests, real
GTCRN download/activation and TTS continuous playback (666667 ns gap).
Installed the verified binary via atomic rename, preserving the old
inode mapped by the live OBS process and retaining the prior binary for
rollback. Post-install isolated libobs load matched all 20 source IDs.
No runtime assets or active scenes changed. New SHA-256:
7759b83a5cd2447589169d08c5679c5701757913b0c3d82247c3801f37cc5c81.
The still-running OBS session retains the prior module until next launch;
desktop reload and full live neural/audio acceptance are not established.
RAVE and streaming RVC model preparation/provisioning remain incomplete.

## Streaming RVC installed-worker discovery — 2026-12-14

The existing local worker was installed but new filters did not populate
any worker fields. RED installed libobs defaults: live/helper/import
missing. GREEN actual staged CMake install now includes the ordinary
native worker; live, library and import defaults all resolve to it, with
no active voice selected. Existing FCPE/retrieval executables are detected
when present. Library roots inherit configured model directories;
explicit shared and per-filter preferences retain priority. Actual staged
worker verified an existing prepared RMVPE package (RVC_PACKAGE_VERIFIED)
using the qualified runtime search path. No CUDA inference, fresh model
conversion, full module installation or OBS restart in this pass.

## Verified GTCRN and native RVC model installer — 2026-12-14

Added an explicit background HTTPS download job with fixed upstream URL,
size and SHA-256 admission, cancellation, atomic no-replace publication,
and verified cache reuse. Uses the configured model library; an existing
selected pinned filename is checked in place. No automatic voice activation.
The property controls offer download, refresh progress, cancel and use.
Progress is manually refreshed, not a continuously updated bar.

RED installed module lacked the installer controls. GREEN isolated libobs
candidate performed a real upstream GTCRN download, selected it explicitly
and reached native engine ready with the pinned Sherpa runtime. The actual
1.26 GB RVC file on the existing external library passed cache admission
without downloading or overwriting it. Direct tests passed cache reuse,
preservation of an invalid existing file, bad-hash rejection and cancellation.
The large RVC network transfer and live CUDA inference were not tested.
Full plugin build, desktop installation and public release remain outstanding.

## Filter model acquisition links — 2026-12-14

Added native OBS URL buttons and third-party model responsibility notices
to GTCRN, native RVC, streaming RVC and RAVE. GTCRN direct upstream
download fetched 535638 bytes and matched the existing SHA-256 admission
pin. The exact RVC GGUF URL returned HTTP 200 with 1260187648 bytes
advertised; no large model download was performed. Streaming RVC and
RAVE links deliberately identify upstream assets rather than claim that
raw weights are directly usable; local preparation/conversion is still
required. RAVE new filters default to managed private worker mode;
legacy explicitly configured sockets and explicit managed selections
retain their behavior.

RED installed module missing five links and managed RAVE default.
GREEN four-effect candidate built against the hash-qualified Sherpa
2.0.4 header and existing runtime; real isolated libobs property test
passed five URL buttons, responsibility notices, RAVE default and
three source creation scenarios (new, legacy socket, explicit managed).
No browser click, full inference suite, automatic download/import,
desktop install or public redistribution qualification was performed.

Run `tests/verify-filter-model-links.sh <built-module> [data-directory]`
on a build containing gtcrn, rvc, rvc_streaming and rave.

## Required service lifecycle acceptance — 2026-12-14

Product requirement from Mat: no user-facing plugin feature may depend
on manually starting or restarting a helper service. Managed child
processes and installer-managed automatically starting services are
acceptable. Optional external endpoints are allowed, not required for
the normal workflow. Preserve explicit model provisioning and cloud
authorization.

Current inspection: Edge still resolves a fixed Unix socket through
`local_socket()` rather than the managed reader pool. On the developer
machine its user service is enabled, running and configured for
on-failure restart; this is not clean-install evidence. The legacy
combined installer explicitly asks the operator to restart unavailable
or outdated TTS services. Managed reader paths already exist for
selected provisioned local engines; legacy external socket fallback
remains. Audit all maintained feature routes and eliminate mandatory
manual service steps; reuse the existing managed-worker lifecycle
where applicable. Verify clean-start synthesis, failure recovery,
and shutdown with no prestarted test worker. This entry records a
requirement and observed gaps, not a completed migration.

## Edge and TikTok chunk prefetch — 2026-12-14

Reproduced the installed OBS source's sequential generation gap with
a 517-byte, two-chunk request against an isolated Edge-compatible
Unix-socket fixture: two 3-second PCM chunks, 1.2-second synthesis
delay per chunk. RED installed module captured a 1200.861399 ms gap
and logged TS_SMOOTHING_THRESHOLD. GREEN current TTS-only candidate
captured 0.666667 ms maximum gap without a timestamp warning.
The cloud path now prefetches one chunk at a time with a joined,
cancellable producer and sample-clock continuity across ready chunks.
A 4.2-second second response yielded a genuine ~1200 ms rebuffer
after the first chunk, explicitly logged rather than backdated.
Stop during a pending second request suppressed stale audio; a new
manual request recovered all 144000 expected 48 kHz capture frames.
Existing text, generated WAV/invalid-input, barge-in policy, TikTok
offline MP3/contract, provider options and retention tests passed.

Reproduce with `tests/verify-tts-prefetch.sh <built-module> [data-dir]
[prefetch|prefetch_slow|prefetch_cancel]`. New module marker:
`SOUND_TTS_PREFETCH_20261214_P517`. The isolated candidate was loaded
in libobs 32.0.1; no live cloud request, listening test, full combined
plugin qualification, desktop installation, or OBS restart was
performed. The separately observed RAVE worker/deadline fault remains
uninvestigated. Gaps between independent speech requests are expected.

## Independent managed Chatterbox Nano CUDA runtime — 2026-12-10

RED actual staged inventory rejected missing Nano launcher. Added
standalone private CPython 3.11.12 package, 91 hash-locked binary
dependencies, fresh upstream Chatterbox 5de7a54 and Perth ff1c8ac
wheels with MIT licenses, and optional independent CMake staging.
Preserved original Perth watermark checkpoint and wheel notices,
including cuSPARSELt's package-root license; no user speech weights
staged. Torch 2.6.0+cu124 CUDA loader closure resolved the packaged
userspace libraries and actual CUDA device. Initial source-only import
failed on missing metadata; upstream wheel builds fixed it. Initial
staged worker import failed on its shared Zonos option modules; staged
those modules and isolated import path. Initial speech test timed out
on cold startup; direct staged synthesis returned 73004 WAV bytes
in 53.8 s. Managed Nano alone now has a bounded 120-second request
deadline. GREEN final installed OBS test: same worker PID across two
sources, three completions, 80608 first capture frames/65100 nonzero,
zero invalid samples or failed requests, actual reference-audio
conditioning and generation controls, playout cancellation/recovery,
last child reaped. No in-flight Torch interruption or real-time
performance claim. Missing asset launcher rejection and provider
options/retention tests passed. Package ~5.8 GiB, Windows build
volume. Full dependency/weight redistribution review, pinned build
backend hashes, independent host, hosted CI, abrupt process failure,
full Sound suite and other GPU/platforms remain unqualified. No model
or native runtime binary committed. See docs/nano-runtime-packaging.md.

## Local-only managed Spectral speech and Vocal Synth — 2026-12-10

RED staged inventory failed on missing launcher. Added optional
local-only pinned source build (voice-synth-lab cc3224b, locked offline
Cargo, no third-party dependency entries), two installed native
renderers, dedicated service and private-interpreter launcher.
Renderer source lacks an explicit redistribution license; CMake
rejects this opt-in in CI and marks the stage local-only. No private
bank, dictionary, model, audio, native binaries or source committed.
TTS and Vocal Synth share the same canonical model root/worker.
GREEN real staged speech: 90480 frames, 67927 nonzero, four completions,
zero failures or bad samples; pitch/speed, explicit approximation,
cancellation/recovery, shared PID and final reaping passed.
Vocal score 28800 frames, lyrics melisma 62880 frames, three completions,
zero bad samples, edit cancellation/recovery/Stop, sharing with the
speech source and final reaping passed. Four actual renderer tests
(including both existing local banks), provider options/retention
passed. Initial managed sharing test raced source activation; fixture
now waits for the plugin's ready activity state. No listening/fidelity
claim. CI rejection confirmed. Runtime package is ~1.3 MiB in
addition to private interpreter. Public distribution licensing,
abrupt nested-process cleanup, alternate host, full Sound suite and
hosted packaging remain outstanding. See docs/spectral-tts.md.

## OBS-managed Scylla source and Voice Explorer — 2026-12-10

RED actual staged source without an external service failed to
start or synthesize. Added private managed generation-specific services,
canonical bundle/design/scratch identity, source model directory and
optional designs/scratch directory settings. Configured Scylla sources
retain service ownership off-program for Explorer use; models load on
first request. The dock selects a configured source, obtains a bounded
route lease on its request thread, and rejects stale generation or
model-route settings and cross-route saved-design Apply. Blank model
directory/no target retains legacy external operation.

GREEN final staged OBS source and dock tests passed for both V2 and
V4, including 6 completed utterances each, 109536/97248 first audio
frames, zero failures/invalid samples, blend/trio/quartet/recipe,
cancellation/recovery, two sources sharing one PID and last child
reaped. Both managed dock tests passed async discovery, real audition
WAV, save, apply without changing text/expression, generation mismatch
rejection, matching source/request PIDs and final reaping. Playback
boundary was isolated with a WAV capture shim; no actual listening
claim. Forced-child-termination scratch regression RED/GREEN: remove
only the allocated private scratch tree, preserving unrelated file;
final real source/dock runs left scratch parent empty. Provider options
and retention tests passed, as did the actual staged legacy external V2
and managed Kokoro/Piper shared-reader regressions. The earlier V4 source test's property
assertion assumed V2 startup; corrected fixture preserved libobs
defaults and deferred source update until the intended generation was
restored. No runtime binaries/models or live user configuration
changed. Full dock collection/export matrix in managed mode, hot
generation switching while rendering, default design directory on a
real OBS profile, sudden host-death cleanup/recovery, full Sound suite,
hosted CI and release licensing remain unqualified.
See docs/scylla-tts.md.

## Relocatable Scylla V2/V4 runtime packs — 2026-12-10

RED staged inventory failed because the launcher was absent. Added
separate pinned source exports, native library digest verification,
eight hash-locked dependencies per generation, preserved license files,
private interpreter launcher and optional CMake packaging.
V2 uses a32552b and LiteRT 2.3.0; V4 uses 2753ac1 and LiteRT 2.2.0.
GREEN actual installed-package tests of both generations resolved
their own LiteRT library and passed trained voice, blend, trio,
quartet, recipes, bounded catalog, cancellation/recovery and real
OBS clocked playback. Six completions each, zero invalid samples or
reported failures; first audio frames 109536/97248 respectively.
V4 blend preparation was slower than V2 (roughly 9–10 s gaps in
the local log), not a real-time performance qualification. The
standalone worker unit run passed two cases and skipped two
model-dependent cases. No weights or runtime binaries committed.
The test explicitly launches the packaged service; OBS automatic
source and Voice Explorer routing remain pending. Native source
rebuild, hosted CI, independent host, redistribution review and
full Sound suite remain unqualified. Nano's existing 6 GB Python/CUDA
environment needs separate provisioning, not a copied virtualenv.
See docs/scylla-tts.md.

## Packaged managed Bark CUDA-hybrid runtime — 2026-12-10

RED staged inventory rejected missing native Bark. Added optional pinned
qualified executable b55fb520, three CUDA 12.9 userspace libraries/EULA,
upstream notices and private-interpreter launcher. Managed Bark sessions
share a dedicated service keyed by canonical model directory, separate
from the general reader; retain existing idle eviction and explicit
legacy external mode. GREEN real staged OBS two Bark sources share one
service; 138208 first audio frames, 124239 nonzero, zero invalid samples.
Switch to Kokoro at the same root reaped Bark and started a distinct
working reader, then final reader reaped. Actual staged launcher
passed cold/warm disconnect cancellation (~20/121 ms), queued
cancellation isolation and real synthesis recovery. Independent Bark-only
configuration, text, options and retention tests passed. No model,
history or runtime binaries committed. Existing SM75 prebuilt binary
reused; CPU package, broader GPU compatibility, abrupt host-death
cleanup, independent host, complete redistribution review, hosted CI
and full Sound suite remain unqualified. See native-bark.md.

## Packaged managed Zonos3 native CUDA runtime — 2026-12-10

RED staged inventory failed because the native server was missing.
Added hash-pinned server, four matching GGML SONAME libraries, source
pins, upstream licenses and CUDA userspace pack/EULA. Zonos can be
configured independently of native Kokoro and Turbo. The shared reader
discovers the user-owned zonos3 model directory, retaining legacy
external mode; packaged native launch no longer adds the developer
CUDA toolkit path. GREEN actual staged OBS speech/streaming test:
83183 first audio frames, 65796 nonzero, three completions, no failures
or invalid samples, generation controls, cancellation/recovery,
shared ONNX Kokoro reader PID and final reader reaping. CUDA closure
resolved all three userspace libraries inside the package. Native
Kokoro/Turbo request-validation, options and retention tests passed.
No model or runtime binaries committed. Prior SM75 server reused;
full steering/reference matrix, source rebuild, other GPU
architectures, abrupt nested-child cleanup, independent host,
distribution licensing, hosted CI and full Sound suite not qualified.
Bark remains separate pending work. See zonos3-tts.md.

## Packaged managed native Kokoro and Chatterbox Turbo — 2026-12-10

RED staged test failed on missing native Turbo library. Added separate
optional audio.cpp db1869d pinned library packs, source-revision
dependency notices and qualified CUDA 12.9 userspace libraries/EULA for
SM75 Kokoro; Turbo CPU configuration needs no CUDA. Reader discovers
the matching user-owned model paths and starts isolated native children.
GREEN real staged OBS Kokoro CUDA and Turbo CPU both completed three
utterances, with clocked playback, generation controls, cancellation,
recovery, shared reader PID with ONNX Kokoro and final reader reaping.
First audio frames 109168/103648 respectively; zero reported failures
and invalid samples. CUDA loader closure resolved cudart/cuBLAS/cuBLASLt
from stage with host driver; Turbo had no CUDA dependencies. Wrong
library digest rejected; CPU-only configuration, native request
validation, options and retention tests passed. Turbo CPU generation
was slower than previous qualification, with an observed 22.7 s
timestamp gap between utterances; no real-time performance claim.
Existing prebuilt C ABI libraries reused, not rebuilt. Source rebuild,
other GPU architectures, full Sound suite, independent-host acceptance,
abrupt nested-child termination and redistribution review outstanding.
No model or runtime binaries committed. See reader-runtime-packaging.md.

## Packaged managed Soprano CPU runtime — 2026-12-10

RED staged inventory failed because codec.cpp server was absent.
Added optional archive-verified v0.1.0 Linux x86_64 CPU runtime extraction
and installation with publisher LICENSE, five isolated shared libraries,
and automatic Soprano discovery in the existing managed model directory.
GREEN real staged OBS Soprano synthesis (67552 first audio frames, 58426
nonzero, three completions, zero failures), options, cancellation/recovery,
shared Kokoro reader PID and final reader reaping passed. Native GGML
resolved from package without LD_LIBRARY_PATH. Extraction inventory,
bad archive digest, repeat verification, tampered pack rejection, options
and retention tests passed. No model or runtime binary committed.
Transitive notices and redistribution review, Vulkan package, nested
child cleanup under abrupt termination, hosted CI, second host and full
Sound suite remain outstanding. See native-codec-cpp.md.

## OBS-managed shared Kokoro/Piper reader — 2026-12-10

RED installed OBS test failed because the model-directory property
was absent. Added worker-thread-only shared reader sessions keyed by
canonical model directory, automatic packaged helper startup, private
socket, generation invalidation on model-directory edits and lease
release to the original route. Blank directory retains external service
compatibility; explicit managed routes never fall back. GREEN real
staged Kokoro/Piper tests in both orders passed, including same PID
across two sources, exactly one startup, real synthesis through each,
surviving source after peer removal, last child reaped, clocked audio
and cancellation. Legacy external staged tests passed for both engines.
Provider policy, four synthesis-options and six retention tests passed.
Parent-process watch added; crash cleanup/recovery, live model-directory
changes, broader GPU/platform/hosted release qualification and full
Sound suite not verified. No binaries, models or user configuration
committed. See [managed reader](docs/reader-runtime-packaging.md#obs-managed-shared-reader).

## Relocatable Kokoro/Piper reader runtime — 2026-12-10

RED installed-package check failed because the reader was absent.
Added build-time uv provisioning of private CPython 3.12.13 and 18
hash-locked wheel dependencies, relative launcher and model-free staged
installation. Inventory check caught optional bundled Piper pronunciation
models and ORT example models; excluded ONNX/GGUF/safetensors assets from
the install. GREEN actual staged worker used its own Python and CPU ORT
with isolated HOME/config/runtime and no developer Python/library paths.
Both Kokoro and Piper real OBS speech tests passed (80864/111312 frames,
clocked output, duplicate suppression, repeat speech, cancellation).
Worker startup is explicit in the test: automatic OBS service ownership
and model directory selection remain outstanding. Publisher notices
retained; full source/redistribution and loader closure review, GPU,
hosted CI, independent host and full Sound suite remain unqualified.
No binaries or models committed. See [reader runtime packaging](docs/reader-runtime-packaging.md).

## Standalone packaged Parakeet and Whisper recognition — 2026-12-10

RED installed-package test failed because MediaPipe was absent.
Reused the project-owned Sight wheel acquisition helper to package
the pinned official MediaPipe 1.2.3 C library with LICENSE/NOTICE,
preserving sibling Sight precedence and explicit saved overrides.
Three extraction tests passed. GREEN actual standalone staged Sound
at 48 kHz recognized speech, routed captions, preserved dry audio,
handled silence, mute, missing model and recovery, and switched
Parakeet -> Whisper -> Parakeet with both model paths preserved.
Whisper/GGML loader closure verified with LD_LIBRARY_PATH unset.
Cold Parakeet startup 18.819 s missed 10 s target; warm loads
526/349 ms, inference 755 ms. Existing qualified Whisper CPU binary
reused, no new runtime or model binaries committed. Hosted acquisition,
cross-plugin coexistence with independent copies, GPU and full Sound
suite remain unqualified. MediaPipe metrics/consent review remains a
release gate. See [speech runtime packaging](docs/stt-runtime-packaging.md).

## Portable CREPE and Neural Resonator CPU workers — 2026-12-10

RED staged package test failed because ORT was absent and the worker
used a developer path. Added shared opt-in official Linux x86_64 ORT
1.17.1 CPU pack with exact library/notices checks and sibling $ORIGIN
resolution. Existing explicit SDK builds remain developer-only; CPU
package does not advertise CUDA. GREEN both actual installed workers
resolved local ORT without LD_LIBRARY_PATH or manual helper paths;
CREPE at 44.1/48 kHz, Resonator 48 kHz, both core tests and 12 real
export parity cases passed. Neither ORT nor model weights enter the OBS
module or repository. Hosted acquisition, CUDA pack, second-host and
complete Sound suite remain unqualified. See
[worker runtime packaging](docs/worker-ort-packaging.md).

## OBS-managed MeanVC2 helper — 2026-12-10

Added normal model/reference WAV selection and automatic packaged helper
startup through the existing private worker lifecycle. RED installed OBS
test failed because managed properties/status did not exist. GREEN:
actual managed conversion 281280 of 285600 input frames at 48 kHz,
RMS 0.134244, peak 0.890577; child reaped on clearing model. Invalid
reference, cold startup cancellation, external-socket conversion,
absent-service silence, occupied-socket refusal, WAV parser unit and
ASan/UBSan, shared worker lifecycle and CLI paths passed.
Reference decoding is limited to PCM16 mono/stereo WAV, 8–48 kHz,
120 seconds, bounded local read and no recording output. Existing
48 kHz OBS audio requirement retained. No new external dependencies,
models or audio files added. Full Sound suite, actual microphone
latency, crash-directory cleanup and broader platform support unqualified.
See [MeanVC2 qualification](docs/meanvc2-qualification.md).

## MeanVC2 packaged native runtime — 2026-12-10

RED installed-package test failed because the helper was absent. Added
builder-owned pinned audio.cpp runtime provisioning and CMake installation
of the helper, sibling C ABI library and upstream dependency notices.
Built audio.cpp 26b8927 from source with deployment model specs,
MeanVC2-only composite and non-native CPU flags (AVX2/FMA/F16C).
GREEN actual staged runtime resolved from the package without
LD_LIBRARY_PATH; OBS module remained free of audio.cpp/GGML dependencies.
Real GGUF conversion yielded 281280 of 285600 input frames at 48 kHz,
RMS 0.132621, peak 0.92535; registry, absent-service silence and occupied
socket refusal passed. No model or recording staged. Automatic sidecar
launch/reference selection, hosted CI acquisition, complete licensing
review and second-host testing remain outstanding. No runtime binary
committed or public release authorized.

# Candidate status

## MeanVC2 qualification — 2026-12-10

Restored the missing isolated sidecar/OBS integration test and aligned the
voice CLI's MeanVC2 preflight with its explicit runtime, checkpoint, source
and reference paths. Path admission regression passed. The first real run
found that the existing slim stem runtime omitted MeanVC2; a separately
built CPU MeanVC2 runtime then passed the full two-process bridge check,
including missing-sidecar silence and occupied socket refusal. Actual OBS
output: 281280 frames, 5.86 seconds, RMS 0.130621, peak 0.937957.
No runtime, checkpoint or audio fixture was committed. The effect remains
experimental; the complete Sound suite and other platforms were not
requalified. See [reproduction and scope](docs/meanvc2-qualification.md).

## Current development checkpoint — 2026-12-05

The current public source-preview scope remains the smaller YAMNet
candidate with a separately documented expanded Linux build. The
historical Mic DSP import below predates its move to HyperDSP.
Experimental native DAC44 and streaming RVC are explicit build
selections, not part of the baseline release.

- DAC44: optional cropped decoder, device-resident partial encoder and
  compact CUDA arena. Four matched combined-model trials passed, with
  28.92 → 23.94 ms median processing versus crop-only. Four subsequent
  resident-XL mixed arena trials passed, 1,108 audio hops, no observed
  warp fallback or audio faults; 920 MiB helper VRAM versus 1,220–1,240
  MiB default. Eight configured DAC44 CTests and four trace parser tests
  passed. Exact tested encoder codes and crop-only vs combined helper
  PCM; original vs cropped decoder is not bit-identical. Forced deadline
  and worker termination retain aligned dry. One earlier longer Sight
  failure remains unresolved. See [DAC44 setup](docs/native-dac44-filter.md)
  and [compact arena evidence](docs/dac44-compact-arena.md).
- Streaming RVC: independent RVS1 native worker/filter, fixed 450 ms
  host delay, verified local v2 F0 32/40/48 kHz packages and optional
  fixed-context encoder/session dimensions. Actual native CUDA and
  isolated OBS checks are documented in
  [streaming OBS](docs/rvc-streaming-obs.md),
  [voice packages](docs/rvc-streaming-multirate.md),
  [static encoder](docs/rvc-streaming-static-encoder.md) and
  [session shapes](docs/rvc-streaming-session-shapes.md).
  Device-resident bridge remains experimental and did not establish
  consistent timing improvement. Uncommitted research is not part of
  this checkpoint.
- Shared cold GPU admission, explicit recovery, classified faults and
  optional audio-priority/pressure cadence are development capabilities;
  see [contention qualification](docs/sight-sound-contention-qualification.md).
  Neither cross-process admission nor short mixed runs guarantee all
  GPU workloads meet deadlines.

No promotion of defaults, full current-revision plugin suite,
clean-machine package certification, broad redistribution clearance,
new installer or production release. The entries below are dated
historical evidence, not claims that all old builds remain installed.

## Historical candidate status

Initial Linux public-linux profile selects Mic DSP and YAMNet only. The
combined module was freshly built, staged and exercised by actual libobs.
The two intended registrations matched; actual mic DSP and native
classification at 44.1 and 48 kHz, stale expiry and invalid-model fallback
passed. The empty quarantine remains separately available.

Next: portable local TTS worker provisioning, then independently qualify
STT, speech-to-speech, shared signals and delayed-live stems. No feature
is promoted based solely on imported code or an earlier build receipt.
The current profile still requires a user-supplied YAMNet model and native
MediaPipe runtime. Clean-machine acceptance and distribution rights remain open.

## Expanded profile qualification

Source unchanged from initial imported runtime. Exact staged module SHA256:
4cf943f1632a7c6e86dfebc98518794483ad83bc953a9711bf130a4a5247f01c
(marker SOUND_STEM_LIVE_CANDIDATE_d7abd7732a8205f0).

- All nine expected source/filter registrations and no quarantined IDs.
- Mic DSP, YAMNet at both rates, actual CUDA HTDemucs at fixed 12-second
  delay and fail-closed silence passed.
- Actual Piper, Kokoro, Chatterbox Nano, TikTok and Edge speech, unified
  switching, retention, 673-byte playback and native options passed.
- Both Whisper rates and native Parakeet inference passed. Parakeet
  48 kHz passed; 44.1 kHz initially failed the aggregate check despite
  successful inference and backend switching. The original tail-only
  failure log did not retain the lifecycle assertion result. Identical
  44.1 kHz rerun against the same binary passed, including lifecycle.
  Cause unresolved: do not treat retry as a fix or claim a clean full run.
- Native Nemotron and both OBS rates passed independently on the exact
  same binary, including partial updates, final captions, missing-model
  recovery and switching to/from Whisper at 48 kHz.
- Direct Nemotron-to-Piper relay passed all ten behavior checks;
  independent native OBS client signal test passed all twelve checks
  with actual speech, YAMNet scores and default cloud refusal.

All feature groups have passing observations on the same binary, but
the complete uninterrupted suite did not pass. Keep expanded profile
opt-in until the intermittent Parakeet failure is understood and a clean
full run is obtained. The simpler public-linux profile remains available.
The restored test harness requires explicit asset paths and now prints
lifecycle assertions even if the final 40 lines omit them. No runtime
implementation or installed OBS plugin changed.

The exact staged binary and raw diagnostic logs are retained locally
under the ignored build-public-combined directory, not in Git. No
public release, worker provisioning, clean-machine verification or
redistribution approval is implied.

## Native TikTok client

Supersedes the earlier localhost-proxy TikTok transport. Both dedicated and
unified sources use native libcurl HTTPS to the existing third-party Ottsy
endpoint; base64 MPEG decoding, mono float PCM conversion and clocked OBS
playout happen in the plugin. No Python server, localhost port 8790,
FFmpeg executable or temporary audio files are needed for this backend.
FFmpeg shared development/runtime libraries are required for TTS builds.
Cloud transcript consent, cancellation, voice selection and fail-closed
behavior are retained. Cloud availability is not guaranteed.

Verified on Linux with actual remote synthesis: dedicated source produced
96,738 nonzero OBS samples, 2.5 seconds of playback, no bad samples. A
connect/execve trace confirmed HTTPS port 443 and no port 8790 connection
or FFmpeg/Python child. Expanded module registered all nine sources and
passed the real unified five-backend switching/cancellation test. Offline
MP3/JSON validation, UTF-8 chunk boundaries, existing WAV/text regressions,
and empty quarantine passed. The complete unrelated STT/stem acceptance
suite was not rerun for this change; its previous intermittent Parakeet
failure remains open. No live installation or public publication.

## Single TTS source for public release

Supersedes the earlier nine-registration profile. The expanded candidate now
registers exactly five sources/filters. The four development-only TTS source
IDs are no longer registered, and their specialized callbacks and signal
discovery aliases are removed. All five engines live inside LLL.sound TTS.
No migration or hidden legacy registration is provided for the experimental
standalone IDs. The private development repository remains the historical
reference.

The registration regression failed against the old nine-entry binary and
passed against the new five-entry binary. Individual real OBS playback
checks passed through the single source for Piper (including monitored text,
deduplication and cancellation), Kokoro, Chatterbox and native TikTok.
After removal of the last obsolete property fallback, the final expanded
binary passed the seven-switch five-backend real playback sequence,
cancellation/recovery and independent signal-client end-to-end test
(including native Nemotron, YAMNet, Piper and cloud consent). The empty
quarantine also passed. The entire STT/stem qualification was not rerun.

## STT live-tuning lifecycle candidate (2026-11-22)

The expanded candidate now separates model/runtime setting changes from live
capture and caption tuning. Energy threshold, silence/maximum phrase timing,
caption hold and target, initial Whisper prompt, and muted-audio policy update
the worker's settings without tearing down the loaded STT model. Backend,
model/runtime paths, language and other session parameters still take the
existing fail-closed reload path. A dedicated zero-model C++ policy regression
test runs within the STT aggregate verification script.

Evidence on the unchanged historical staged module: the newly added real-OBS
hot-update assertion failed at 48 kHz (SOUND_STT_HOT_UPDATE_STABLE=0) while
recognition, caption routing and baseline lifecycle checks passed. The freshly
built expanded module passed the same actual Whisper/JFK fixture and OBS
lifecycle harness at both 48 kHz and 44.1 kHz, each with
SOUND_STT_HOT_UPDATE_STABLE=1, SOUND_STT_REAL pass=1, and missing-model
recovery. The standalone config-policy test and existing STT capture test
passed; expanded module built; zero-effect quarantine/registration check
passed. These tests used temporary/ignored staging, without replacing the
installed OBS plugin or changing the old qualified stage.

This is narrowly verified Whisper hot-tuning behavior, **not** the complete
expanded-profile acceptance suite. Parakeet's intermittent 44.1 kHz issue,
Nemotron model-backed hot tuning, sustained live OBS use, and clean-machine
qualification were not revalidated by this pass. Keep expanded features
opt-in and maintain all existing release/distribution gates.

## Shared neural audio worker wakeups (2026-11-27)

The Linux STT eventfd mechanism now lives in `framework/rt_wake.hpp`;
STT retains its compatible alias. DDSP, native RVC and buffered stems
signal their workers after queued input reaches a useful processing
threshold (one DDSP hop, at least one RVC hop, or one stem window).
Shutdown and pipeline faults also signal; DDSP settings corrections wake
its initial model retry. A bounded 100 ms watchdog remains in the newly
converted workers. The existing queue ownership, fixed delays and failure
policies are unchanged; this is not automatic fault recovery.

The standalone wake/readiness test covers notification races, timeouts,
stereo queue handoffs and threshold readiness at 44.1/48 kHz, and is wired
into CI. The final staged seven-effect build passed the 36-second real
Whisper/DDSP/CUDA RVC chain: 3,600 callbacks per filter, zero observed
allocator/lock/wait violations, 1,800 DDSP hops, 70 RVC hops and zero STT
drops. Dispatch p99 was 0.866 ms and maximum 6.235 ms, with no 10 ms
overruns in that run. An earlier per-packet notification prototype had
three wall-time overruns; the threshold-gated implementation supersedes it.
These observations are not a controlled before/after benchmark or a
guarantee against scheduler preemption.
Final 44.1 kHz isolated real-model DDSP and RVC tests also passed
(595 and 16 hops respectively); the affected model-free transport and
wake tests passed again.

Actual CUDA HTDemucs with a synthetic stereo speech/tone fixture passed
the 24-second libobs acceptance test: 1,152,000 frames, correct initial
silence, distinct stereo vocal output, and 2,400 measured callbacks with
zero allocation/free/lock/wait violations. The earlier weak-vocal music
fixture missed the existing energy thresholds both before and after the
first wake change, with identical measured audio energies. The fixture
was replaced, not the acceptance thresholds.

### Remaining wake migration (2026-11-27)

YAMNet, DeepFilter and live SAME-S now use the same Linux eventfd
implementation, completing the seven targeted worker paths. YAMNet
notifies on capture publication/overflow and shutdown. DeepFilter
notifies for a complete 480-sample chunk or an acknowledged generation
awaiting worker reset, as well as model changes and shutdown.
Live SAME-S notifies on input, invalidation and local cancellation,
retaining a 20 ms watchdog for externally removed/disabled input and
the existing two-second stalled-input policy. Non-eventfd builds retain
bounded polling; that alternative header path is exercised in CI, but
native Windows/macOS builds were not qualified.

Verification on yuzu-mint:
- Real pinned MediaPipe/YAMNet at 44.1 and 48 kHz: classification,
  unchanged stereo dry, 521-class signal catalog, missing-model behavior,
  stale expiry, zero drops. 828 instrumented callbacks, zero observed
  allocator/free/lock/wait violations.
- DeepFilter actual ONNX Runtime transport with deterministic gain-model
  fixtures: model reload, recovery and callback tests passed; 82 measured
  callbacks, zero violations. This is not trained-model quality evidence.
- Live SAME-S real CUDA model: both sample rates, stall/restart, and
  40-second soak passed (106 blocks, zero drops/underruns on soak).
  Competing generation initially missed its completion deadline despite
  uninterrupted live output; pre-change baseline and unchanged post-change
  repeat passed. Repeat produced 37 blocks, zero drops/underruns and a
  completed competing job. Cause remains unresolved; do not claim this
  is a fixed regression or a controlled performance comparison.
- Across the new SAME-S runs, callback probes observed no allocations,
  frees, locks or waits, and no callback exceeded 10 ms.
- Shared wake, generation-readiness and transport tests passed; the
  fallback polling header was compiled/exercised separately on Linux.
  Seven-effect staged build SHA256:
  36786fb1d6142db21acfa1c27855ef92a72687aaff4ed1d0821a8d4b1db4bb98.
  DeepFilter was built and tested separately.

The system partition was almost full and other OBS processes were
running; existing runtime directories were reused in the isolated
staging tree. No user profile changes or release promotion. Full expanded
release acceptance remains outstanding.

## DDSP generation-tagged recovery (2026-11-27)

The worker and callback now exchange generation acknowledgements before
discarding their respective SPSC queues. The dry delay line never
resets after activation; the wet timeline starts a fresh 200 ms prefill
against the current capture position and ramps in over 10 ms. Obsolete
worker results cannot enter the newly acknowledged generation. On a
fault, the transition to dry retains the prior immediate-fallback
behavior (not guaranteed clickless).

Model/runtime changes are now live, including correction after a bad
initial load. Worker faults use 250/500/1000 ms backoff and rebuild the
native runtime, all decoders, analysis, synthesis and resampler state.
Three failed/repeated recovery attempts exhaust the budget; 1500
successful hops replenish it. Explicit Retry models or changed paths
reset the budget. Initial configuration errors do not auto-retry.
The existing status procedure is preserved and a separate
sound_ddsp_recovery_v1 reports cumulative automatic retries.

Verified on yuzu-mint, staged seven-effect Linux module SHA256:
866b6840d7bc2d019068e1dc66c671bd51df9e6a41ad136ad235a8ca2dd1fe14.

- Model-free recovery tests cover both rates, in-flight obsolete
  results with deterministic thread barriers, repeated invalidation,
  sample-level alignment with uneven packets and retry-budget policy.
  Allocation guards and UBSan passed. TSan failed to initialize on
  this host (unexpected memory mapping), not a race-detector pass.
- Full DDSP verification passed with the actual pinned CPU LiteRT
  models and Linux callback probe enabled: both rates, existing
  timbre/morph/pitch/dry/silence behavior, real burst-induced fault
  recovery (one retry at each rate), live invalid/valid model reload,
  initial invalid path correction, three retries followed by dry
  fallback on the fourth forced fault and manual Retry models recovery.
  The instrumented callback tests passed their allocation/free/lock/
  wait assertions. No test threshold was relaxed.
- Concurrent real Whisper/DDSP/CUDA RVC chain passed all 3600 packets
  with zero STT drops, 1800 DDSP hops, 70 RVC hops and zero observed
  callback allocation/free/lock/wait violations. Dispatch p99 was
  1.249 ms; two packets exceeded 10 ms wall time (maximum 31.127 ms).
  Callback CPU maxima were below 30 microseconds, consistent with
  scheduler interference rather than measured blocking in the callbacks.
  This is not proof of a hard real-time deadline guarantee.
- Existing model-free wet-block, RVC-window, stem pipeline, wake and
  DeepFilter transport tests passed. This does not qualify recovery in
  RVC or stems; their longer windows and failure policies differ.

## Native RVC generation recovery (2026-11-27)

DDSP and RVC now share the same generation-tagged fixed-delay mono-wet
transport. RVC retains its 1500 ms delayed stereo dry, 750 ms first
capture, 500 ms hops, existing crop and SOLA behavior. Wake readiness
now uses the actual first-window threshold and resets on recovery.
The child, window and SOLA history are rebuilt on faults or settings
revision; old output is discarded before the fresh wet prefill.
The helper's cold-transfer path can warm up while the audio generation
is faulted, but both cold and live IPC observe cancellation and revision.
The previous child is reaped before releasing the exclusive CUDA slot.
Voice/runtime/checkpoint/index/speaker settings now reload live; the
legacy ONNX guard is retained. Automatic retries use the existing
worker-owned budget, replenished after 60 successful hops; Retry models
or changed paths reset the budget. After 30 s without input the worker
releases its session and waits for actual audio activity.

Verified on yuzu-mint using staged seven-effect Linux build SHA256:
530da26d9be68158e4413e9c63f2a584ac1db0b28a7875d7ad761434a296d54d.

- Model-free RVC recovery at both rates with uneven packets, exact dry
  alignment, new capture origin, old result rejection, superseded restart,
  and the correct first and subsequent wake thresholds. Allocation guards
  and UBSan passed. DDSP recovery, pipeline, wet-block, RVC window and
  wake tests passed after extracting the common transport.
- Real CUDA RVC ordinary OBS audio at both 44.1 and 48 kHz passed
  (16 hops each). 48 kHz live helper-path reload passed (44 hops);
  the pre-change binary failed the same fallback test. Actual isolated
  child crash recovered on the first retry (33 hops). Actual 30-second
  idle/resume recovered without consuming a retry (34 hops).
- Missing-helper safety and legacy ONNX guard with valid native
  assets passed; neither allowed unintended wet output. DDSP real
  48 kHz hot reload on the shared transport passed (177 hops).
- RVC probe runs across ordinary conversion, reload, crash, idle and
  legacy guard measured 11,400 callbacks, zero observed allocator/free/
  lock/wait violations and no callback above 10 ms. These are targeted
  observed results, not a hard-real-time guarantee.

Limitations: recovery runtime tests use the pinned packaged CUDA model
at 48 kHz, not every custom checkpoint/index/speaker permutation.
RVC retry exhaustion shares the unit-tested policy but was not
independently forced through four GPU crashes. The 1500 ms dry delay
is measured in received samples, not absolute time across source gaps;
pre-gap dry history is retained. Fault transition is not guaranteed
clickless. Entire native helper protocol wrapper and full expanded
release acceptance were not rerun in this pass. No installation or
publication. System disk remains critically full; existing runtime
assets reused in isolated staging.

## YAMNet generation recovery (2026-11-27)

The native MediaPipe classifier now uses an acknowledged capture epoch.
The callback remains bit-preserving pass-through and does not block,
allocate or touch model state. Old ring data is discarded only by the
consumer after acknowledgement; the resampler, partial classification
window and classifier are rebuilt on the worker. Published labels and
per-category scores are invalidated immediately on overflow or settings
change. The category inventory remains discoverable after ordinary expiry
but is invalidated on reload/fault. Existing procedure signatures and
cumulative window/drop counters are retained.

Model, runtime and delegate reload live. Runtime failures receive the
shared three-attempt bounded retry policy; 30 successful classifications
replenish the budget. Invalid initial configuration requires correction.
Retry models explicitly resets the budget; sound_yamnet_recovery_v1
reports cumulative automatic retries. Explicit GPU selection retains
its no-fallback contract; Auto retains GPU-then-CPU behavior.

Verified on yuzu-mint with the pinned native MediaPipe and YAMNet CPU
assets. Final staged seven-effect module SHA256:
456fc354352301f633fad6d625162c60e3dbe60f5edd19c58194402f417ccdb4.

- The previous module failed the live model-path regression: an obsolete
  Sine wave score was still available. The new module rejects the old
  top label and per-category score and resumes on fresh input.
- Full isolated YAMNet-only public Linux runner passed, including exact
  registry, ordinary inference at both rates, both-rate live reload
  and forced overflow recovery, four successive overloads (three
  retries then unavailable), manual retry and initial bad-path
  correction. Native classifier and resampler used actual model assets.
- Final public-profile probe measured 15303 callbacks across those
  scenarios, zero observed allocation/free/lock/wait violations and
  no callback above 10 ms (largest observed 6.248 ms). An earlier
  combined-build ordinary 48 kHz run had one 10.641 ms wall-time
  callback despite a 28.053 microsecond CPU maximum. This is not a
  hard-real-time guarantee.
- Explicit GPU failure preserved dry on this host in the combined
  build before the final snapshot-read tightening. GPU recovery is not
  qualified. Ring, classifier capture, wake, DDSP/RVC recovery and
  DeepFilter transport regressions passed; capture UBSan passed.
- The final snapshot reads one capture epoch for consistent availability
  and status. A stale result is not a valid new-generation result.

Remaining: native-library crash containment, concurrent classifier
instances, real microphone/hardware-clock behavior and full expanded
release qualification are not established. No installation/publication.
The system partition is still critically full; reused staged runtimes.

## HTDemucs generation recovery (2026-11-27)

The live stem filter now uses an acknowledged stereo capture/output
generation. Every restart starts a fresh 12 s silent prefill, clears
obsolete queued input and output using their respective consumer
cursors, and never emits dry music. Changing the selected stem or
socket invalidates the old generation. The client reconnects to the
user-owned external sidecar with three bounded attempts, reset after
four healthy eight-second windows or explicit Retry worker/settings
changes. No sidecar process ownership was added. Requests use a single
12 s transfer cap, 20 ms nonblocking poll/cancellation checks and a
worker-reused response buffer; the existing four-second audio deadline
still governs output. A canceled socket cannot cancel a model call
already executing inside the external sidecar.

Verified combined seven-effect staged module SHA256:
4e9a3e241bf1c96fbfcb5e1bacbb95738620a2113ad7238352203dede65be859.

- Model-free generation transport at 44.1/48 kHz passed exact silent
  prefill, distinct stereo wet, queue discard and old-result rejection.
  UBSan, existing stem pipeline, shared wake and DDSP/RVC recovery
  tests passed. Socket protocol and stalled-peer cancellation passed.
- Isolated stem-only build/registration and all eight Python sidecar
  contract tests passed via tests/verify-stem-live.sh (without model).
- Actual libobs transport integration using a deterministic TEST ONLY
  protocol peer passed both same-socket automatic recovery (one retry,
  three windows, zero energy in first 20 s) and socket settings reload
  (zero energy during fault and fresh 12 s prefill, two new windows).
  These are not model-inference tests. 8,200 measured callbacks in
  these two cases, zero observed allocations/frees/locks/waits or
  >10 ms callbacks. The separate reproducibility wrapper is
  tests/verify-stem-recovery-obs.sh (syntax checked; equivalent
  individual commands executed). An unavailable real endpoint also
  produced all-zero audio for 14 s (1,400 instrumented callbacks).
- Real CUDA HTDemucs FP32, shifts 0, overlap .1, segment 4: initial
  settings-reload run produced valid wet after recovery, with zero
  energy during fault and prefill, but later 4.819 s separation
  missed the four-second audio deadline. Same-socket repeat reconnected
  and emitted real separated audio (3.417 s window), then muted on
  an 8.642 s window. Subsequent settings-reload and normal runs
  failed sustained wet acceptance under current load; logged
  10.860, 6.191, 4.658 and 4.104 s windows. Late replies were
  rejected/canceled. No timing thresholds relaxed.
- Across the four real-model runs (15,500 callbacks), zero observed
  callback allocations/frees/locks/waits; one wall-time callback
  29.627 ms, corresponding run CPU maximum 21.220 microseconds.
  Multiple existing OBS processes were active; not interrupted.
  No controlled before/after performance comparison.

Qualification boundary: generation recovery and reconnect transport
are verified; sustained real CUDA recovery and normal playback are
NOT qualified by this pass. Retry exhaustion for the actual stem
worker, native model latency under contention and hardware-clock
behavior remain to be qualified. No install or publication.

## Resident in-memory HTDemucs (2026-11-27)

Added explicit `--backend resident` to the external sidecar. The file
adapter remains the compatibility default; no automatic fallback,
download, runtime installation or service change. The new backend
loads the exact local 955717e8-8726e21a.th model (full SHA256 checked),
validates the bag, source names and sample geometry, and requires
audio-separator 0.47.0. The observed runtime was torch 2.14.1+cu130.
One model stays on the selected device; input/output PCM16-equivalent
conversion, .9 per-stem peak limit and resampling preserve the reference
signal policy without file serialization. Named stem mapping avoids
assuming library-specific source indexes. Protocol v1, 8-second
windows, 12-second silent prefill and four-second deadline unchanged.

Evidence on local CUDA FP32, shifts 0, overlap .1, segment 4, after
closing existing OBS processes:
- A/B direct inference used two different 48 kHz synthetic stereo
  speech/tone windows, one converted 44.1 kHz window and 44.1 kHz
  silence. Four named stems checked separately. All passed unchanged
  numeric thresholds; maximum difference .0000351, RMS differences
  below 6e-7, silence exactly zero. Model object and first CUDA
  parameter address stable over warmup and all four requests.
  First run medians 1.128 s file versus .360 s resident (3.13x);
  resident model load .278 s, warmup .372 s; peak PyTorch CUDA
  allocated tensor memory 385.3 MiB (not total VRAM).
- Final code A/B repeated after asset ambiguity and effective segment
  guards; all four cases passed again.
- Closed-OBS file baseline live acceptance passed (1.350/1.152 s
  windows). Resident sidecar passed actual libobs normal playback,
  automatic same-socket recovery (one retry, three windows, zero
  initial 20 s energy), and socket settings reload (zero fault and
  fresh prefill energy, two new windows). Resident live processing
  .382-.492 s across nine requests after warmup; one canceled
  response at test teardown logged BrokenPipe as expected. Model
  load counter stayed 1 across 10 windows including warmup.
  10,600 instrumented callbacks across these three runs: zero observed
  allocations/frees/locks/waits or >10 ms callbacks; maximum wall
  36.317 microseconds. The OBS stage was unchanged c9de836, SHA256
  4e9a3e241bf1c96fbfcb5e1bacbb95738620a2113ad7238352203dede65be859.
- Red tests failed before implementation. Final 12 Python tests passed,
  including PCM16 parity against libsndfile, stable named stereo
  ordering at both rates, missing/invalid/nonfinite outputs, and
  actual resident socket protocol with temp-directory/file writes
  prohibited. Stem-only wrapper/registration passed with the first
  11 tests; final twelfth test executed separately. Runner accepts
  STEM_VERIFY_BACKEND=resident; equivalent real OBS cases executed
  with existing isolated combined stage (not full expanded release).
  Reproducible direct test: tests/verify-stem-resident-model.py.

Scope: the real recovery qualification gap from the previous pass is
closed for this particular local FP32 configuration under reduced
desktop load. CPU, autocast, other quality settings, sustained music
quality, multi-client contention, long-run VRAM residency, retry
exhaustion and clean-host qualification remain open. No latency
reduction claim, no cross-window overlap-add/fanout or GPU governor.
No installation or push. System drive now has about 18 GiB free
after the user's requested cache/backup cleanup.

Next: shared multistem fanout/overlap-add and measured DSP optimization;
preserve original roadmap and real-time callback contract.

## STT event-driven worker wakeups (2026-11-22)

Replaced the STT worker's 4 ms empty-queue polling with a Linux nonblocking
eventfd wakeup. The real-time audio callback only increments a lock-free
sequence and writes an eventfd notification if the worker is parked (no
mutex or allocation). Control changes, filter attach/detach, mute epochs,
capture overflow, and shutdown also wake the worker. The consumer snapshots
the sequence before checking the queue and rechecks it before parking so
a notification cannot be lost between the empty check and the wait.
Timed wakes are retained for finalizing an utterance after a stopped audio
source and for clearing caption-hold expirations.

A new standalone test exercises no-data timed waits, notification-before-
wait races, sleeping worker wakeup, burst coalescing, indefinite shutdown
wake, and 5,000 SPSC queue handoffs. It passes and is wired into
the combined STT verification script. Existing STT config-policy and
capture tests pass, and the expanded module builds successfully.

Real isolated libobs/Whisper integration against the *restaged final build*
passed at both 48 kHz and 44.1 kHz: hot updates preserved captions,
speech-only fragments finalized after the source stopped emitting audio,
muting and disabling still blocked transcription, invalid models failed
closed, and model recovery succeeded. The zero-effect quarantine build
and module-registration test also passed. No user OBS installation changed.

The heavy-model tests are **not clean qualifications**. Parakeet at 44.1 kHz
and Nemotron at 48 kHz each missed the harness's initial ten-second
ready-status window (ready=0, overall test exit=1). Both later successfully
recognized speech; Parakeet passed the new stopped-source/hot-update
checks and its return switch from Whisper, while Nemotron passed streaming
partial updates and its Whisper switch. This is consistent with a slow or
intermittent initial readiness path, but the cause has not been isolated;
do not label either test green or the pre-existing Parakeet lifecycle
issue resolved. Full expanded qualification, measured worst-case callback
latency/idle-CPU improvement, installed OBS behavior, and clean-machine
acceptance remain unverified. Expanded features stay opt-in.

## STT cold-start readiness investigation (2026-11-22)

Investigated the expanded STT harness's false initial-readiness verdict
with exact model/runtime evidence. Hugging Face identifies
`litert-community/parakeet-tdt-0.6b-v3` as a LiteRT-LM/MediaPipe
`.litertlm` ASR asset; Nemotron's `nvidia/nemotron-3.5-asr-streaming-0.6b`
is a distinct native GGUF-backed streaming ASR path in this project.
The upstream LiteRT-LM documentation explicitly notes multi-second
synchronous model initialization; this is not evidence that Sound's own
startup necessarily meets a particular latency budget.

Added actual per-model wall-clock initialization telemetry to the worker,
plus a startup status/latency record in the libobs harnesses. The baseline
Parakeet 44.1 kHz run read `status=loading` at 10,030 ms (ready=0),
then recorded a **successful 12,625 ms model load**; the rest of the
actual recognition, hot-update, stopped-source finalization, invalid
model/recovery, and Whisper/Parakeet switching all succeeded. Subsequent
model reloads in that process measured 516 and 355 ms. The old harness
reported overall pass=0 solely because the initial 10-second wait elapsed
before the first successful load.

Functional Parakeet readiness now has an explicit measured 20-second
ceiling in the real-OBS harness, while its **original 10-second startup
performance target remains separately reported** as `within_10s`.
The subsequent Parakeet run reached ready after 561 ms and passed the
full 44.1 kHz real OBS test (including the newly-added stopped-source
check and both backend switches). The warm run must NOT be treated as
proof that cold-start latency improved or that the intermittent Parakeet
44.1 kHz lifecycle problem is eliminated.

Nemotron at 48 kHz was not reproducibly slow: a separately instrumented
run loaded in 5,990 ms, reached ready in 5,998 ms under the **unchanged**
10-second timeout, and passed the real OBS streaming/partial captions,
invalid-model recovery, and Whisper/Nemotron round-trip test. The
earlier 10-second initial-readiness miss still requires reproducible
controlled cold-start timing before attributing a definitive cause.
No model, backend, loader, installed OBS plugin, or remote repository
was modified during this investigation.

## Hardware-adaptive Nemotron inference (2026-11-22)

Removed the Sound-specific CPU-only barrier on the native streaming Nemotron
GGUF integration. The runtime CMake build now enables CUDA automatically
when a usable CUDA compiler is detected, or builds CPU-only when CUDA is
unavailable/disabled. CPU-only builds remain supported with
`-DSOUND_NEMOTRON_CUDA=OFF`. Runtime selection defaults to the upstream
`TRANSCRIBE_BACKEND_AUTO`, with explicit `cpu` and `cuda` choices
in OBS; explicit CUDA does not silently return CPU. A v2 runtime entrypoint
adds device selection and reports the actual backend without changing the
original ABI-1 entrypoints. On automatic initialization/stream-start failure,
Sound retries the CPU path once. The old CPU runtime still opens under
automatic mode. The arbitrary 12-thread CPU setting ceiling is replaced
by the machine's reported hardware-concurrency limit.

**Build evidence:** pinned `transcribe.cpp` version 0.4.1,
NVIDIA RTX 2070 SUPER (compute capability 7.5), CUDA 12.0, GCC 12,
`CMAKE_CUDA_ARCHITECTURES=75`, `GGML_CUDA_FA=OFF`,
`GGML_CUDA_NCCL=OFF`. The isolated 140 MiB CUDA shared runtime linked
and exposed only `sound_nemotron_*` native symbols (no exported GGML or
transcribe engine symbols). The CPU variant also built.

**Real model evidence:** the existing 533.4 MiB Q5_K_M Nemotron model
loaded on **CUDA0** and passed the native streaming fixture twice, with
encoder right-context settings 0, 6 and 13; it returned the expected
recognition text. Native fixture processing measured **555–717 ms on CUDA**
vs **1790–1812 ms on CPU** in the independent measured runs (not
end-to-end OBS latency). Auto chose CUDA0 on this machine, explicit CPU
on the CUDA-enabled runtime chose CPU, and a CPU-only runtime rejected
an explicit CUDA selection. These measurements are machine-/cache-specific.

**Actual OBS:** isolated staged plugin and CUDA runtime together, no
custom runtime override in the test, explicit CUDA selected in the real
OBS filter. At **48 kHz**: `SOUND_STT_NEMOTRON_LIVE pass=1`,
`SOUND_STT_LIFECYCLE off=1 missing=1 recovered=1`,
`SOUND_STT_NEMOTRON_SWITCH whisper=1 saved=1 returned=1 invalidated=1`,
`SOUND_STT_REAL pass=1`, ready in **483 ms** and actual device **CUDA0**.
At **44.1 kHz**: real streaming `pass=1`, lifecycle off/missing/recovered
all 1, `SOUND_STT_REAL pass=1`, ready in **462 ms** and actual device
**CUDA0**. Both rates preserved unchanged audio and caption routing.
The harness separately reports the original 10-second performance target
and a bounded 20-second functional startup deadline. CPU real-OBS 48 kHz,
STT configuration and wakeup tests, and zero-effect quarantine also passed.
A separate native CPU build passed recognition and right-context settings.

A CUDA-linked build needs compatible NVIDIA driver/CUDA shared libraries
available at runtime; it is not a zero-dependency GPU binary. CUDA,
CPU, and model assets are not redistributed by this checkpoint. Full
expanded profile acceptance and clean-machine packaging remain separate
qualification tasks. This test modified only the ignored isolated
`build-public-expanded/hot-test-stage` candidate, **not the normal
installed OBS plugin**, and did not publish or push a release.

## Unified STT session and property layout (2026-11-24)

Expanded local candidate SHA256: a4f419e78b0038fd987f3f6804336e8124962b29b12f829187666132b3f58bbd.
The same filter ID and stored model/device keys are retained. A common
worker-owned backend handles loading, native streaming or phrase finalization,
reset and cancellation checks. Active-engine-only reload policy and common
model/device/caption property order are covered by regression tests that
failed before the implementation and passed afterward.

On the exact staged binary, actual 48 kHz OBS recognition, unchanged audio,
caption routing, invalidation, missing-model recovery and switching passed
for Nemotron CUDA -> Whisper -> Nemotron and Parakeet CPU -> Whisper ->
Parakeet. Nemotron published 13 partial updates; its initial ready time was
461 ms. Parakeet initial ready time was 15046 ms, above the 10-second target
but within the 20-second functional deadline. Capture, wake and config
policy tests passed. These results do not establish Whisper CUDA or
Parakeet GPU support. Earlier pending STT device-selection work is included
in this checkpoint; unrelated YAMNet and TTS worker edits remain separate.
Full expanded acceptance, 44.1 kHz retest and fresh-machine installation are
not qualified by this checkpoint. Model catalog, live telemetry UI, optional
retention and improved VAD are still open.

## Native audio diffusion source (2026-11-24)

Opt-in six-effect local candidate: df99726e9fb514d29ad88dd037c2188f1b7866990978c312f1f3845668f8d956.
Small-Music Q4_K_M/F16; real CUDA generation and timed stereo PCM playout
passed at 48 kHz (95983 captured frames for two seconds) and 44.1 kHz
(88200 frames), replay without re-inference, cancellation after sampling
progress, missing-model recovery, disabled-source rejection. Exact six-entry
registration and zero-entry quarantine passed. The same module passed
real overlapping diffusion playback and recognition with Nemotron CUDA
and Whisper CPU, including expected transcript/caption routing and dry
audio checks. No inference occurs on the OBS audio/render callback.
Runtime and model provenance: docs/sa3-native-qualification.md.
No full expanded acceptance suite rerun; pending unrelated MediaPipe/TTS
work remains uncommitted. Small-SFX, audio-to-audio in OBS, continuous
music and arbitrary GPU plugin coexistence remain unqualified. The
existing expanded preset intentionally still requires explicit diffusion
enablement.

## Optional Zipformer and rolling captions (2026-11-24)

Tested staged six-effect module SHA256: 2c42de01fa8506e61d82d426c5875efd347de97ba0058e6df0b73ca0afeb6ff9.
Pinned Sherpa v1.12.40/ORT 1.24.4 runtime, pinned 43.65 MB English
int8 model, CPU only. Real native fixture decode 158 ms, context 294 ms;
OBS startup 341 ms at both 48 and 44.1 kHz, 30 distinct partial changes
in each expanded caption test. Real recognition, unchanged audio,
caption history, transcript isolation, lifecycle and hot-update tests
passed at both rates. Four-engine layout, config policy, history tests,
runtime checksum/license staging and default quarantine passed.
The tested module predates a packaging-only CMake reconfigure with a
different generated build marker; the new packaging rule was checked
separately. Full expanded regression and switching/coexistence across
all four engines remain unverified. OBS was open, so installation was
not changed. See docs/zipformer-stt.md.

## SA3 continuous, transformation and conditioning (2026-11-24)

Tested staged six-effect module SHA256: 54ea30cede47afa42f9b5634c89117517fa2fd1059c72a0888116bda16532768.
Small SFX model files verified against their pinned Hugging Face revision
(the shared T5Gemma weights are reused). Real OBS generation, SFX,
WAV transformation, 48 kHz source capture/transform, extension,
native prompt and LoRA automation with a nontrained rank-2 fixture,
invalid adapter and WAV rejection, and output-duration bounds passed.
Sight fresh/stale ABI fixture conditioning passed; live camera inference
was not tested. Actual Zipformer transcript conditioning and recognition,
caption routing and rolling history passed. Continuous three-boundary
playout passed at both rates: 848143 frames at 48 kHz (max timestamp
gap 354167 ns) and 779247 frames at 44.1 kHz (zero gap); no invalid or
out-of-range captured samples, no failed segments, stop verified.
Manual generation/replay/cancellation/recovery/disable regressions
passed at both rates. Six-effect registry, four-engine STT properties,
runtime hashes and default quarantine passed. Full expanded acceptance,
long-duration soak, live YAMNet and Sight conditioning, trained adapter
quality, and inline diffusion filter remain unqualified. Source capture
keeps input dry and publishes separate generated audio. OBS was open:
no installation replacement or remote publication.

## SA3 session telemetry and graceful finish (2026-11-24)

Installed preceding SA3 + Zipformer checkpoint 029a95d before continuation.
Backup and installed hash recorded in the preceding stage's
installation-record.txt. No scene settings were modified.

Core session module SHA256: e08dbcee475a23772eaede35900152c1cf4a2b0ceffb862614936e89de313b9a.
A real CUDA 48 kHz test completed ten continuation boundaries and then
finished the current segment at 66000 ms. Last successful generation
1565 ms; max captured timestamp gap 354167 ns, no invalid/out-of-range
samples, no failed segments or underruns. The session status test
verified lookahead readiness, generation activity, monotonic elapsed time,
and graceful finish. All individual focused SA3 regression checks passed:
operations, capture, prompt/LoRA lanes with test adapter, Sight fixture,
24 s continuous sessions at both rates, and original manual generation,
replay, cancellation, missing-model recovery and disabled-source checks
at both rates. The aggregate shell runner returned an EOF error at its
end because its source was edited to add a refresh test while it ran.
The revised script passes bash -n; do not treat the aggregate exit as
a successful complete invocation.

Final UI-refresh-only rebuild SHA256: 4d328e3044ae898c2aede075b3be2f9489433c79e81391e3fb2c0744ddec6468.
Retained libobs property list test reproduced unchanged status text
before the correction and passed after the correction. The final module
also passed six-effect registry, all four STT property layouts and default
quarantine. The core real-model suite ran against the preceding core
module, not this final UI-only rebuild. The status panel still requires
manual refresh; finish is a segment boundary, not beat detection. A
minute-scale soak is not indefinite stability. Full expanded acceptance,
real Sight/YAMNet conditioning, trained LoRA quality and inline audio
diffusion remain unqualified. No remote publication.

## Optional native Audio Diffusion dock (2026-11-24)

Dock-enabled module SHA256: da695ff43d0ff43c595d22407f7a41032f48c53f22c05db2301f2edb4965975d. Separate SOUND_DIFFUSION_DOCK option,
no old Tools menu, no additional source registration. Real Qt/libobs
harness and CUDA model passed discovery, UUID selection, draft/apply,
generation, live status, source isolation and removal. External-edit
conflict and dirty-switch blocking also passed via the repeatable dock
runner. Isolated actual OBS 32.2.0 startup registered the dock and shut
down. No manual interaction with the frontend's dock menu was tested.
Six-effect registry and default quarantine passed. The previous
full-model SA3 regression was not rerun for this UI-only checkpoint.
Advanced source properties, adaptive buffer sizing and indefinite
continuous soak remain outside this dock pass.

## Optional adaptive diffusion reserve (2026-11-24)

Verified staged module SHA256: 774b2dcce256df0560bb41a1080cc01d6861f95aa3c9f8d7efbb8f14a3a192a1.
Two to three ready clips, decaying generation wall-time high-water policy,
single ordered producer, bounded queue, opt-in source setting and dock
draft/apply control. The deterministic policy test exercises expansion
to three clips and decay to two. Actual CUDA adaptive 24-second sessions
passed at both 48 and 44.1 kHz with 12000 ms prefill/reserve, zero
underruns, no invalid samples, and graceful finish. At 44.1 kHz a second
SA3 source completed a 60-second 32-step generation during playback;
the reserve target remained two clips (three-clip growth is policy-tested
only). Prefill cancellation discarded queued audio and subsequent manual
generation recovered with 95983 captured frames at 48 kHz. Dock setting
isolation and conflict tests passed. The focused SA3 regression runner
completed with exit 0, including operations, capture, automation,
Sight ABI fixture, continuous and manual paths at both sample rates.
Six-effect registration and quarantine passed. No guarantee against
arbitrary GPU contention, sustained slower-than-real-time generation,
or perceptual seams; full expanded Sound acceptance and indefinite soak
remain outstanding. The adaptive setting applies at the next start and
adds prompt-to-playback latency. No change to steps or quality settings.

## Native SAME-S latent morph (2026-11-24)

Tested staged module SHA256: e2dd86cd5966d45a1294e4f4bc0fe1e3df0c55a600b16eee51d551e6997fb02e.
Native isolated helper SHA256: 546850f3f12d71ff11dfdf57677bf33e9fad6b556e18314e1ede01b6f01e429c.
Opt-in SOUND_SAME_SOURCE_DIR builds from the existing clean pinned
sa3.cpp/GGML checkout, reuses the private CUDA GGML runtime, and
verifies the existing Small-Music SAME-S F16 weight checksum at each
invocation. No new model downloads or ONNX dependencies. The helper
supports fixed and ramped latent blends of equal-length stereo
44.1 kHz PCM16 WAVs, 8192 samples through 12 seconds. CPU and CUDA
outputs on two distinct 2-second fixtures correlated 0.999888;
endpoint waveform correlations were 0.994738 and 0.941242.
Latent midpoint differed from the PCM crossfade of decoded endpoints
by 0.056186 RMS; the ramp differed from fixed by 0.092163 RMS.
The 12-second CUDA fixture took 167 ms to encode both inputs and
41 ms to decode, excluding model verification and loading.
The 2-second qualified helper run took 80 ms / 8 ms on CUDA and
351 ms / 177 ms on CPU. Actual OBS morph, replay, missing WAV rejection,
cancellation during the CPU worker and retry passed at 48 kHz.
Standalone helper rejects existing output and invalid model.
CMake packaging, relative runtime lookup, six-effect registry,
original manual generation/cancellation/recovery at both sample rates,
dock regression, and default quarantine passed. The repeatable morph
acceptance runner passed. The full expanded Sound suite, adaptive
continuous soak with simultaneous morph, manual GUI interaction,
subjective morph quality and live inline latent processing are not
qualified. No changes to existing SA3 model weights or scene settings.

## Native SAME-S latent texture operations (2026-11-24)

Staged module SHA256: 5b009e3bb4940e4b62dd442290a83d2690b6b47ecbe5859a8ccc9ecfa269fcfc.
Helper SHA256: 73363e7217d8ee297cc69e064b01c161f1994ed27df5d7cacbc138584bca5b9c.
Single-input freeze, centered temporal smear, and contiguous latent
grain repetition reuse the pinned SAME-S autoencoder, shared inference
gate and isolated worker. No additional runtime or weights. Deterministic
frame indexing, zero-amount reconstruction, distinct output, exact
2-second duration, and CPU/GPU smear agreement (0.002463 RMS difference)
passed. Real OBS playback at 48 kHz passed all three modes with no
second WAV; existing A/B morph, cancellation and recovery passed in the
same runner. Standalone CUDA 12-second fixtures passed exact duration
and amplitude checks, with single-input encoding 94–96 ms and decoding
39–43 ms excluding model load and verification. Six-effect registry
and Qt dock regression passed. No subjective listening, continuous
live capture/latent processing or expanded Sound acceptance in this
checkpoint. Separate pre-existing YAMNet delegate and TTS provider
changes were inspected and preserved outside this commit; their actual
device qualification and production configuration still require
separate reconciliation.

## Resident SAME-S texture worker (2026-11-24)

Staged module SHA256: 10e7c301ce6261cd14347bdf5b3100473b8668bf72546c5dac43e5d834d68343.
Helper SHA256: 78bcc539f55989a605cb704768ea1c367dbcba5f1d3d880264f1cafd13a212cc.
Single-input textures use one retained model/graph-pair context across
requests, bounded reusable host buffers and private local socket PCM
transport. One warm context across sources; another source uses the
one-shot fallback. Idle context may overlap other source GPU allocation.
Actual OBS texture/morph runner passed reuse across three modes, Stop,
restart, eight-second idle release, CPU request cancellation and CUDA
recovery. Standalone CPU/CUDA tests passed changed input, identical
repeat output, geometry replacement, invalid mode/nonfinite sample
rejection and clean EOF. Warm 2-second CUDA compute took 13–14 ms in the
initial run. Final CUDA short-block test completed 60 changing 16384-frame
requests with one graph pair for that geometry: median wall 8.6 ms,
95th percentile 14.3 ms, max 16.5 ms. Observed warm worker GPU allocation
368 MiB. These are compute/transport results, not end-to-end live latency.
Manual original SA3 generation/replay/cancel/missing/recovery and disabled
checks passed at both sample rates; Qt dock, six-effect registry, and
quarantine passed. No new weights or runtime. Streaming capture, decoder
context/overlap handling, seam quality, cross-source contention test and
full expanded Sound acceptance remain open. Existing separate YAMNet/TTS
work is excluded from this commit; the staged module was built in the
working tree containing the pre-existing YAMNet change.

## Continuous live SAME-S, native YAMNet and local reader providers (2026-11-24)

Qualified staged module SHA256: 28302f1226a7731d6e1e01610314a80e083cebe69cb0cb3c7931667f002558dc.
Continuous single-input neural texture source uses 32768-frame windows,
16384-frame hops, aligned linear crossfade, bounded capture and output
queues, worker-owned resampling and a sample-count output clock. The
source preserves the original dry signal. One live resident worker may
execute concurrently with the serialized batch diffusion gate; another
live source cannot obtain a second resident slot. The initial serialized
test exhausted the reserve under heavy diffusion; the bounded concurrent
implementation passed actual 60-second/32-step SA3 contention at 44.1 kHz
with eight-block reserve (3347 ms startup, zero dropped/underrun).
Default 48 kHz four-block reserve measured 1860 ms startup; the 40-second
input run processed 106 blocks, captured 1834301 wet frames, dropped zero,
had zero failures/underruns and max timestamp gap 354167 ns. Stalled input
stopped wet output, released its helper, and explicit restart recovered.
The actual generated-music audition run passed (max adjacent sample step
0.1112; no clipped samples), with dry and wet WAVs retained in the local
qualification directory. These are objective measurements, not subjective
listening or indefinite hardware-clock/saturation qualification.
The complete focused SA3 upgrades runner passed both sample rates,
capture/automation/LoRA/Sight fixture, SFX/transform/extend and original
manual generation. Resident texture/morph runner with lifecycle, dock,
registry and quarantine passed. New live wrapper assembles the separately
executed cases; its entire wrapper was not rerun as one invocation.
YAMNet commits d37e3d3 (CPU default, Auto fallback and strict GPU error)
and reader commits df4d5bd/7562df7 (provider policy and docs) are included
in the history; no remaining pre-existing uncommitted YAMNet/TTS changes.
Real YAMNet CPU/Auto at both sample rates and explicit GPU-failure dry
pass passed. Native GPU graph init failed on this MediaPipe/model pair.
Qualified model copied without replacing files to external Audio/yamnet.
Local Piper/Kokoro policy tests, option and retention tests, direct
CPU speech and actual reader service socket passed. Existing ONNX
Runtime offers CPU but no CUDA provider. Reader service drop-in points
to the current repository; original unit/old checkout preserved.
Full legacy expanded acceptance (including online speech, stem and all
STT backends) was not rerun; the old wrapper still has obsolete counts.

## Native Kokoro CUDA reader (2026-11-24)

Pinned audio.cpp db1869d0d53c7839b79cf7c1a16d36cc20102307, custom
Kokoro composite, CUDA 12.9 / SM75, no NCCL, ABI 0.2.
Shared library SHA256 d2996ac2f14dabb7dde15a86de7e23f8fa8091a3e57dfe438ec0840aff756745.
Staged Sound module SHA256 0ec9cfc0026e580c6fa2814df003be618f9571c2d469a18012c9744784fcda2d.
Actual native CUDA short speech test: 1308–1817 ms cold including
checksum and model initialization; 113–206 ms warm on two voice/speed
requests of differing output lengths. A forced child death failed
explicitly, then a new request recovered. Actual isolated OBS
native speech: 109168 frames, 68560 nonzero, 0 invalid, speed and
cancellation/recovery passed, 3 completed/0 failed. ONNX Kokoro and
Piper regression and real socket lease eviction/invalid option
rejection passed. Native policy, existing provider/option/retention
unit tests, six-effect registry passed. Native has separate opt-in
voice-matched English and speed controls; other ONNX controls stay
on ONNX. No claim of subjective parity, immediate kernel cancellation,
full expanded suite or three-way contention with the final narrow
runtime (earlier upstream CUDA release contention passed).

## Chatterbox native Turbo CPU and Nano model recovery (2026-11-25)

Actual installed Nano previously had four missing required model blobs.
Pinned revision 71ccd1d0081b430592cea481f4307e764e07bc64 restored to the
external audio library; only broken content-addressed links changed,
with rollback receipt. Built-in and synthetic-reference speech passed
through the existing service socket. The original Nano service unit
was preserved. The unused non-meanflow checkpoint remains absent.
The upstream Turbo Q8 CUDA release benchmark succeeded (warm median
1245 ms, 1664 MiB); two custom CUDA C ABI first-request probes were
interrupted without results. The original boot journal was unavailable;
no claim of exact failure cause. Both custom builds disabled CUDA
FlashAttention despite direct T3/S3Gen attention calls. CUDA builds
quarantined; no further Turbo CUDA inference run while OBS open.
The CPU diagnostic succeeded, followed by a separate CPU-only
audio.cpp build at db1869d0d53c7839b79cf7c1a16d36cc20102307.
CPU-only shared library SHA256
a0392fface60621ed63df109a4e3fa307d0d4c7eff673834c86d48d6630791f0;
5.9 MiB, no CUDA/NCCL dependencies. Model SHA256
acf02bed2b9ac94e271a01f556526818161a28009120f2337b9e8e10035c42b6.
Separate built-in English voice CPU backend, no cloning or silent
GPU-to-CPU substitution. Four-thread runtime, maximum 128-byte input
chunks, sampling controls, existing private reader transport.
The complete focused native Turbo runner passed real CPU speech,
tagged speech, worker death/recovery, eviction, OBS playback/cancel
and recovery, native CUDA Kokoro, ONNX Kokoro and Piper regression,
real socket retention and unsupported-reference rejection. Registry
six effects, policy/options/retention/device tests passed. Staged
module SHA256 9085365bc2c0f955eff2e523432c95149bbf860af37d26c2ecb4533284c21fab.
No claim of realtime CPU throughput, subjective speaker similarity,
full expanded suite or long multi-chunk completion. CPU-only package
and runtime retained, active plugin and reader configuration left
untouched because OBS is running. See docs/native-turbo.md.

## Native DDSP Neural Timbre filter (2026-11-25)

Opt-in ddsp gate, Linux x86_64, native LiteRT 2.4.0 CPU C API and
independent phase-continuous harmonic / filtered-noise synthesis.
Official Magenta model pack plus pitch model: 12 verified files,
83,535,361 bytes; all 11 recurrent instrument models tested. Native
feature + two decoders mean 0.515 ms. Full seven-effect staged
module SHA256 89f6e75003821ff31d43fa60c7cd93fc65cdc0398001dc24c1133b10944217fc.
Real libobs at 44.1/48 kHz: 595 hops at each rate, final full worker
hop 1.136/1.092 ms, pitch 219.885/219.890 Hz from 220 Hz input,
distinct learned Violin/Flute morph and live Trumpet switch, octave
shift, noise-only output, stereo dry preservation, zero invalid
samples, zero settled silence output. Missing-model immediate dry
passthrough and corrected path recovery (85 hops) passed. Full
isolated process peak RSS approximately 218 MiB. Seven-effect
registration and default quarantine passed. Fixed 200 ms delay after
model load, initial silence at transition, mono wet/stereo delayed
dry, fallback to aligned dry on failed worker/deadline. No subjective
audition, seamless latency compensation, pause/resume discontinuity
or long hardware-clock qualification; full expanded suite not rerun.
Model files and runtime remain external to git, with per-asset
SHA256/size manifest and model/runtime licenses. See docs/ddsp.md.
OBS was open, so the new package was staged without replacing the
loaded plugin. The previous CPU Turbo checkpoint is included in
the combined build, but its reader configuration remains pending.

## Local seven-effect installation (2026-11-25)

Installed module from d9f98f9 SHA256
89f6e75003821ff31d43fa60c7cd93fc65cdc0398001dc24c1133b10944217fc,
matching the qualified stage. Verified all DDSP model/runtime
checksums and CPU-only Turbo model/runtime checksums. Existing
SA3/STT runtime trees matched and were preserved. Prior plugin and
reader service drop-ins backed up. Added a reader service drop-in
retaining native Kokoro and enabling CPU-only native Turbo.
Post-install actual libobs registration: seven effects.
DDSP at 48 kHz: 595 hops, final worker hop 1.376 ms; all audio
acceptance conditions passed. Turbo through the installed reader:
picker, controls, cancel, recovery passed; 103648 frames, 77129
nonzero, zero invalid samples, 3 completed and 0 failed.
Both reader and Nano services active. No OBS scene changes.
This supersedes the preceding deferred installation status.
No full expanded acceptance rerun, subjective audition, or
CUDA Turbo qualification. Local installation is not a release
or redistribution approval.

## Microphone DSP extraction (2026-11-25)

Deterministic microphone modeling is now owned by HyperDSP. Sound no
longer accepts the mic build gate or registers mic_modeler_filter.
Mic-only sources, engines, tests and installation scripts were removed;
the public baseline is YAMNet only, and expanded preset has four
neural entries. The six-effect combined candidate retains stem_live,
yamnet, tts, stt, diffusion (including dock), and ddsp.

The previous installed seven-effect binary failed the new six-entry
registration expectation. The new staged candidate SHA256 ca6ffc0a52d823d1cbec6c36a975111c0eb2d47b63b66a87c8e25ea8f34fe481
passed exact six-entry registration, zero-effect quarantine, rejection
of the removed mic gate, real YAMNet audio at 44.1/48 kHz with the
complete local model, DDSP native and OBS tests at both rates and
missing-model recovery. HyperDSP microphone audio passed with the new
Sound module in either load order. The full STT/TTS/stem/diffusion
acceptance suite has not been rerun; the staged SA3 morph helper and
Nemotron runtime differ from the currently installed files. No claim
of full combined qualification or installation; preserve existing
runtime files and require appropriate verification before deployment.

## Native RVC private-worker filter (2026-11-25)

Native audio.cpp RVC replaces the quarantined ONNX adapter in the
explicit rvc gate, retaining source ID stts_rvc_filter. Pinned narrow
CUDA runtime e485ca410b4ea7f503db58b4ef6bbbf5b43b7b60c145bc4f8d0c10e180b7f977,
64 MiB, no NCCL, FlashAttention retained. F16 GGUF on disk and F32
runtime weights. Private socketpair resident process; no listener.
Real C ABI cold 4957.3 ms, warm 306.6/310.0 ms. Rejected invalid
pitch, then reused the session. Actual 44.1/48 kHz OBS conversion,
16 completed hops at each rate, last 305.7/300.5 ms, stereo dry and
mono wet, zero invalid samples, no pipeline fault. One resident
session, 1.5s fixed delay, bounded capture, SOLA stitching, delayed
dry fallback. Missing-runtime and old ONNX selection dry tests
passed; default empty quarantine and combined seven-effect registry
passed. Current combined stage includes separate mic removal
(5df496d); installed module predates it, so stage not installed.
Default native voice only, no custom model/retrieval UI yet;
subjective audition, long soak, contention, A/V compensation,
in-filter worker-crash recovery, and full expanded suite remain
unqualified. See docs/native-rvc.md and docs/native-rvc-qualification.md.

## Native RVC custom voices (2026-11-25)

Existing external voice library located through its relocation notice;
17 .pth files and 14 same-stem .index pairs. Native v2 protocol and
helper support a selected local checkpoint and optional matching FAISS
index, live blend, index warmup, default-voice regression and bounded
asset sizes. Actual custom RVC v2 40 kHz synthetic-voice conversion
with 768-dimension IVF index passed the focused real OBS runner at
48/44.1 kHz (16 hops each, last 328.1/326.2 ms); private requests
with cached retrieval 320.8–322.2 ms. Registry seven effects passed.
Stage SHA256 7c81e7c70eacf94e672d7fcb603575ff489d61b7f80ce7dc3ef9780fe2ae6cd6.
New helper and local voice-library symlink preserved; existing
weights, runtime and v1 helper unchanged. No private checkpoint
paths or model files committed. Only one custom pair qualified,
no subjective audition or full regression run. Paths apply after
scene reload; no auto-pairing or live checkpoint switching yet.
OBS open, staged not installed.

## Model settings expansion (2026-11-25)

RVC V3 native protocol, four packaged voices and their embedded
retrieval indexes passed private CUDA inference; custom checkpoint/
index, nondefault RMS/protection/median settings and invalid-value
rejection passed native and real OBS tests at both rates (16 hops,
332.5/312.9 ms final hop). Speaker ID is exposed; only zero tested.
Native Kokoro CUDA seed/chunk and CPU Turbo seed/token cap/chunk
passed real native generation and actual isolated OBS playback,
controls/cancel/recovery, each three completed and zero failed.
Reader policy, options, retention and device tests passed. SA3 CFG,
distribution and tail padding passed real Small Music OBS generation,
replay, cancel, missing-model recovery and disable at both rates on
retry; first lifecycle attempt timed out, focused diagnostic passed.
Combined seven-effect registration passed. Stage module SHA256
78898414cd21b074b9ebf975b49d6e0dff23f43387527ca326bafa758e6e4f3c.
No module or reader service installation performed in this pass.
No blanket qualification of all model options or numeric extremes.
The remaining supported-control gaps and fixed contracts are listed
in docs/model-settings-audit.md; full expanded regression not rerun.

## Recognition and shared stem model settings (2026-11-25)

Whisper and Zipformer now expose advanced model decoder settings
with backend-specific visibility. Real CPU recognition passed both
host rates for both engines, hot updates, unchanged audio,
caption routing, silence, mute, disable and missing-model recovery.
Zipformer retained rolling partial captions; matching BPE vocabulary
for plain-text hotwords is not present in the pinned model package.
HTDemucs shared CLI now exposes device, shifts, overlap and segment
length. Cold first inference missed the four-second deadline;
pre-readiness warmup corrected the observed problem. Real CUDA OBS
nondefault (0/.1/4s) and default (1/.25/model default) settings
passed: two eight-second windows respectively 1.309/1.208 s and
1.366/1.241 s. Eight worker unit tests and isolated default
acceptance including missing worker silence passed. Underlying
adapter still reloads weights per call. Worker graphical controls,
other accepted gaps and full expanded regression remain open.
Combined seven-effect staged module SHA256 2756229d8f8438dc3dbd276990c377f22f49fe2e53e37e01baabcb147ae4dd08.
No installation or push in this pass.

## Source-preview preparation (2026-11-25)

Reviewed synchronized main 074fc0e and reachable Git history; basic
credential/personal-path scan found no matches, no production model
weights or shared libraries tracked. The existing 103-byte ONNX
negative fixture now carries its upstream Microsoft MIT notice.
Reconciled README with mic-free seven-effect candidate and older
installed module. Added dependency/distribution inventory and
standalone YAMNet setup, with no model or runtime bundling. The
qualified model is 4,126,810 bytes, SHA256
4d8b4a53282dc83ef04e3e7dbc4fbc98082e34e44ed798e16c3a0cdd4c584faf;
Google object metadata size and MD5 matched. MediaPipe 1.2.3
library SHA256 7ce8b23159d3fd4e8b727e35afbfb35f3d45d6bde1ec11cc01c316b3bf469f63
matches the previously verified official wheel member. Fresh baseline
CPU inference at 48/44.1 kHz: Silence .800781, Sine wave .996094,
521 category signals, zero dropped samples, missing-model dry
fallback, stale expiry, original RMS .212132/.106066. A separate
shorter cached model was rejected as an invalid FlatBuffer; not
modified or included. Staged seven-effect binary 2756229d8f8438dc3dbd276990c377f22f49fe2e53e37e01baabcb147ae4dd08
rechecked exact seven registrations in isolated libobs, not a new
seven-effect inference acceptance run.

Shared CI pin 092e14e32c65b9447bc0a572e789edcf4074ac91, Linux OBS
32.2.0 caller driver, five model-free test groups: baseline registry,
quarantine, concurrent ring-buffer, STT config and public URLs.
Verified local driver against installed OBS SDK; quarantine supports
explicit SDK path rather than accidentally requiring system libobs.
Test package strictly allows module, locale/manifest, LICENSE,
NOTICE; no model/runtimes. Source archive from committed tree only.
Hosted run and fresh downloaded SDK not yet qualified. Full
expanded suite, Parakeet intermittent failure, SA3 lifecycle retry,
cross-platform and clean-host provisioning, current GUI captures,
comprehensive source/license audit and expanded redistribution
clearance remain open. No runtime implementation, installed plugin,
worker configuration, remote branch, or repository visibility changed.

Source package follow-up: the first binary audit passed, but the
source archive was rejected by the shared auditor because three
formatter aliases were symlinks inherited from the OBS template.
Replaced only those three aliases with regular executable wrappers
delegating to the same zsh formatter, with explicit formatter names.
Original and replacement version output matched (2.0.0); all three
replacement help paths passed. No archive-policy exceptions.

## Local installation follow-up (2026-11-25)

Installed the seven-effect module corresponding to f12af01, SHA-256
2756229d8f8438dc3dbd276990c377f22f49fe2e53e37e01baabcb147ae4dd08.
The current combined build and staged module matched exactly; subsequent
source changes before installation were documentation and release tooling.
OBS was closed. All staged non-module files matched the existing
installation, so only the module was replaced atomically; the previous
module was backed up. Existing model files, runtime libraries, scenes,
and service configurations were preserved. RVC helper v3 and native
runtime checksums passed, and all three speech worker health endpoints
reported the options protocol.

Installed-module verification:
- Exact seven-effect registration passed in isolated libobs.
- Real YAMNet CPU inference and stereo preservation passed at 48 kHz.
- DDSP passed on retry at 48 kHz: 595 hops, 1.157 ms last worker hop,
  instrument morph/switch, pitch, noise, dry/wet and silence checks.
  First attempt remained loading beyond the short readiness window;
  cold-start timing remains unqualified.
- Native CUDA RVC passed at 48 kHz with the existing v3 worker and
  qualified synthetic speech fixture: 16 hops, 297.7 ms last hop,
  nonzero wet audio, mono wet and stereo dry checks passed.

Both final local CI preview archives passed the shared package auditor
after the formatter launcher correction. This installation does not
clear redistribution rights or establish uninterrupted combined
STT/TTS/stem/SA3 acceptance. No model or runtime binaries were added
to Git, and no services were restarted or OBS scenes changed.

## Native Plugins settings (2026-11-25)

Added optional SOUND_SETTINGS_PAGE Qt integration using the existing
Aftermarket sidebar/stack pattern; shared versioned tab convention lets
independent plugins contribute without linking each other. OBS 32.2.0
installed locale confirms its existing Plugin Manager Browse/Installed/
Updates; no duplicate manager. Sound adds model/runtime chooser roots and
compiled-effect resource links. No automatic downloads, cloud changes,
source migration or device override. RED missing shared bridge; GREEN
two-provider attach/detach, rejected Apply, successful Apply, Cancel,
layout mismatch; real libobs property default probe confirmed persisted
roots without changing selected model defaults. Isolated actual OBS
Fluffy Dark showed Plugins / LLL.sound, Browse, Apply wrote selected
directory, Cancel preserved it, reopening restored it, OK cleared it.
No normal OBS config edited. Other plugins not migrated, cross-version
and native plugin-manager behavior not tested. Qt integration remains
opt-in and baseline CI archive is unchanged in scope.

## Runtime resource package boundary (2026-11-26)

Install the manifest and locale explicitly rather than copying the entire data directory.
The preview CI stages a synthetic untracked canary and verifies the exact payload
allowlist; local assets must not enter the distributed package.


## Shared stereo stem mixer (2026-11-27)

The historical multi-stem source and filter remain quarantined. Reused
their workflow, not their mono inference, global output-slot ownership
or independently drifting queues. The current buffered filter accepts
a complete validated LLSTEM01 four-stem response into one 8-plane
bounded batch ring with a single publication and playback cursor. No
new model requests for selected stem, instrumental, custom level/mute/
solo changes. Existing setting and source ID remain compatible. Gain
snapshot is one lock-free Q12 word; changes apply at packet boundaries,
not smoothed; user must allow summing headroom. The queue reserves 24 s
of stereo for four stems (~35.2 MiB at 48kHz). Generation reset discards
the whole batch stream; no dry leak and 12 s prefill unchanged.

Model-free red/green tests for both rates, arbitrary packet sizes,
mixes, mute/solo, restart and malformed batch passed, including UBSan.
Protocol client receives all named planes in one request and rejects
nonfinite values even in a different stem. Existing cancellation,
stereo transport, generation and 12 Python tests/isolated registry
passed. New real-libobs mix test with deterministic TEST ONLY peer
checked exact instrumental/custom/solo/mute/restore energies, three
requests and zero retries. Actual CUDA resident FP32, shifts 0,
overlap .1, segment 4 with synthetic stereo fixture also passed
the same live settings sequence (windows 1->3, zero retries, mute
exact zero), auto reconnect and socket reload (one retry each,
three recovered windows, zero stale/prefill energy). Nine requests
processed .405-.442 s each; one model load across ten windows including
warmup. 10,700 actual-model instrumented filter callbacks: no observed
allocation, frees, locks, waits, or >10ms callbacks. Max wall 2.497ms
mostly off CPU; two ordinary OBS instances were running, not stopped.
Fixture callback test also passed (2,500 callbacks). This does not
establish a hard real-time guarantee, music quality or end-to-end
full expanded profile. Independent OBS outputs, integration routing,
cross-window overlap-add and VRAM governor are separate work. No
installation, push, or user scene changes.


## Independent shared stem sources (2026-11-27)

Restored the old Multi-Stem Source workflow as ordinary public OBS
input sources, `lll.sound.stem_live_output` (LLL.sound Stem Output), under the
same opt-in `stem_live` effect gate. The existing filter now supports
Separate outputs (silent parent). Each child stores filter UUID and
named stereo stem, works even if created before parent attachment,
and uses the regular OBS mixer/routing path. No global OBS output
slots are allocated, no automatic scene mutation or upstream source
activation. Parent custom mix controls affect combined output only.
The old source IDs and ONNX engine remain quarantined.

One capture/render cursor yields both the optional combined mix and
all eight raw planes. A bounded 64-slot, up-to-1024-frame packet ring
publishes one timestamped batch from the audio callback to a separate
dispatch worker. Worker-only registry with weak OBS source references
and immutable bindings; no registry locks, reference management,
OBS output calls or allocations on the parent callback. Child source
updates/destruction invalidate old bindings; attach/detach and explicit
enable transitions invalidate the parent generation. Queue overflow
faults the entire generation; stale queued packets emit silence if
dispatched while still attached. A packet already in dispatch may
finish during a concurrent control change. Child sources remain
independent of producer lifetime. Direct input timestamps; no
hardware-clock/discontinuity correction. The sidecar protocol and
four-second processing allowance / 12-second prefill unchanged.

Evidence:
- Red registry test confirmed old module lacked Stem Output.
- Queue wrap/full/empty and 20,000 concurrent complete packets passed;
  both-rate raw-plane + mix exact tests, recovery, malformed batches
  and existing stereo queue tests passed under UBSan. All 12 Python
  tests, client cancellation/contract, isolated module registry
  (two IDs under stem_live, old quarantined IDs absent) passed.
- Deterministic TEST ONLY peer: four normal sources each captured
  1,152,000 frames, identical timestamps and exact expected independent
  stereo energies; three requests, zero retries, parent exact silence.
- Actual local resident CUDA FP32, shifts 0, overlap .1, segment 4:
  real libobs scene with four sources, each 1,152,000 frames, exact
  packet timestamp equality, four distinct nonzero stereo energies,
  zero initial dry energy, parent muted, two completed requests,
  no retries; renaming producer did not break UUID binding.
- Final source revision (module SHA256
  e87a9bc96fe1c6a0e7739d55576df15a0741d4d9f13f89a0bc9709cb1ccbbf17):
  49 s actual CUDA fanout with socket removed from settings at 15 s
  and restored at 25 s. All four sources each 2,352,000 frames,
  identical timestamp sequences, fault and fresh prefill exactly zero,
  all recovered nonzero, parent zero throughout. 4,900 dispatched
  packets, zero drops, four subscribers, three completed inference
  windows, one automatic retry. Filter picker found real UUID;
  producer detached while children remained alive, no further child
  packets during one-second feed. Existing test-harness global slot
  and empty slots 2-5 unchanged. Model loads=1 including warmup,
  window times .407/.455/.439 s. 4,900 instrumented filter callbacks
  no observed allocations/frees/locks/waits or >10ms; wall p99 27.241us,
  max .620ms, CPU p99 18.935us. Earlier real normal fanout 2,400
  callbacks p99 26.048us and no observed violations. Fixture normal
  fanout 2,400 callbacks also passed. Instrumentation is the parent
  callback, not a guarantee about OBS internals or arbitrary subscribers.
- Aftermarket ObsRouting::list enumerates audio-capable non-filter
  sources by UUID; HyperShaderFX uses scene/unplaced audio-capable
  source picker by UUID and obs_source_add_audio_capture_callback.
  Normal Stem Output sources fit these interfaces without a new API.
  Source inspection only; actual combined plugin runtime is not tested.

Runner now includes raw plane/dispatch unit coverage, real mix and
fanout normal/recovery cases. Protocol fixture wrapper includes normal
fanout; full extended wrappers were not run end-to-end. Real OBS
fanout measured at 48 kHz only (44.1 kHz transport tested model-free).
Explicit enable toggle/rebind/scene reload/long soak, queue overrun
recovery in actual OBS, clock discontinuity, actual multitrack
recording and combined plugin runtime need further qualification.
No installation, push or changes to user scenes or running OBS
instances. Remaining roadmap: cross-window overlap-add, latency
reduction only after measurement, source lifecycle stress, shared
worker controls and VRAM governance.


## Stem v1 compatibility reference (2026-11-27)

Added docs/stem-api.md as the code-derived baseline for LLSTEM01 and
the two native OBS snapshot procedures, linked from README and the
expanded build guide. Exact 36-byte header/PCM plane layout, both rate
payload sizes, error and local socket trust rules, persisted settings,
source UUID bindings, timing and counter semantics are documented.
Fanout counters are not per-destination delivery acknowledgements;
the socket transfer cap is not the audio deadline. Preserve v1
geometry and ABI; an incompatible extension requires versioning.
No runtime behavior or default settings changed.

The Python suite now reads the documented golden request, success
and error bytes and checks the actual codec, rejects malformed header
fields, and exercises the real server handler on nonfinite PCM and
invalid headers (exact error header, no payload, no inference).
The C++ client regression checks independent golden request/success
bytes. Isolated model-free runner passed 14 Python tests, stereo
transport/recovery, shared mix, dispatch, cancellation and exact
two-type OBS registration. All 12 local reference links resolved.
No new real-model measurement or combined-plugin acceptance; prior
CUDA evidence remains unchanged. Next: evaluate overlap-add and
lower latency against the unchanged v1 interface.


## Multi-family separation candidate probe (2026-11-27)

Broadened roadmap beyond HTDemucs after inspecting the installed
audio-separator catalog and actual audio.cpp registry. Exact cached
Kijai Mel-Band FP16 SafeTensors hash verified; direct strict model
load and 1.4/2.8/8 s CUDA FP32 stereo probes passed twice.
Warm repeat medians .1520/.2948/.9361 s, peak allocated 1030–1705
MiB, outputs finite and nonzero, instrumental residual derived.
No live OBS or quality qualification; no dependency install.
See docs/stem-model-families.md and tests/verify-stem-melband-model.py.
Preserve LLSTEM01; qualify named two/six-stem geometry separately.
Native audio.cpp source supports separation but installed RVC/VAD
registry does not; isolated native build required. Next: short-context
quality/overlap comparison and native GPU candidate qualification.


## Synchronized cross-window blending (2026-11-27)

Optional smooth_windows setting (off by default). The worker reuses 2 s
of input context and advances 6 s per 8 s request, publishing
complementary raised-cosine blends for all eight planes on the same
timeline. LLSTEM01 and 12 s delay unchanged. Changing the mode starts a
new generation; no old input context or output tail is retained.
Worker-only reusable helper supports 2/4/6 stereo stem geometries
(model-free); OBS still registers only the qualified four-stem layout.
No audio-callback allocation or extra model calls per output.
Steady-state request rate is 4/3 of the previous nonoverlapping mode.

Red/green sample-exact timeline tests passed at 44100 and 48000, with
733-frame variable final packets, complementary blend endpoints,
malformed response/rejected publication and generation recovery;
UBSan passed. Existing isolated runner passed 14 Python tests,
C++ transport, cancellation, recovery, mix, dispatch and two-type OBS
registry. Actual resident CUDA FP32, shifts 0, model overlap .1,
segment 4, synthetic stereo 48 kHz fixture: normal 24 s four-source
run passed (three windows, zero retries, 2400 packets, equal
timestamps, zero drops); 49 s socket failure/reload passed (five
windows, one retry, 4900 packets, exact silent fault/prefill, all
stems restored, equal timestamps and zero drops). Eight completed
requests .393–.487 s; one model load including warmup. 7300
instrumented parent callbacks zero observed allocations/frees/
locks/waits/>10ms. Normal wall p99 23.935us, recovery p99 19.366us,
max .387ms. This qualifies timing/recovery, not separation quality
or a hard RT guarantee. Actual live mode toggle and other rates,
extended full wrappers and sustained contention remain untested.
No installed plugin or running user OBS session changed; no push.

## Mel-Band streaming readout experiment (2026-11-27)

Same pinned cached model, FP32 CUDA, previous private 16 s stereo
music fixture, 16 s same-model reference. Five combinations of
history/context/future, 700 ms hops, exact seven-second comparison.
Two real GPU runs passed. Reused already-predicted 140 ms future
tail for crossfade, no extra inference. Balanced experimental
candidate: 2.8 s context, .7 s hop, .35 s future, .14 s blend,
1.05 s algorithmic wait excluding compute/transport/buffering.
Median .2954 s, max .3028 s, model RTF .4235, relative reference
RMS error .07462 direct/.07491 blended, boundary RMS
.0021389 direct/.0005539 blended. 5.6 s context closer to
reference but model RTF .8572–.8595. All figures from one fixture,
not SDR/ground truth, not live OBS. See docs/stem-model-families.md
and tests/verify-stem-melband-readout.py. Next: qualified named
two-stem streaming transport with explicit latency/model options;
measure real end-to-end latency and recovery. No install/push.


## Named two-stem worker transport (2026-11-27)

Added explicit LLSTEM02 profile 1, pinned Mel-Band RoFormer CUDA FP32,
2.8 s stereo context, named vocals and residual instrumental. Separate
endpoint, no fallback, no fake four-stem mapping. Shared C++ client
reuses existing bounded transfers and cancellation; v1 golden bytes
unchanged. Extracted pinned model loader into tools/melband_model.py.
18 Python tests, C++ v1 contract/cancellation and v2 wrong-profile,
wrong-count and nonfinite rejection, existing timeline/mix/dispatch
tests and exact isolated registry passed. Real C++ client to resident
CUDA worker passed both rates, .2994/.3002 s server processing;
finite outputs and mixture reconstruction checked. No OBS two-stem
registration or streaming readout scheduling yet. No installed
dependency changes. Current next step: generation-safe short-hop
playback with named two-stem mixing and fanout.

Prior checkpoint 0f0ba26 pushed to origin/main on request. Expanded
seven-effect candidate staged and isolated registry passed eight IDs.
Installation not applied because OBS remained running; do not
overwrite a loaded module or interrupt the user session. No full
expanded acceptance claimed.

## Local installation and RoFormer short-hop OBS acceptance (2026-11-27)

Installed the previously staged seven-effect module at 0f0ba26
(SHA256 cb653072db919ceae2fceaf5dfed3ab85aa5ab59b2fe65a93d2536fa804b5472)
after the user closed normal OBS. The only remaining obs process was
an isolated Unscene centered-title smoke test on Xvfb :407, with a
separate configuration and no mapped Sound module; sent SIGTERM
to that test process and confirmed no OBS process remained. Followed
the previous documented local atomic binary replacement, not the
older combined receipt installer (which does not support the full
seven-effect profile). Backup:
~/.config/obs-studio/plugin-backups/sound-before-0f0ba26-7Ul3ys/
(previous binary SHA256
3ebe16651bf873a5011d3b21077225678a7e261925f9be20ebc9175b0ac3f8d2).
Installed hash matched stage/build, all eight source/filter IDs
registered in isolated libobs. Existing runtime/model/scene/service
files unchanged. No full expanded acceptance claimed.

Continuation: the new experimental stem_live_melband_filter shares
the existing producer/filter mixer, generation handshakes, recovery,
source binding and dispatch worker. LLSTEM01 remains unchanged;
LLSTEM02 profile 1 uses a separate endpoint and true two-stem ring.
The worker-only StemReadout uses fixed 2.8 s context, .7 s hop,
.35 s future, .14 s complementary blend, 1.75 s initial zero history.
First capture is 1.05 s, later .7 s; playback is a fixed 2.1 s
sample-count prefill. Reset discards all history/tails. The v1 ring
and settings are preserved. Stable public stem IDs vocals=3,
instrumental=4; incompatible bindings do not receive packets,
picker disables incompatible choices. New read-only
sound_stem_live_v2 reports delay_ms=2100; fanout_v1 unchanged.
Custom gains/mute/solo, instrumental and separate outputs available;
two-stem mixer mapping verified model-free, actual live mode toggles
not separately exercised. 40 successful requests replenish retry
budget. No global output-slot changes. No new dependency installation.

Red/green sample-exact short-readout tests at both rates, variable
packet sizes, reset/fresh prefill and blend endpoints; UBSan passed.
All 18 Python tests, v1/v2 socket/shape/cancellation, mix/dispatch,
overlap, transport recovery and exact three-type isolated registry
passed. Actual isolated module SHA256
0b9b0e339055e2bc2b9efb4382406c66e1618f0cd182d84083d68c32d27522d1.
Real resident pinned Mel-Band FP32 CUDA on synthetic stereo fixture:
- 10 s at 48kHz and 10 s at 44.1kHz: each 13 requests, 1000
  synchronized dispatch packets, 0 retries/drops, 2 valid subscribers,
  exact initial 2.1 s silence, same packet timestamps, reconstruction
  max error 5.96046e-8 relative to captured stereo at the exact sample
  delay. Both learned vocals and residual instrumental nonzero;
  unavailable drums binding received no packets. UUID picker and
  rename exercised. Parent in separate-output mode remained silent.
- 16 s at 48kHz, socket missing from 5 to 9 s: 15 requests, 2
  automatic retries, 1600 synchronized packets, 0 drops, both child
  streams silent in tested fault/fresh prefill intervals and nonzero
  together after recovery. Initial generation reconstruction max
  5.96046e-8; recovered reconstruction alignment not separately checked.
- 41 completed real model requests, server processing (including
  resampling) .2805–.3208 s, median .2975 s. 3600 instrumented parent
  callbacks: no observed allocations/frees/locks/waits/>10ms.
  p99 12.513/14.225/11.891 us, max .083481 ms.
- Actual v1 resident CUDA overlapping four-stem fanout rerun on
  same module, 24 s at 48kHz, 3 windows .401–.420 s, zero retries,
  2400 packets, zero drops and equal timestamps, parent silent,
  detached children silent. Callback p99 13.915us, max 26.397us,
  no observed allocations/frees/locks/waits/>10ms.

The checked-in tests/verify-stem-melband-obs.sh reproduces the same
acceptance commands (wrapper syntax checked; actual tests run
directly). This proves sample-stream latency, not physical speaker
latency, musical quality, actual multitrack recordings, concurrent
GPU pressure, long-duration robustness or full expanded acceptance.
New RoFormer module is not installed or pushed. Installed prior
0f0ba26 build remains unchanged. Next: real mixer switch/lifecycle
stress, shared worker/model provisioning and isolated native GGUF
candidate qualification.


## Local stem provisioning and live mixer qualification (2026-11-27)

Added tools/sound-stems and private explicit profiles for the two
qualified resident CUDA workers. Doctor checks actual imports and CUDA;
run starts one foreground model with the matching socket/geometry,
probe checks a real silent inference response. No downloads, environment
installation, CPU fallback or auto-start services. Explicit existing
safetensors package directory supported without importing a whole foreign
venv. SIGTERM and Ctrl-C clean up the owned socket, with inode guard.
Model-free config tests cover private mode, no overwrite, symlink and
unknown field rejection, model-specific arguments and occupied socket.
Real isolated launcher startup/probe/SIGTERM passed both profiles:
Demucs 481.8 ms client roundtrip (.366 s server inference), Mel-Band
313.8 ms client roundtrip (.2971 s server processing). Both cached
models strictly loaded with one actual CUDA worker per run. Neither
worker remained running afterward. Configured user's existing asset
paths at ~/.config/live-latent-lab-sound/stems.json (0600), installed
~/.local/bin/sound-stems symlink, doctor passed both actual paths.
No existing config or runtime overwritten.

On the b1fe392 isolated RoFormer module, real 48 kHz OBS mixer
switch test passed all seven modes: vocals, instrumental, custom
.5/.25 mix, solo, mute-over-solo, separate outputs, unity mix.
Parent samples exactly matched expected child sums in tested interior
intervals (max error 0); both raw children kept same continuous
timestamps and exact 2.1 s initial delay, 13 model requests,
1000 packets, 0 drops/retries, 2 subscribers. No observed callback
alloc/free/lock/wait/>10ms; wall p99 28.612 us, max .976 ms mostly
off CPU. Model-free suite rerun (23 Python tests), v1/v2 contract,
readout, mix, dispatch and registration passed. No new module installed
or pushed. Prior installed 0f0ba26 remains; RoFormer still staged.
Next: isolate native audio.cpp separation build/conversion; qualify
real named outputs and compare quality/compute. Concurrent CUDA
contention and long-duration robustness remain unqualified.


## Model-library browsing defaults (2026-11-27)

Reproduced Qt-free build ignoring its saved library preference with
real libobs property query. Shared reader now uses libobs config API
in both builds; Qt settings writes the same INI via safe save. No
Qt dependency added to baseline. RVC checkpoint/index picker uses
configured model library before its old voice-directory fallback;
Audio Diffusion dock uses selected existing directory before shared
model library fallback. No source model selections changed.

Local installed preference created privately (no existing file):
~/.config/obs-studio/plugin_config/live-latent-lab-sound/preferences.ini
with models=/media/myrqyry/Seagate Hub/AI-Library/Audio. Read-only
property query against installed 0f0ba26 binary confirmed real path.
Qt-free red/green actual picker test passed model/runtime directories
with spaces, missing model dir fallback and empty model selection;
new combined Qt-enabled seven-effect candidate registered nine IDs
and passed 12 model picker properties plus one runtime property,
and old Qt QSettings-written simple-path compatibility test. New
model-picker regression added to baseline CI; entire CI not run.
No actual OS dialog click-through or exotic legacy QSettings escaped
paths tested. New candidate staged; installed binary unchanged.

Follow-up regression found Qt legacy quoted directory names (comma)
were not decoded by libobs INI parser. Qt-enabled fallback preserves
legacy QSettings paths; new shared-format paths with comma work in
Qt-free and expanded builds. All three real picker harnesses passed.

## Native CUDA separation preparation (2026-11-27)

NVIDIA live skill catalog checked; no dedicated audio.cpp separation
or GGUF model-conversion skill matched. Cached v0.9.6 Colab server
matched its archive manifest hash but could not start (libnccl.so.2
missing). No system libraries installed. Isolated source build
26b8927 configured successfully with only roformer/demucs, CUDA
sm75, NCCL/graphs off; bounded compile stopped at 344/429 tasks after
240 s, before linking C API, CLI or GGUF converter. No native GPU
inference or GGUF conversion claimed. Existing installed runtime
unchanged, no build left running. Local continuation pointer:
`/tmp/sound-native-sep-latest`; retained isolated build and prepared
model, not committed binaries or private music data.

Actual cached Kijai checkpoint hash validated; two independent
layout preparations (684 input tensors to 696 output, split 12
QKV, omit 12 derived RoPE tensors) compared exactly equal, no
precision change. Three matching 2.8 s local music contexts and
FP32 CUDA reference produced twice, input and reference bytes
identical. Native C API benchmark compiled against source header
only; native link/run not yet possible. Reproducers and build
commands in docs/stem-model-families.md. Resume isolated build
before comparing native F16/Q8 or adding a live backend. Model
quality and GPU contention still unqualified.

## OBS-owned stem workers (2026-11-27)

Normal use no longer requires launching sound-stems in a terminal.
Both producers default to managed startup on incoming audio, using
the saved local profile or explicitly selected Python/model paths.
The model picker starts in the configured model library. Separate
mode preserves custom external sockets and never kills those workers.
Four Python worker scripts are installed as stem-enabled module data.
The launcher execs the configured local Python interpreter, with no
downloads, service registration, or CPU fallback. Private mode-0700
temporary socket/log directory, owned child PID and bounded teardown;
Linux parent-death signal prevents the child surviving OBS's death
(a crash may leave a private stale directory). One managed instance
per family, independent Stem Output children reuse its inference.
Cold startup holds the pipeline muted, then restarts the existing
sample-count prefill after model warmup. Configuration changes,
disable/detach, shutdown and 30-second inactivity release the child.
Worker snapshot procedure and refresh/retry controls added.
No additional work on the audio callback other than an atomic
activity increment and nonblocking wake on invalid generation.

Red/green owned-process tests cover readiness, cancellation, child
exit/reaping and cleanup; 24 Python tests, v1/v2 protocol, timeline,
mix, dispatch, recovery and three-type isolated registry passed.
Actual managed CUDA 48k stereo OBS tests use isolated copies of the
existing profile without a pre-launched service. First RoFormer run
passed; a subsequent attachment guard cached enabled state too early
in OBS construction, leaving Demucs silent. Corrected to query
actual enabled state on the worker. Final 36 s HTDemucs run: five
requests, four synchronized children, 3600 dispatch packets, zero
retries/drops, detach stops child outputs. Final 24 s RoFormer run:
first wet at 6.83 s including cold load, fixed 2.1 s sample delay,
26 requests, 2400 packets, two valid children, incompatible child
silent, zero retries/drops, reconstruction max 5.96046e-8. Both
private worker directories removed after tests. Across 6000 observed
callbacks, no allocations/frees/locks/waits/>10ms, worst measured
wall p99 90.699 us (Demucs), max 5.008 ms mostly off CPU. New
combined seven-effect module exact nine-type registration passed.
These are cold-start/fanout/cleanup tests, not full managed
idle-expiry, parent-crash, repeated enable/disable, simultaneous
GPU families or long-duration acceptance. The real old external
worker path was previously qualified; no new real external
acceptance in this pass. Optional runner:
tests/verify-stem-managed-obs.sh (syntax checked; same commands
executed directly). Native GGUF work unchanged.

## Native CUDA RoFormer (2026-11-27)

Resumed the preserved 26b8927 audio.cpp separation-only sm75 CUDA
build. All remaining 85 tasks completed; no Python/Torch/NCCL
linkage. Explicit model-spec lookup required for the prepared
safetensors directory; the generated F16 and Q8_0 GGUF embed it.
Real C API tests on three matching local music contexts verified
both named stereo outputs, finite PCM and reconstruction <=2.98e-8.
Warm median native FP32 226.3 ms, F16 140.5 ms, Q8_0 154.2 ms;
max relative RMS difference from FP32 PyTorch reference .0159%,
.0714%, .5091%. Sampled native process VRAM peaks 1300/892/712 MiB.
F16 436 MiB, Q8_0 235 MiB. Native timings exclude host resampling
and transport; reference agreement is not ground-truth quality.
Separate C++ helper uses resident native C API, same LLSTEM02
contract and sinc libsamplerate stereo conversion, no Python.
Initial 48k roundtrip exposed one extra upsampled trailing frame;
fixed exact host interval trimming and verified both GGUF variants
at both rates, malformed profile and nonfinite input rejection,
successful subsequent requests. Native-enabled build defaults to
F16 under the shared Model Library; explicit native model picker
and Python compatibility toggle, no silent fallback. Linux helper
and matched private runtime are staged by CMake; OBS module does
not link CUDA/Python/audiocpp. No existing runtime replacements.

Actual managed F16 native OBS runs at 48k and 44.1k, 24 s each,
no Python profile or pre-launched worker: default library picker
and backend selected, cold first wet 2.72 s both rates, fixed
2.1 s sample delay, each 32 requests, 2400 dispatch packets, 0
retries/drops, 2 synchronized stems, incompatible drums silent,
reconstruction max 5.96046e-8. Parent silent in split mode, child
processes and private directories cleaned on shutdown. 4800
observed callbacks no allocations/frees/locks/waits/>10 ms;
worst p99 37.950 us, max 3.001 ms mostly off CPU. Q8 actual socket
acceptance only, not live OBS. Expanded nine-ID registration passed.
24 Python regression tests and model-free transport/lifecycle suite
passed. Native-specific long soak, live fault/reload, multi-family
GPU pressure and real music quality remain unqualified. Demucs
still uses Python compatibility backend; no native four-stem claim.
No redistributable binary package qualification; locally built
runtime and licenses only. Native model assets not committed.

## Family-specific model picker folders (2026-11-27)

Corrected interpretation of the Model Library setting: retain the
shared library root, but browse the existing family subdirectory by
default. Explicit [ModelDirectories] overrides support already
stored external models; plugin-config models/<family subdirectory>
is a fallback before the shared root. Missing directories never
become chooser defaults. No selected model values changed.
Red actual libobs test reproduced shared-root picker; green expanded
test verified 15 model fields, runtime property unchanged, missing
folder fallback, existing per-plugin folder and invalid override
fallback. Qt-free and legacy Qt preference tests passed. Native
RoFormer harness now expects family-specific chooser root; its
actual automatic F16 model resolution unchanged. Local preferences
retain shared Audio root and add existing speech-model directories,
Demucs and Mel-Band compatibility paths, and RVC voice-library
override. All 15 local model properties passed read-only verification.
Whisper/Nemotron/Parakeet currently share their existing Mobile-Edge
model directory; no files were moved to force a new layout. No new
inference qualification implied.

## Fresh-install model folders (2026-11-27)

The preceding picker change relied on existing directories. Fresh
user with no preferences and no model folders reproduced empty
YAMNet Browse default. Corrected shared helper to lazily create
the corresponding family under the writable OBS plugin config
models/ directory. Existing explicit overrides and existing shared
library family directories retain precedence. No installer privilege,
model download or workstation path required. Only if local directory
creation fails does it fall back to shared root/system chooser.
Fresh native RoFormer default uses the same family directory;
RVC and DDSP defaults no longer populate nonexistent legacy model
paths that would override Browse. Existing valid legacy paths preserved.
Actual libobs clean-HOME/empty-config expanded and Qt-free tests
passed; all 15 model properties in expanded build resolve to
newly created directories, no model selected. Configured and legacy
quoted paths, runtime picker, missing override fallback, local
override regression and 9-ID registry passed. Added fresh baseline
test to CI; entire CI and graphical dialog click-through not run.
No changes to local user preferences or installed module in this pass.

## Unified default models folder (2026-11-27)

Supersedes the per-family fresh-install layout: one writable
OBS plugin config models/ directory, lazily created by Browse
property queries. No mandatory family folders, no preferences
file, no model moves. Existing custom library root, matching
existing subfolders and explicit family overrides remain supported.
Native RoFormer default loading uses the shared folder and also
recognizes its former optional subfolder when needed.
Clean HOME/empty-config expanded tests verify all 15 model picker
paths are identical, a single empty directory is created, no
preferences file is written; Qt-free, legacy Qt, custom library
and nine-ID registry passed. Actual fresh-config native CUDA
RoFormer F16 OBS test used a model in the flat folder, no saved
profile: 48 kHz, 24 seconds, 32 windows, zero retries/drops,
2400 synchronized packets, first wet at 2.76s, reconstruction
max 5.96046e-8; zero observed callback allocations/locks/waits.
Previous installed plugin and custom preferences untouched;
graphical file dialog click-through and full CI not run.

## Prefilled library settings (2026-11-27)

The Model library and Runtime library fields now display their
effective writable plugin-owned models/ and runtimes/ paths on
fresh installation, or existing configured paths. Shared helper
keeps chooser defaults consistent even in Qt-free builds. Editable
path fields, Browse and Reset; Reset restores the corresponding
default. Apply validates both existing absolute directories before
writing; automatic defaults saved as empty overrides for portability.
Explicit family overrides, selected source settings and existing
custom paths preserved. Red actual settings-page test reproduced
blank defaults. Green real module page in simulated OBS settings
dialog verifies prefill, directory creation, no premature preference
write, custom path Apply, invalid path rejection, Reset and picker
consistency. Added CI test; Qt-free, expanded fresh and configured
picker tests, legacy Qt preferences, actual local read-only picker
regression and nine-ID module registry passed. No full CI or native
OBS dialog click-through; no local module installation or push.

## Lowercase plugin branding (2026-11-27)

Display names, settings tab/heading, diffusion dock, manifest display_name,
buildspec displayName, documentation and registry assertions now use
lll.sound. Module display name is lll.sound. Manifest name is the
existing technical module ID. Package ID, binary filename, source IDs,
socket names, model/runtime paths and saved configuration unchanged.
Expanded nine-ID actual libobs namespace and module-name test passed
with packaged manifest; real settings page in simulated dialog passed.
No installation or push in this pass.

## Native local text translation (2026-11-27)

Optional STT-stage translation with a single module-owned native worker,
CTranslate2 4.8.5 (7f59ae1) and SentencePiece 0.2.0. No Python, HTTP or
external process. Local M2M-100 418M INT8 reference conversion pinned to
18e406c615ef2991fa74d53734bf66b0a6b10cb4; model.bin SHA256
a1826980fc5c037e69c7ac94fcb56c03001a66f380eb71863cc0a3879e71421b.
Model not committed. CPU INT8/FP32 and CUDA INT8/FP16 actual en/es/ja/fr
examples passed; one model load per test. Warm three-phrase elapsed
2095 ms CPU vs 134 ms CUDA, not a production quality/latency benchmark.
Initial "Hello world" probe was imperfect. Model-specific language
tokens, UTF-8/input limits, explicit device checks, bounded pending
requests, cancellation and 30s idle session release. Model-free worker
regression passes. Existing plugin failed translation-picker red test;
actual new isolated libobs module with CPU Whisper and GPU translation
passed 48 kHz JFK speech recognition, separate Spanish caption, hot
translation-only language change, original dry signal, mute, disabled
caption cleanup and missing-model recovery. First lifecycle run aborted
on GGML terminate-handler assertion during reopen; existing combined
plugin passed baseline, isolated standalone reopen did not reproduce.
Keeping Whisper runtime mapped (RTLD_NODELETE, already used by other
STT engines) while freeing model context passed full integrated rerun.
Native libraries and model are separately preserved in local SDK/cache
and shared Audio/Translation folder, without changing preferences.
Default combined build does not enable the feature. No installation,
push, non-SM75 GPU qualification, full GPU contention test, other
translation architecture, independent text input, multi-destination
fanout, OCR or TTS integration yet. See docs/native-translation.md.

## Hy-MT3 native translation adapter (2026-11-27)

Added optional official Tencent Hy-MT3 1.8B Q4_K_M support to the shared
translation worker and existing STT filter. Model revision
02969629feae5b30a9c084179517a5de188f8862, SHA256 matches upstream LFS
bae6e591103654ff43ef0de7d1492f6e6df1f955505f6bb2cc52e86fc399a942.
Source-only llama.cpp adapter uses pinned f2cc7282ce0042641df55e0e563b75e824e2b647
matched headers, private renamed SONAMEs, local deep-bound loading and
separate compilation unit. No external worker or server. Reproducible
SDK isolation script generated byte-identical qualified libraries,
with SHA256SUMS. No model or binary committed.

Native CPU and full CUDA offload (33/33 layers) passed five actual
translation fixtures, including the earlier problematic greeting.
CUDA warm 77–96 ms, first 147 ms, cold 639 ms; CPU 460–680 ms.
Actual 48 kHz OBS speech->Spanish Hy-MT3 route and full STT lifecycle
passed. 44.1 kHz test passed live Hy-MT3->M2M-100 switching, both model
paths retained, new identity output, no STT reload, mute, disable,
missing STT model recovery. Worker/backend reload and STT config
regressions passed; CT2-only and ordinary builds compile. SDK and
official model preserved locally. Only 24 language codes mapped,
Q4_K_M qualified (not Q8_0), no cross-platform or extended GPU contention
qualification, no installation or push. See docs/native-translation.md.

## Combined FARGAN and DAC44 profile (2026-12-02)

The local installed combined Linux module passed an independent
12-type registry check with native stem picker enabled, followed by
actual FARGAN audio processing, stereo dry mixing and silence
suppression with zero restarts. Both FARGAN and DAC44 coexist with
the prior expanded effects. This is local combined-module evidence,
not a clean-machine package or a full rerun of the other backends.
The optional build boundaries and default quarantine are unchanged.
See docs/fargan.md and docs/native-dac44-filter.md.

## Scylla v2 speech and Voice Studio interoperability (2026-12-03)

The existing unified TTS source now selects the optional local Scylla
LiteRT CPU worker, without registering a second speech source.
Fourteen trained choices, linked and independent two-parent blends,
import of Studio schema-1/2/3 design recipes, shared locale, seed,
Heun steps and speed. Expression presets, custom supported native
delivery and explicitly separate pitch/weight/resonance/air DSP,
or saved Studio style JSON. Full discovery and preference editing
remain in the separate Studio. No model downloads or fallback.
Requests use the dedicated owner-only Unix socket and a lazily created
resident dynamic preview model. Recipe/style files restricted to an
explicit local JSON design directory. Stop invalidates stale playback,
not the underlying in-flight native inference. See docs/scylla-tts.md.

Real pinned Scylla v2 worker qualification passed trained endpoint
WAV equality, independent conditioning, multi-parent recipe, styled
pitch direction, invalid path/design/locale rejection and recovery.
Combined native module with all existing effects built; registry
matched all 12 types. Isolated real libobs probe passed mode-specific
property visibility, trained speech, styled split blend, imported
recipe/style and stop/recovery: four completions, zero failures,
109536 initial host-rate frames, 85466 nonzero, zero bad timestamps.
Existing TTS option tests 4/4 and combined FARGAN/DAC44 CTest 5/5
passed. No claim of comprehensive other-backend or cross-platform
qualification. Local separate lazy worker configured and health-checked
without enabling login autostart; full combined binary staged, not
installed over the running OBS instance. No model assets, absolute
local deployment paths or worker unit committed.

### Direct multi-parent editing (2026-12-03)

Added native three-/four-parent Scylla mixture modes with separate
C/D parent selection and nested convex shares for linked or each
independent conditioning group. Existing two-parent arithmetic and
recipe imports remain compatible. Real worker tests 3/3: exact
three-parent imported recipe WAV parity, exact quartet one-hot
endpoint, duplicate parent rejection and previous style tests.
Real combined libobs probe: six completions, zero failures, both
new mixture modes and conditional controls passed; cancel/recover
passed. Full 12-type registry preserved, existing option tests 4/4.
The separate lazy worker was restarted with the updated protocol and
health checked. New qualified binary staged with SHA256; the running
OBS installation was not replaced. Discovery and preference editing
remain in companion Studio.

### Recipe catalog usability (2026-12-03)

Imported Scylla design IDs now appear in an editable native OBS list
when selecting an absolute recipe JSON path. Both file pickers start
at the plugin's scylla-designs configuration directory. Catalog
inspection is bounded to regular non-symlink JSON files, 64 KiB and
32 unique valid IDs; it runs only in the properties/control path.
The saved ID is not replaced on a failed catalog read. Relative paths
and manual ID entry remain available; worker validation is unchanged.
Red/green real libobs test verified listing, invalid/duplicate IDs,
missing/oversized/symlink files, style file mismatch, and existing
speech/Stop behavior. Six requests completed, zero failed; registry
preserved all 12 types. Qualified combined binary staged with checksum.
No worker, model or active OBS installation changes.

### Native Voice Explorer (2026-12-03)

Opt-in SOUND_SCYLLA_DOCK adds a Qt dock using the existing private
Scylla worker. Seeded 2–4-parent discovery (1–6 candidates), optional
saved preference profile guidance, actual neutral-style acoustic
measurements and contrast order. Individual local audition, exclusive
portable recipe save, explicit application to a chosen TTS source.
One asynchronous request, stale results suppressed on Stop; the worker
remains serialized and inference is not forcibly interrupted. Desktop
audio capture may include audition playback. Full feedback editing,
collection and favorite-neighborhood generation remain in Studio.

Real native worker tests passed deterministic discovery, profile-guided
selection, exact audition/import parity, invalid request and save
collision checks. Real Qt/libobs widget test passed actual candidate
rendering, metrics, isolated playback-boundary WAV, exclusive save,
target application preserving other settings, and cancelled-result
suppression. Actual isolated OBS frontend logged both Audio Diffusion
and Voice Explorer dock registration and plugin unload; OBS reported
two memory leaks on that isolated exit, not attributed to this module.
Registry retained all 12 types, six-request Scylla OBS probe and five
FARGAN/DAC44 CTest tests passed. Playback boundary used a recorder, not
audible speech. Full combined binary staged with verified checksum;
dedicated lazy Scylla worker restarted and health checked. Active
OBS plugin not replaced while OBS is running.

### Native selected-voice feedback and nearby variations (2026-12-03)

Voice Explorer now supports explicit Like, Reject and Clear on a
selected neutral candidate. Each rating creates an exclusive portable
profile snapshot, automatically selected as guidance; previous files
remain intact and no audio or passage is saved in profiles. Snapshot
files accumulate; review/removal of arbitrary historical entries and
full collection authoring remain in Voice Studio. Nearby variations
reuse the existing seeded convex neighborhood algorithm, selected
batch locale and passage, and descriptive acoustic ordering. The
worker still serializes inference and source changes require Apply.

Real worker tests 3/3 passed including profile replacement/clear
semantics, exclusive save, unchanged audition bytes after rating,
bounded nearby mixtures, existing synthesis and invalid inputs.
Real Qt/libobs dock test passed likes/rejects/clear, new immutable
profiles, actual variation rendering, save/apply, cancellation,
and isolated WAV delivery. All 12 source/filter registrations
preserved. Qualified complete binary staged with verified SHA256.
No real user ratings created, no live OBS plugin replacement.

### Native saved-profile review (2026-12-03)

The Voice Explorer reviews a validated portable preference profile
through the same private worker, without synthesizing speech. Lists
design names, locales, and explicit ratings. Removing a selected
historical entry creates an exclusive new profile snapshot and
preserves other entries and the original file. Changing the Guidance
path invalidates the visible review and selected entry. The worker
returns the new profile entries after each vote or removal. Review
and feedback do not change OBS source settings. No implicit ratings.

Real-model worker tests 3/3 passed including two-entry review/removal,
original profile bytes unchanged, invalid file/path rejection, exact
rated audio and existing discovery/variations/speech tests. Real Qt
dock regression passed profile review, stale-path invalidation and
historical removal in addition to discovery, variation, feedback,
save/apply and cancellation. Registry remains 12 types. Qualified
combined plugin staged with checksum, active OBS installation untouched.
Full recipe collection editing still remains in the companion Studio.

### Native saved voice collections (2026-12-03)

Voice Explorer opens portable schema-1/2/3 design books read-only,
lists IDs/shared locales, adds selected audition candidates, renames
and removes selected designs, and renders a stored voice for metrics,
audition and explicit source application. Edits create exclusive
new snapshots; older books and existing source references remain
intact. Duplicate IDs and unsupported locales are rejected; 32-design
cap and private design-root validation remain in force. Original
recipe weights are not changed by renaming. No automatic source
update, model download or preference feedback.

Real worker tests 3/3 passed including collection review, two-design
snapshot, collision/duplicate/path rejection, renamed audition exact
WAV parity and removal. Real Qt/libobs dock test passed collection
add/reopen/rename/render/audition/apply/remove, stale selection
invalidation, source isolation and previous discovery/profile tests.
Registry retained all 12 types. Combined qualified binary staged
with checksum. Active OBS installation untouched; no new model assets.
Arbitrary stored-weight editing/static export remain in Voice Studio.

### Native saved conditioning editor (2026-12-03)

Voice Explorer edits a saved design's two-to-four trained parents
and nonnegative relative weights, with individual inheritance or
override of identity, prosody and vocoder groups. Saves normalize
enabled groups, validate distinct parents and shared locales, and
create a new exclusive collection snapshot without changing voice
IDs or other entries. Unchanged legacy pair recipes retain their
scalar representation. Existing source references are untouched.

Real model worker tests 3/3 passed: modified conditioning changes
speech, exactly matches the imported edited recipe, rejects invalid
weights/duplicate parents/ID changes, and preserves original books.
Full Qt/libobs test passed normalization, all-zero rejection, legacy
roundtrip, four-parent independent override and saved-weight
editing followed by render/audition/apply. All 12 registry types
preserved. Combined binary staged with checksum. Static model
export remains in Voice Studio; active OBS installation unchanged.

### Native static model export (2026-12-03)

Voice Explorer exports a nonempty collection to a new local ordinary
LiteRT bundle using the existing qualified Scylla exporter. Retains
14 trained voices and custom designs; leaves live model and sources
unchanged. Confined named destinations under design-dir/exports;
rejects invalid names, existing destinations, and inadequate free
space (conservative staging estimate plus 2 GiB reserve). No
download or persistent test bundle. Export is serialized with
speech, explicit, and not cancelled by Stop; style remains separate.

Real worker suite 3/3 passed, including actual 16-voice export,
independent native synthesis with byte-identical edited-voice PCM,
invalid destination and low-space rejection. Full Qt/libobs dock
test passed actual 15-voice export, collision handling, source
isolation, and all previous explorer operations. All 12 registry
types preserved. Combined binary staged with checksum; active
OBS installation unchanged.

### Bounded Voice Explorer audition reuse (2026-12-03)

The Scylla worker reuses the existing Studio ClipCache and exact
neutral preview key for discovery, variation, collection rendering
and audition. Bounded to 48 WAV entries and 16 MiB of audio bytes;
no disk cache or ordinary TTS utterance caching. Cache is cleared
on worker close. Real-model red/green qualification observed three
native renders on repeated discovery before the change, zero after.
Cold initial three-candidate discovery 4690.2 ms; repeat 20.6 ms
(includes descriptor calculation; cold setup contributes to the
first measurement). Repeated auditions and aliases bypassed native
render; changed text missed, and uncached synthesis matched cached
PCM. Full real worker suite 3/3 and complete Qt/libobs dock
qualification passed using the previously staged Scylla binary.
Worker-only change, no C++ rebuild. Concurrent spectral commit
0606f3d is newer than the staged f59c5f4 binary; do not deploy that
older candidate as the latest combined plugin. Active OBS remains
untouched; combined requalification is needed before installation.

### Combined Scylla / spectral requalification (2026-12-03)

The complete combined Linux binary (SHA256
a47c6c7ce8a27a4c79bf0aba9ffa721f4cb729acf25fcb355d4e1ddd5ed4a806)
includes the newer Gotrax selection and the full Scylla dock.
Verified against current source registry probe: all 13 expected
types (the older cached probe omitted the vocal source). Actual
isolated worker/libobs tests passed Dandy and Gotrax speech and
vocal playback, six Scylla speech completions, all explorer
operations including model export, four speech-option tests and
five native FARGAN/DAC44 CTest cases. Real Scylla cache/model
qualification remains valid. This is the same binary as the
parallel spectral qualification; no conflicting code edits.
A checksum-verified combined candidate with logs is retained
locally; no unresolved dynamic libraries in ldd. Active OBS
installation unchanged because OBS remains open. No comprehensive
requalification of every unrelated backend claimed.

### Local combined installation (2026-12-03)

With the user's explicit authorization, closed the idle desktop OBS
normally through its window manager, backed up only the existing Sound
binary, and atomically installed the qualified combined module
(SHA256 a47c6c7ce8a27a4c79bf0aba9ffa721f4cb729acf25fcb355d4e1ddd5ed4a806).
Current source changes since the candidate were documentation and tests
only; worker source hashes matched. Existing runtime libraries, model
assets, locale data, scene configuration and service definitions were
not replaced. Installed binary matched the candidate and the isolated
registry probe passed all 13 types against installed data. Normal OBS
desktop restart reached Startup complete and registered Voice Explorer
and Audio Diffusion; process maps confirmed the installed Sound module.
Both local speech workers remained active. Previous binary and checksum
are retained in the local OBS plugin-backups directory. No subjective
listening or comprehensive other-plugin qualification claimed.

### Expressive Voice Explorer audition (2026-12-03)

Added an explicit audition-only preset selector to the native dock.
The worker accepts a built-in expression and includes its effective
style in the bounded audition key; legacy neutral requests remain
compatible. Discovery metrics and feedback stay neutral, and Apply
does not change source expression. Red tests reproduced rejection of
the new request and missing dock control. Real model worker suite
4/4 passed, including styled audition vs independent source PCM parity,
neutral recovery, cache separation and invalid preset rejection.
Full Qt/libobs dock regression passed (actual WAV through isolated
player boundary, unchanged metrics/source, neutral feedback controls).
Six Scylla source utterances completed without errors; current
registry matched all 13 types; all five FARGAN/DAC44 CTest cases
passed. Combined candidate checksum and dependency inspection retained.
No subjective listening or unrelated backend requalification claimed.

### Local expressive audition installation (2026-12-03)

Installed qualified combined module from 6fa4fed while desktop OBS
was closed, preserving existing data, models and runtime libraries.
Installed SHA256 eeabf269befdd4c6a13328453761a4e72834d3e550cde6ed62b70d5d11562f12.
The previous module is retained with a verified checksum in the
local plugin-backups directory. Actual installed module registration
against installed data passed all 13 types. Restarted only the local
Scylla service to load the updated worker; both Scylla and spectral
services are active. Real installed-worker socket audition returned
nonzero 24 kHz mono PCM16 for neutral and lower-pitch presets, with
different WAVs and exact neutral recovery. Synthetic test passage;
no persisted recipes or ratings created. OBS remained closed;
desktop startup for this revision and subjective listening not tested.

## Split ONNX streaming RVC and local preparation (2026-12-05)

Separate experimental source ID `lll.sound.stts_rvc_streaming_filter`;
legacy GGUF RVC remains unchanged. Explicit Linux experimental build,
native CUDA helper, 150 ms processing blocks, fixed 450 ms dry transport
delay after activation, native 32/40/48 kHz v2 F0 voices and fixed 40 kHz
worker output. Trusted local voice packages, exact graph integrity gate,
bounded worker lifecycle, typed faults and explicit recovery. Actual
isolated OBS conversion and mixed Sight motion tests passed; earlier
headroom failures are preserved. Fixed-context encoder and opt-in ORT
session dimension specialization passed numerical comparisons, CUDA
placement and real OBS/mixed tests. GPU-resident bridge remains experimental
after a failed dynamic-graph timing run and a passing static-graph mixed run.

The explicit FCPE alternative passed 133 paced blocks, three native-rate
voice/OBS trials, and a 25-second Sight overlap (167 hops, zero retries
or queue faults). Native median 34.49 ms vs RMVPE 46.66 ms; p99
79.03 vs 52.23 ms. Mixed last-hop sampled median 31.4 ms. FCPE neural
operators run on CUDA with CPU STFT. RMVPE remains the standard helper.
SwiftF0 is benchmark-only. The one-command local preparation CLI
reproduced all three previously qualified voice exports byte-for-byte,
checks parity and package integrity, and refuses invalid assets/overwrites.
Python is needed for offline conversion, not live inference. No runtime
model download, new deployment or bundled models. Complete cross-rate
matrix, long-duration reliability, real neural model swap, semantic wet
alignment, listening tests, retrieval and native import UI are outstanding.
See [streaming OBS](docs/rvc-streaming-obs.md),
[pitch and preparation](docs/rvc-streaming-pitch.md),
[static encoder](docs/rvc-streaming-static-encoder.md) and
[session dimensions](docs/rvc-streaming-session-shapes.md).

### DAC44 experimental optimizations

See the separate [decoder crop](docs/dac44-decoder-crop.md),
[partial encoder reuse](docs/dac44-encoder-specialization.md),
[compact CUDA arena](docs/dac44-compact-arena.md) and
[mixed Sight/Sound](docs/sight-sound-contention-qualification.md)
qualification reports. Default behavior unchanged; optional paths
require their exact model/worker contracts and explicit activation.
No full combined acceptance run or new production installation
is implied by these individual results.

### Streaming RVC feature retrieval (2026-12-05)

[Native IVF-Flat retrieval](docs/rvc-streaming-retrieval.md) is an explicit FCPE helper/package at fixed 50% blend. Three real indexes passed independent numerical comparison, native paced and isolated OBS tests; large Soothsayer index passed actual 25-second Sight overlap (167 hops, zero faults/retries). Standard helper rejects a retrieval package; existing dry delay unchanged. No model/index publication, live blend slider, perceptual quality or complete endurance qualification.

### Live streaming RVC retrieval controls (2026-12-05)

[Live strength and unvoiced protection](docs/rvc-streaming-retrieval-controls.md)
available with the explicitly selected updated retrieval helper and
package. New opt-in control message preserves existing RVS1 audio
geometry and disabled-mode helper compatibility. 10,201 control pairs
round-trip; malformed controls and ordinary helper rejection verified.
Actual libobs deterministic markers and neural Miku (48 kHz host) /
Soothsayer (44.1 kHz host) pass live changes without model reactivation,
zero queue faults/retries, exact dry delay. 6000 instrumented callbacks,
no observed allocations/locks/waits. No production install or new
perceptual/endurance qualification.

### Native OBS streaming RVC preparation (2026-12-05)

[Prepare a local voice inside OBS](docs/rvc-streaming-import-obs.md)
connects the existing offline Python checkpoint converter, pinned
template selection, fixed encoder specialization, native verification
and optional FCPE retrieval index pairing. Native property buttons
start, cancel, refresh and explicitly apply preparation without
blocking the audio callback. No auto-activation, network downloads,
overwrite or bundled model assets. The final package owns its voice
graphs and links trusted shared assets. Actual native property-action
qualification passed for Soothsayer FCPE/indexed at 48 kHz host
(two trials) and Mabel RMVPE/no index at 44.1 kHz host. Active Miku
preserved during preparation, new generation only on explicit Use,
repeat-import failure and real cancellation preserved active voice.
10950 observed audio callbacks, zero queue faults/retries or observed
callback allocations/locks/waits. Preparation requires explicit local
Python, compatible pinned templates and matching helpers. No production
installation or full combined suite in this pass.

### Streaming RVC local voice library (2026-12-05)

[Local voice library](docs/rvc-streaming-voice-library.md) adds explicit
shared setup in existing Sound preferences, inherited source defaults,
asynchronous bounded metadata discovery, checkpoint/index form filling,
and prepared package selection with the corresponding configured helper.
Actual local inventory: 17 checkpoints, 13 same-name index header
matches, 21 prepared package candidates. Candidate metadata is not
integrity verification. Isolated libobs fixture and actual indexed
CUDA package selection passed (4200 callbacks, zero faults/retries,
no observed callback allocation/lock/wait). Actual real trial preserved
active Miku during discovery and switched to indexed Soothsayer only
on Use. Ordinary RMVPE 44.1 kHz follow-up skipped due to GPU contention.
No production preference changes, installation or full Sound suite.

### Streaming RVC library preflight (2026-12-05)

[Offline setup and package checks](docs/rvc-streaming-library-preflight.md)
validate pinned preparation dependencies and require actual native
package verification before explicit library Use. Checks keep the
active model unchanged and reject failed or stale helper results.
Actual 48 kHz CUDA trial passed all six preflight checks during live
Miku conversion; explicit indexed Soothsayer activation failed GPU
headroom admission after competing usage increased. Separate 44.1 kHz
protocol fixture handoff with actual offline native verification
passed generation 1/2. 7400 observed callbacks across both trials,
zero queue faults or observed allocation/lock/wait; do not count
the fixture as neural conversion qualification. No atomic GPU
handoff or rollback, full suite or production install.

### Recoverable streaming RVC voice selection (2026-12-05)

[Explicit voice restoration](docs/rvc-streaming-restore.md) remembers
the last successfully activated helper/package/retrieval mode and
allows restoring it through OBS settings after a failed or pending
selection. Typed fault explanation and manual status refresh included.
No duplicate resident GPU model, automatic rollback or CPU fallback.
Final isolated protocol tests pass simulated GPU denial and pending
startup cancellation. Actual indexed Miku restoration after missing
model initialization: first 48 kHz trial had one wet underrun and
automatic recovery; repeats at 48 and 44.1 kHz passed generation 1/2
with zero queue faults/retries and exact dry delay. Four passing
trials, 9600 observed callbacks, no observed callback allocation,
lock/wait or over-budget callbacks. Actual failure retained; no forced
real GPU denial, full mixed endurance suite or production install.

### Streaming RVC resident-model underrun recovery (2026-12-05)

[Resident recovery](docs/rvc-streaming-resident-recovery.md) discards
late wet audio and resets the already loaded worker when a pure
underrun leaves a valid complete socket exchange. Same 450 ms dry
delay, 300 ms live socket deadline, three-attempt shared recovery
budget and no new callback work. Actual libobs fixtures pass at
both host rates; repeated stalls exhaust the budget and timed-out
exchanges retire the child. Native Miku FCPE with controlled delayed
replies passes at 44.1/48 kHz, including final hardened 48 kHz build.
One observed underrun and resident reset, original generation retained.
12600 instrumented callbacks across nine passing trials, no observed
allocation/lock/wait or 10 ms overrun. Original intermittent restore
failure root cause still unknown; natural sustained contention and
full combined suite not newly qualified. No production install.

### Streaming RVC cooperative GPU cadence (2026-12-05)

[Optional RVC audio pressure](docs/rvc-streaming-audio-pressure.md)
reuses the existing Sight consumer with 100/75 ms hysteresis and
in-flight observation, preserving the default-disabled policy and
DAC44 thresholds. Unit and enabled/disabled OBS fixtures passed.
Actual 25-second Miku FCPE/Sight CUDA controlled-pressure trial:
167 hops, zero retries/queue faults, actual Sight cadence cap
observed, four CUDA sessions and real matte/pixel changes.
Injected 125 ms reply timing is not a natural workload comparison.
No increased delay, no production installation or full combined suite.

### Installed RVC natural-load adaptive comparison (2026-12-05)

Four matched real 25-second mixed trials of installed Sound/FCPE and
Sight CUDA passed (668 stress hops, 12800 observed callbacks, no
queue faults/retries, no pressure cap needed). No comparative adaptive
speedup established. New optional complete-hop trace gate and
deterministic summary tests pass. Planned traced mixed pair skipped
for VRAM; separate actual traced audio-only run FAILED with two
underruns/retries and two over-budget wall callbacks, despite valid
complete trace. Resident reset observed; source of stalls unresolved.
Details and preserved failures in
[cooperative cadence qualification](docs/rvc-streaming-audio-pressure.md).
No runtime changes or production install.

### Streaming RVC host/child timing attribution (2026-12-05)

[Paired transport timing](docs/rvc-streaming-transport-timing.md)
adds opt-in bounded PID/sequence traces on the native control paths,
including inference wall/main-thread CPU and accepted wet write.
Unit and parser tests pass; actual FCPE CUDA audio-only and mixed
Sight runs pass 200 stress hops, 296 paired conversions including
warmups, 292 accepted wet writes, no missing/partial records and
4400 observed callbacks with zero queue faults/retries or observed
callback allocation/lock/wait/over-budget events. Original natural
underrun cause unresolved; no GPU kernel timing, policy change
or production install in this pass.

### Native RVC stage timing (2026-12-05)

[Stage diagnostics](docs/rvc-streaming-stage-timing.md) add bounded
opt-in native wall/CPU/context-switch checkpoints and strict paired
trace validation. FCPE/RMVPE/retrieval helpers build; actual FCPE
audio-only and mixed Sight tests pass 200 stress hops, 296 conversion
records including warmups, 4400 observed callbacks with zero
underruns/retries and no observed callback allocation/lock/wait or
over-budget events. Decoder is largest measured stage. Restricted
Linux perf and disabled schedstats unchanged; no pure GPU timing or
original stall attribution. No policy change or production install.

### Experimental native RVC decoder mixed precision (2026-12-05)

[Precision qualification](docs/rvc-streaming-decoder-precision.md)
preserves the FP32 excitation ancestor graph and converts the
synthesis tail to FP16. Blanket FP16 and node-block-list failures
retained. Eight seeded numerical cases pass; actual CUDA decoder
median 16.794 to 6.914 ms in isolated profiling benchmark.
Separate unseeded local package passes native integrity and actual
OBS audio-only comparison, 34.052 to 24.582 ms median stress hop,
200 stress hops, 4400 callbacks, zero faults/retries. No production
change or install; other voices, mixed Sight, listening and full
suite not qualified.

### Streaming RVC multi-rate precision matrix (2026-12-05)

[Matrix qualification](docs/rvc-streaming-precision-matrix.md):
additional Soothsayer/Mabel decoder precision tests pass all 16
cases, 24 total including prior Miku; real OBS at 44.1/48 kHz and
indexed Miku live controls pass. Actual mixed Miku/Sight pair
passes 200 stress hops, candidate median 34.588 -> 24.802 ms,
p99 worsens 43.897 -> 54.142 ms. 7900 observed callbacks across
five actual tests, zero queue faults or observed alloc/lock/wait/
over-budget. Upstream broad FP16 failures preserved; explicit
MatMul/Gemm islands pass 14 feature cases, modest isolated
improvements only. No shared graph changes or production install.

### Streaming RVC qualified precision import (2026-12-05)

[Optional decoder report](docs/rvc-streaming-precision-import.md)
integrates a previously qualified mixed-precision decoder into
the existing CPU-only preparation path. Exact source/candidate
hash and numerical report gate, owned graph bytes, retrieval
rebinding, native verification before publication. Actual
Soothsayer indexed import/activation passed after fixing a too-short
probe wait; 3950 callbacks with no faults/retries or callback
alloc/lock/wait/over-budget. Actual default FP32 import and wrong
source report rejection pass. No live settings change, production
install, in-OBS CUDA qualification or full combined suite.

### RVC prepared-package precision discovery (2026-12-05)

[Direct optimized copy](docs/rvc-streaming-precision-import.md)
reuses a bounded trusted qualification root or explicit report to
clone a verified existing prepared voice, without checkpoint/template
reimport or GPU preparation. Source/candidate hashes, owned graphs,
retrieval binding and native gates before atomic publication.
Actual isolated indexed Soothsayer library discovery/copy/activation
passes with Miku continuity, duplicate rejection and 2700 callbacks
without observed queue faults/retries or callback alloc/lock/wait/
over-budget. Ordinary explicit-report CLI copy and recursive-copy
rejection pass. No production install or full combined suite.

### RVC managed decoder qualification (2026-12-05)

[Managed CUDA qualification](docs/rvc-streaming-precision-import.md)
adds explicit cancellable library qualification with private GPU
init lease, 5000 MiB headroom gate, inherited device-mask respect
and atomic no-replace publication. Ordinary preparation remains
CPU-only. Actual OBS-driven Soothsayer CUDA benchmark passes all
eight numerical cases and publishes the known candidate digest;
protocol-fixture audio remains continuous, 1500 callbacks with
zero queue faults or observed callback alloc/lock/wait/over-budget.
Actual clone verifies, hidden-device and busy-lock rejection and
real CLI cancellation pass. No simultaneous neural qualification,
production install or full combined suite.

### RVC precision-aware voice selection (2026-12-05)

[Voice library selection](docs/rvc-streaming-precision-import.md)
adds bounded precision-report metadata discovery, precision labels,
and related-variant review selection based on decoder provenance
and encoder/index/rate/pitch identity. Metadata is not verification.
Actual OBS Miku-to-mixed-indexed-Soothsayer selection, stale original
verification rejection, fresh native verification and activation
passed. 2500 callbacks, exact dry alignment, no queue faults or
observed callback alloc/lock/wait/over-budget. No production
installation or full combined suite.

### Mobile RVC native extraction and scheduling screening (2026-12-05)

[Mobile RVC research](docs/rvc-mobile-native-research.md): pinned
external native checkpoint reader matches 1371/1371 tensors and
all configs on three actual trusted voices, repeated; no production
parser adoption (bounds hardening outstanding). Optional ORT
spin-stop and process CPU measurement qualify four 15-second
actual CUDA native socket trials, 400 stress hops with no misses.
Modest CPU reduction, inconsistent latency tail; default unchanged.
No Android integration, OBS mixed test, install or full suite.

### Restricted Mobile RVC checkpoint reader (2026-12-05)

[Native reader hardening](docs/rvc-mobile-native-research.md) adds a
pinned MIT test-only dependency with checked archive and tensor
bounds, constrained pickle containers and resource limits.
Final ASan/UBSan targeted bounds and 12 malformed cases pass,
three actual local voice checkpoints match 1371/1371 tensors and
configs exactly against weights-only torch. Not a general safe
pickle parser; no production integration, install or full suite.

### Experimental PyTorch-free RVC preparation (2026-12-05)

[Native template path](docs/rvc-native-template-import.md) adds
explicit standalone C++ extraction and NumPy substitution, with
existing template and package gates. Three local voices pass 1062
initializer comparisons, six identical graph topologies and 18
seeded primary output comparisons; masks exact. Full indexed
Soothsayer preparation with torch imports blocked and actual OBS
CUDA retrieval controls pass, 1500 callbacks without faults.
Old precision report rejected on changed decoder hash. Default
torch unchanged, native CLI opt-in only. No production install
or full combined suite.

### OBS native RVC checkpoint backend (2026-12-06)

[Native preparation](docs/rvc-native-template-import.md) now has
a bundled extractor, explicit experimental backend and matching
setup preflight. Actual staged OBS import and indexed activation
with torch imports blocked passes, 4950 callbacks without queue
faults/retries; 25 mostly-off-CPU slow wall observations. Fresh
native decoder qualification passes eight cases, 12.511 -> 5.560
ms isolated median. Optimized indexed package verifies and real
OBS retrieval controls pass 1500 callbacks without faults.
Default Torch remains, no production install or full combined suite.

### Mobile RVC-inspired decoder experiments (2026-12-06)

[Decoder experiments](docs/rvc-mobile-decoder-experiments.md):
test-only ONNX polyphase rewrite passes 36 CPU geometry and
32 CUDA waveform comparisons, no consistent speedup; candidate
graphs larger. Native single-harmonic source fails paired CUDA
waveform parity at interrupted pitch for all three voice rates.
Actual FP64 accumulation of original increments diagnoses phase
drift. Preserve rejected candidates and evidence; no live engine
changes, production install or full suite.

### Experimental stabilized RVC phase synthesis (2026-12-06)

[Phase-stabilized synthesis](docs/rvc-phase-stabilized-synthesis.md):
restricted test-only FP64 accumulation/wrap keeps original noise
and synthesis weights. Four actual CUDA decoder screens pass
phase-accuracy and repeatability; all five new ops on CUDA.
Actual original/stabilized native Miku paced trials each pass
100 hops and resident reset. FP64 cost and intentional waveform
changes; listening pending. No installed or live-engine change.

### Lossless compact RVC retrieval (2026-12-06)

[Compact retrieval](docs/rvc-compact-retrieval.md) adds opt-in
runtime-guarded AVX/F16C vector storage, rejecting lossy input.
Three actual indexes pass bitwise storage checks, 2832 frame
comparisons with exact output and neighbor ordering, half vector
payload. Synthetic sanitizers/default gates pass. Actual OBS
controls pass paired runs; final compact native CUDA 100/100
paced hops, marker confirms activation. No production install,
UI setting, or full combined suite.

### Automatic lossless RVC retrieval (2026-12-06)

Compact storage is now automatic, with full precision retained
for incompatible indexes or unsupported hardware. No environment
setting. Actual three-package verification selects fp16-lossless;
late-list recovery, sanitizer and package regressions pass.
Actual default CUDA Soothsayer 100/100 paced hops and reset pass.
No new OBS host run, production installation or push.

### brosoundml native backend evaluation (2026-12-06)

[Native backend screen](docs/brosoundml-native-screen.md) records
a pinned external CUDA build, seven sibling dependency revisions,
five passing weight-free listening tests and actual CPU/CUDA
synthetic PhonemeNet session-isolation tests. Real local speech
shared-front-end probe passes 456 frames and packetization/reset
parity. RAVE/YuE2 and trained recognition not qualified; upstream
snapshot concurrency needs worker ownership. No production
dependency or installation.

### Trained brosoundml and bounded RAVE context (2026-12-06)

[Trained model screen](docs/brosoundml-trained-screen.md): actual
CPU/CUDA trained PhonemeNet and WakeWord shared/direct parity,
limited synthetic speech accuracy with misses and duplicate
wake events; license restrictions retained. Real magnets RAVE
conversion via recovered historical converter, CUDA encoder/
decoder/noise/stereo parity passed. 100-hop deterministic CUDA
split-context test matches full-clip waveform within 2.5e-6
peak; median 2.148 ms per 42.667 ms hop. Latent edit WAVs
preserved. No trained model shipping, production install or OBS
integration.

### STT recognition runtime guidance (2026-12-07)

Native Properties and the additive sound_stt_runtime_v1 procedure
expose generation-aware readiness, actual selected device, disabled/
detached state, observed mute suppression, missing model/runtime
assets and general backend/worker errors. Existing transcript and
relay procedures remain unchanged. Diagnosis runs after failed native
open, not in the audio callback. The real-model test also reproduced
a coalesced disable/re-enable leaving capture admission closed;
the worker now reopens admission after resetting the current ready
session. No new audio-callback work.

RED missing status on actual combined module; initial implementation
also failed rapid toggle readiness. GREEN isolated STT build with
Whisper and optional Zipformer: native properties and status with
local CPU Whisper model, unset/missing path, ordinary and rapid
toggle, detach, and a separate module without sibling runtime.
Existing four-backend property layout and 48 kHz actual Whisper
JFK/advanced decoder regression passed (caption routing, dry audio,
mute, missing model/recovery). Final status placement-only change
retested both status fixtures. No new 44.1 kHz, GPU or other backend
inference qualification, combined rebuild, actual desktop UI or
live install. The new status regression is wired into the existing
STT qualification script; the full script was not executed.
Evidence /tmp/sound-stt-status.PgWm7E/{red,green,green2,green3,missing-runtime,ui,obs48}.log.

### YAMNet native model and delegate guidance (2026-12-07)

Properties refresh and additive sound_yamnet_runtime_v1 expose
requested vs selected delegate, missing/unset model or runtime,
load/worker/resampler/inference failures, loading, overload, waiting,
fresh/expired classification and disabled status. The diagnosis runs
on the worker after native open fails. Existing category/result/device
ABIs, provider selection and bounded recovery retained; no audio
callback changes.

RED actual module lacked status; GREEN full staged public Linux
profile passed with exact documented MediaPipe 1.2.3/YAMNet hashes,
44.1 and 48 kHz CPU classification, all 521 categories, native
property refresh, missing model/runtime, expiry, unchanged stereo,
hot reload, automatic recovery, three-retry limit and manual recovery,
initial missing-model recovery and capture/registry tests. Additional
48 kHz Auto actually selected CPU; explicit GPU request failed closed,
no delegate selected, dry audio preserved. This does not qualify GPU
inference, actual desktop Properties presentation or a fresh combined
build. No installed module, model or scene changes. Evidence:
 /tmp/sound-yamnet-status.dBMoGi/{red,green,profile,auto,gpu}.log.

## Experimental native Moshi TTS reader

See docs/native-moshi-preflight.md#sound-reader-integration.
Actual CUDA whole-utterance synthesis through the existing private
reader and OBS source passed in external and managed configurations.
Three completed, zero failed, Stop during inference, recovery,
shared reader PID and teardown verified. Hard idle eviction 20.46 s
despite Keep warm. Initial extended idle test encountered one
unexplained 503, repeat passed. Local-only fixed voice and ASCII
scope; explicitly provisioned runtime, no automatic distribution.
No production install/restart, full effect matrix or duplex claim.

### Optional Moshi streaming PCM

Actual CUDA stream and isolated OBS playback passed, including
byte-identical WAV equivalence, early playback, cancellation and
recovery, three completed/zero failed/zero underruns. Warm first PCM
0.413 s, warm OBS prebuffer 1.308 s in separate runs; cold OBS
prebuffer 5.650 s. One initial post-cancel 503 did not reproduce on
repeat; cause unconfirmed. Default WAV and Zonos protocol fault
regressions passed. Default off, local-only, fixed voice and ASCII.
See docs/native-moshi-preflight.md#incremental-pcm-playback.

### Experimental Moshi CUDA recognition
Actual STT-only libobs module passed paced audio at 48/44.1 kHz,
partial/final caption routing, CUDA0 status, unchanged dry audio,
zero dropped samples, mute/silence, missing model and epoch
cancellation/recovery. Cold launch validates all four pinned model
artifacts. Explicit native worker/runtime and model root required;
no distribution or automatic fallback. Concurrent Moshi STT/TTS,
live microphone quality, full effect matrix and packaging unqualified.
See docs/native-moshi-preflight.md#obs-stt-filter-integration.

### Moshi concurrent residency qualification
Separate CUDA sampled peaks: STT 2762 MiB, TTS 4362 MiB;
combined estimate 7124 MiB exceeds observed free VRAM
(about 5.7–5.8 GiB). Exclusive admission and sequential handoff
passed twice. Experimental standalone CPU STT + CUDA TTS
coexistence worked, but CPU recognition was below real time at
four and eight threads. CPU is not an OBS backend option;
GPU admission unchanged. Full duplex and production concurrent
speech remain unqualified. See docs/native-moshi-preflight.md.

### Experimental local Moshi quantization
Offline derivative STT Q4 and transformer-only TTS Q4 passed native
limited content/PCM checks; measured separate peaks 1406/2870 MiB
versus original 2762/4362. All-matrix Q4 TTS rejected (no recognized
speech despite non-silent repeatable PCM); default original TTS
regression passed. Mixed CPU Q4 STT improved but still below real
time. Existing pressure lock still refuses concurrent CUDA loading.
No UI exposure, concurrent allocation qualification or distribution.
See docs/native-moshi-preflight.md#local-weight-quantization-and-memory-qualification.

### Experimental simultaneous Moshi CUDA pair
Exact Q4 recognition and selective Q4 synthesis ran concurrently
in two native children sharing one canonical exclusive pressure lease.
Final peak 4276 MiB, minimum 1325 MiB free, three streamed rounds,
cancellation with surviving recognition and final lease release passed.
Original unpaired inference regressions passed. Concurrent synthesis
slower than real time; not yet exposed through OBS or a production
supervisor. See docs/native-moshi-preflight.md#coordinated-simultaneous-cuda-residency.

### Experimental paired Moshi OBS STT/TTS
Explicit Q4 STT selection and paired managed reader TTS option now
share the canonical pressure reservation. Actual combined module
and staged reader passed at 48/44.1 kHz: recognition with audible
streaming synthesis, zero underruns, Stop, surviving listener and
final lease release. Adaptive 2.6–4 s PCM prebuffer; warm playback
start about 3.1 s in tested concurrent case. Existing default
selection retained. No claim of arbitrary long speech, forced
crash recovery, microphone/echo cancellation, PersonaPlex or
packaged distribution. See docs/native-moshi-preflight.md#paired-obs-stt-and-tts.

### Paired Moshi longer replies and recycling
Actual extended 48 kHz libobs test reproduced the two-second
boundary timeout at native TTS recycle. Paired mode now waits up
to 15 s at phrase boundaries and reports generating while waiting.
Both chunks completed (13.52 s PCM), native PID changed, 7.86 s
audible reload pause, zero failures/underruns/dropped STT samples,
repeated recognition and final reservation release. Ordinary
routes keep the two-second wait. Extended 44.1 kHz and STT recycle
not yet qualified; no full-duplex or gap-free speech claim.
See docs/native-moshi-preflight.md#paired-obs-repeated-turns-and-worker-recycling.

### Paired Moshi extended residency
Explicit paired Q4 managed TTS worker now permits 16 requests instead
of four. Actual CUDA alternating WAV/stream test passed all 16 with
identical repeated PCM, stable sampled residency 2870 MiB and
normal retirement. Extended 48 kHz libobs test kept the same native
PID through the long reply, reducing the boundary pause from 7.86 s
to 0.774 s, zero failures/underruns/dropped STT samples, Stop and
final lease release passed. Ordinary cap, idle and checksum policy
unchanged. Matched updated reader/native executable required.
Actual 16-request OBS recycle, microphone/echo and full duplex
remain unqualified. See docs/native-moshi-preflight.md#extended-paired-tts-residency.

### Paired Moshi STT lifecycle qualification
Actual extended 48 kHz libobs test crossed the 16-phrase native STT
recycle, retained speaker pressure reservation and produced new
finals without dropped samples. Disabling STT during partial
recognition and audible TTS cleared stale transcript/caption;
re-enable recovered while TTS completed without underruns. Final
teardown released the lease. Test coverage only; no runtime change.
Automatic STT recycle with active TTS, extended 44.1 kHz, echo
cancellation and automatic dialogue remain unqualified.
See docs/native-moshi-preflight.md#paired-obs-recognition-recycling-and-interruption.

### Optional local recognition-triggered speech interruption
Plugin-input local TTS can opt into cancellation on fresh partials
from a selected STT channel. Actual paired Moshi 48 kHz libobs
test cancelled running and queued tickets before the final, emitted
no automatic relay speech, and played a fresh explicit reply.
One interruption, zero failures/underruns/dropped samples, final
lease release. Default off, no cloud or final-only relay change.
No automatic Soma dialogue, LLM cancellation or echo cancellation.
See docs/native-moshi-preflight.md#optional-recognition-triggered-speech-interruption.
