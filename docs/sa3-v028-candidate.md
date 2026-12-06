# SA3 v0.2.8 candidate — 2026-12-05

The currently qualified runtime remains unchanged. Upstream v0.2.8 is 24
commits ahead of the November 24 pin. Separate candidate checkout on yuzu-mint:
`~/loam/.cache/sa3-v028-qualification/src`.

- Source: `89f8f2a2a3faf64a39bff9d2b58aa0ab5699c437`
- GGML: `4789417a650f598c3fa70cfe59f9544d15d81a7a`
- V1 header SHA256: `cf00245d5ff407177342d25d1c1c994a9f09da22edc10c9c3588cc8c3c45a1f1`

[Upstream comparison](https://github.com/betweentwomidnights/sa3.cpp/compare/28ebf5f5337ba6f36966db76d16cad1fc5ed2b70...89f8f2a2a3faf64a39bff9d2b58aa0ab5699c437).
New features: DiT per-adapter layer filters, denoising sigma intervals for
standard generation, whole-second duration conditioning, safetensors header
and tensor bounds validation, and GGML updates. Sound currently does not call
convert_lora; the parser fix is relevant to future adapter import.

## Verified candidate evidence (CPU, model-free)

CMake Release, Ninja, SA3_PRIVATE_GGML=ON, SA3_BUILD_TOOLS=ON,
GGML_NATIVE=OFF. Five built and executed upstream tests passed:
`sa3-lib-v1-contract`, `sa3-lora-convert-bounds-test`, `sa3-lora-filter-test`,
`sa3-sampling-schedule-test`, `sa3-lora-envelope-test`. Logs in the candidate
cache (`cpu-config.log`, `cpu-build.log`, `cpu-test.log`). Build in /dev/shm
because root had only 3.8 GiB free; this build is not a packaged runtime.

The unchanged old-header contract fails its reserved[0] == NULL assertion:
upstream consumed two reserved function slots for the new adapter initializers.
An explicitly separate temporary legacy consumer built with the old header
and old contract, removing only that reserved-slot assertion, passed all
remaining checks against the new CPU library. Sound does not inspect those
reserved slots. This is limited ABI evidence, not full binary compatibility
or real inference qualification.

## Admission gates before replacing the existing runtime

1. Build candidate CUDA/private-GGML runtime for SM75 in isolated storage;
   stage matching header, shared libraries, notices, hashes and RUNPATH.
2. Update the exact source/GGML/header pins and SAME helper SONAME references
   together, in an isolated integration checkout, not the live RVC worktree.
3. Run model-backed native probe and staged OBS upgrade, buffer, prompt,
   morph, texture, live SAME and STT coexistence suites using existing model
   manifests. Compare fixed-seed whole/fractional duration behavior and
   preserve emitted PCM across continuation. Verify actual CUDA backend.
4. Only after those pass, expose filtered/scheduled adapters using the
   extended structs and actual array stride, with runtime capability checks.
   Sigma intervals are not the same as output-time LoRA envelopes; do not
   claim support in lanes without explicit upstream/runtime evidence.

No CUDA candidate, real model generation, or OBS acceptance was performed
in this checkpoint. No changes to the existing runtime, models, installed
plugin, or concurrently modified RVC files. No new weights downloaded.

## CUDA candidate qualification — follow-up

Built all 187 CUDA target steps for SM75, using the same configuration
as the November 24 qualification. The upstream V1 ABI contract passed;
staged 165 MiB runtime has private GGML SONAMEs, matching headers,
licenses, SHA256SUMS and independent dependency resolution. Runtime is
`~/loam/.cache/sa3-v028-qualification/runtime`; logs in the parent cache.
The Linux root disk was almost full, so compilation used /dev/shm.
The isolated `sa3-v028-qualification` worktree updates the three pin
consumers together without changing the live RVC worktree.

The real native probe verified all five model hashes and CUDA0, and passed
12 s generation (1.005 s), 6 s extension (1.175 s), raw continuation
(1.214 s), 12 s transform (1.070 s), 30 s (1.201 s) and 60 s (1.819 s)
generation, cancellation and invalid duration. Raw continuation restored
prefix exactly; default processed prefix also matched the documented formula.
These individual measurements are not a controlled performance comparison.

The new `tests/verify-sa3-adapter-controls.c` probe passed on CUDA0 using
an untrained test-only rank-2 adapter from `tests/make-sa3-test-adapter.cpp`.
Repeat PCM RMS difference 0; full-adapter difference 0.0218049533;
excluded sole target layer difference 0; scheduled versus full adapter
0.0219070473. Inverted sigma bounds rejected with no output. Reproduce
with the candidate source/runtime and verified model directory:

```sh
cc -std=c11 -O2 -Wall -Wextra -I"$SOUND_SA3_SOURCE/src" \
  tests/verify-sa3-adapter-controls.c -ldl -lm -o /tmp/sa3-controls-probe
# Generate the test-only adapter using tests/make-sa3-test-adapter.cpp and
# the matching GGML base library, as in tests/verify-sa3-upgrades.sh.
SA3_FLASH_ATTN=0 /tmp/sa3-controls-probe "$SOUND_SA3_LIBRARY" \
  "$SOUND_SA3_MODELS" /path/to/test-only.gguf
```

A diffusion-only Sound build with dock and SAME helper compiled and staged
in /dev/shm, using the new header/SONAME/source pins. This candidate is
not installed and is not yet the qualified combined release runtime.

Staged libobs acceptance so far: status refresh, Small SFX, transform,
extension, bad input and duration cap, live source capture, LoRA automation,
invalid adapter, Sight fixture fresh/stale behavior and continuous playback
at both 48 kHz and 44.1 kHz passed. Continuous output had zero invalid
samples, zero out-of-range samples and zero failures. The 48 kHz test
reported 354167 ns maximum gap, the 44.1 kHz test zero. Logs are
`obs-upgrades.log`. The full regression still needs final acceptance,
including SAME morph/live and combined STT coexistence; no install or
merge to main is implied by this checkpoint.

## LoRA controls integration

The original candidate's full `verify-sa3-upgrades.sh` and
`verify-sa3-prompt.sh` suites subsequently completed successfully.
A separate staged build adds six per-adapter properties, with explicit
runtime capability checks and interval/lane conflict validation. The new
OBS test first failed against the unmodified candidate (missing properties),
then passed against the new build: six 88200-frame renders, repeat and
layer-excluded hashes identical, full and scheduled hashes distinct,
filtered B timeline lane playback and three invalid configuration failures.
The reproducible native + OBS wrapper also passed. Full post-change
regression results are tracked separately; no production install.

Post-control regression completed: `verify-sa3-upgrades.sh` and
`verify-sa3-prompt.sh` passed against the final staged plugin, including
continuous 44.1/48 kHz and smoke replay/cancellation/recovery. Logs:
`adapter-regression.log`, `adapter-prompt-regression.log`. SAME runtime
behavior and combined release/STT coexistence remain unqualified.

## Windows NVMe staging and SAME acceptance

Persistent candidate artifacts are now on the mounted Windows SSD at
`/media/myrqyry/Windows/AI-Storage/benchmarks/sa3-v028-qualification/`.
The previous cache `runtime` path is a symlink to the verified destination.
The mount supported relative symlinks and Linux ELF execution; all original
runtime files were byte/hash compared (and symlink targets compared) before
retiring the redundant root copy. Both relocated runtime and plugin stage
passed SHA256SUMS and library dependency checks. Root gained 172376064
available bytes at migration time; no production runtime or models moved.
Build trees stay in /dev/shm; source and Git worktree remain Linux-native.
Check the SSD mount before use rather than falling back to root. The existing
`ai-on-nvme` launcher is available for compatible cache workloads.

The Windows-hosted adapter-stage passed `verify-same-texture.sh` with
`SOUND_SAME_RESIDENT_OBS=1`, including native morph, freeze/smear/grain,
CPU/GPU parity, OBS replay, cancellation and warm resident reuse/retirement.
Inputs were different two-second excerpts of the generated native WAV.
The `verify-same-live.sh` default, competitor, soak and stall cases all
passed. Normal/competing/106-block soak runs had zero drops, failures and
underruns; the intentionally stalled case failed closed and recovered.
This does not imply low-latency or unbounded live processing. Logs and
fixtures are on the SSD under `evidence` and `fixtures`.

A separate `diffusion;stt` build with the dock, SAME helper, Whisper,
Nemotron and Zipformer runtime packages was compiled in RAM and staged
on Windows (`combined-stage`). STT acceptance is tracked separately.
The full combined effects release and installed OBS remain unchanged.

The Windows-hosted `diffusion;stt` stage passed the real Whisper OBS
harness at 48 kHz and 44.1 kHz with `SOUND_TEST_SA3_ADAPT=1` and
`SOUND_TEST_SA3_MODELS` set. Recognition of the existing JFK fixture,
caption routing, dry audio equality, muted/silent input, lifecycle and
missing-model recovery passed. Actual transcript-conditioned SA3 music
played on CUDA0 in the same libobs process (228556 / 210062 nonzero
samples respectively); `SOUND_DIFFUSION_STT_CUE=1` and coexistence passed.
Logs: `evidence/stt-coexist-48000.log`, `evidence/stt-coexist-44100.log`.
Nemotron/Zipformer runtime packages were staged but not exercised here;
this is not full combined-release or other-plugin acceptance. No merge,
push or live OBS install. Continue from the latest main before release
integration, since separate RVC changes advanced main during qualification.

## Expanded local integration and STT acceptance

Branch sa3-v028-release-integration is based on main f690331 and carries
all five qualified candidate commits. The Windows-hosted diffusion/STT
stage passed real Nemotron CPU recognition plus CUDA SA3 generation at
48 kHz and 44.1 kHz, and Zipformer recognition with transcript-conditioned
SA3 generation at both rates. Whisper results above remain applicable to
that stage. Nemotron cold initialization at 48 kHz was 14593 ms (within
its 20 s deadline, not within 10 s). All four backend test runs exited 0.

Expanded stage built from the existing module-only FARGAN preset, with
stem_live;yamnet;tts;stt;diffusion;ddsp;rvc;codec_dac;fargan enabled.
Module SHA256: 512df147df927865b6388cf93c958e6941b639eb603f100af2bc358efedbba72.
Actual registry matched all 12 expected entries. The four SA3 test suites
(adapter-controls, dock, upgrades, prompt) all exited 0 against this
expanded module. FARGAN core and real OBS processing passed. DDSP real
OBS model processing passed at 44.1/48 kHz. The old RVC dry probe failed
identically on the baseline and new module because it queried retired
ONNX properties. Updated the probe to use the native helper/library/model
settings and invalid paths; the new probe passed, preserving both stereo
RMS values and all 28800 frames in each capture. No production RVC change.

Expanded stage and logs live under the Windows qualification directory
in expanded-stage and evidence. This is a module-only candidate, not a
standalone release: it preserves the existing installed native stem helper
and uses the inherited codec runtime configuration. The latest Mobile RVC
reader source is present on the branch, but rvc_streaming is not enabled
by this particular preset. Full model-backed stem, TTS, YAMNet, DAC and
native RVC wet-path regression, standalone installation and unrelated
streaming RVC acceptance are not established by this run. OBS is running;
no live installation, merge or push performed.

## Installed-feature parity candidate (2026-12-06)

The actual deployed module SHA256 9853f8576b741af9e4505159557c6772937530e21ba98a559ae9dcea88625177 matched the DAC44 combined-obs-build, not the older FARGAN-only cache. Reused that exact SOUND configuration, including codec_dac44, rvc_streaming and Scylla dock, and incorporated main 9605d25 via 0e6779b. Full 256-step build and stage succeeded. Module SHA256: 09c40bbae80efe348e7b60c10938a6220348561a6837265aa097e86b83dd438c.

The registry probe previously omitted streaming RVC; commit 7f58345 added its explicit ID. Reduced stage passed with 12 registrations, full stage with 14. Full candidate runtime/regular-file SHA manifests verified; copied the byte-identical deployed native stem helper with notices and the tested newly built streaming RVC helper into the SSD stage. These remain module-only upgrade artifacts, not a standalone package.

Real model tests on parity-stage: native RoFormer at 48 kHz with 24 s looped generated-audio fixture (14 windows, 2400 packets, no drops, reconstruction max 1.19209e-7, first wet 15.28 s); offline CPU Piper (two completed, 99276 nonzero samples, cancellation and dedup pass); YAMNet CPU at both rates (521 category scores, dry stereo, invalid-model and stale expiry pass; exact cached wheel and extracted runtime/model hashes verified); original DAC (31 hops, scatter/hold/freeze/reverse and recovery pass); native RVC both rates (initial 48 kHz wet underrun and recovery worker exits, then identical baseline and candidate retest pass, 16 hops); streaming RVC using existing prepared RMVPE voice, both rates (66 hops, last 46.2/47.0 ms, exact 450 ms dry alignment); SA3 native adapter and all six real OBS renders pass again with identical reference hashes. No downloads or live OBS profile edits.

CTest 11/12 passed. DAC44 warm-up exceeded the 75 ms safety threshold; separately repeated existing deployed-matching build and new staged module each exited 6 with the same warm-too-slow error. A previous Dec 5 baseline CTest log had passed; current load-dependent cause is unresolved. Do not relax the threshold or claim release acceptance. Scylla dock compiled but not fully retested. No exhaustive combined multi-engine soak or fresh installation acceptance. Main advanced to be18705 (RVC native checkpoint packaging) and has concurrent uncommitted research; preserve it untouched and reconcile deliberately before final integration. Candidate is clean and isolated. No installation, merge or push.

All evidence on Windows at /media/myrqyry/Windows/AI-Storage/benchmarks/sa3-v028-qualification/evidence (parity-* logs, baseline-dac44-retest.log, baseline-rvc-48000.log, parity-stage.sha256). Runtime/model roots remain explicit and local. Build objects in /dev/shm; no root fallback.

## DAC44 admission and live deadline mitigation

Full and optimized actual OBS tests each passed, but the full run had a
reply-header deadline at sequence 135 (85.587 ms); observed final hop
51.760 vs 23.964 ms in the optimized run. Earlier full warm failures also
remain recorded. The optimized path was previously accessible only via
process environment flags. Reused the verified crop/partial/shared compact
implementation and prepared a durable 673 MiB model root on Windows via the
existing hash-gated package tools, with full originals intact. New per-source
checkbox selects all four flags for its own worker and triggers the existing
revision reload. Existing default and inherited flags preserved. Added warm
quality and shifted-window diagnostics; no deadlines or audio delay relaxed.

RED: the actual OBS harness expected the optimized checkbox and returned 42
on the prior staged module. GREEN: environment flags unset, checkbox enabled,
real worker traces identified compact-shared-partial-crop, all admission
measurements below 75 ms; functional freeze/morph/quality/recovery passed.
30 s real OBS stress passed, 1,440,000 input frames, 320 hops, complete trace,
no transport/pipeline faults. Full hop trace nearest-rank p50/p95/p99/max
23.912/26.563/29.269/34.868 ms (p50 is median). Unprepared original root
with explicit optimization refused startup (exit 6, peer closed), no silent
fallback. Not a proof of unbounded operation or legacy full-path reliability.
Candidate staged at `dac44-profile-stage`; model `dac44-optimized-model`;
logs and hashes `dac44-timing`. No live install, merge, push, or edits to
concurrent main. The new option is deliberate opt-in; installed filters
remain unchanged until a matching candidate is deployed and configured.

## Consolidated mainline (2026-12-06)

Merged current main a8cbfed (compact RVC retrieval, Micro VAD, settings
organization and preserved brosoundml research) into the qualification
history. Automatic DAC44 selection replaces the prior checkbox; RED on
prior module, GREEN using the prepared directory with no launch flags.
All 12 CTest cases passed before adding Micro VAD and newest RVC/settings
changes. The final full profile compiled, registered all 15 expected
entries, passed paired real Micro VAD/YAMNet and independent broker
checks at 44.1/48 kHz, SA3 native and six real OBS adapter tests, and
30 seconds of automatic DAC44 with 320 hops and no recorded fault.
The canonical optimized DAC44 package was moved to Windows
AI-Storage/models/DAC44 and verified against the original receipt.
The local reproducible build configuration is saved at
~/.config/live-latent-lab-sound/local-build.cmake, independent of Sound
qualification worktrees. Original Seagate model preserved.

### Local deployment and retirement

Consolidation landed on local main at bbf553e. Both redundant worktrees
were removed without force; all patch-equivalent qualification commits
were preserved by archive tags. The merged README branch was removed too.
Only main remains. The canonical profile successfully configured and built
from the normal repository in /dev/shm/sound-main; all 12 CTest cases passed.
The installed module is the previously tested consolidated stage (its hash
is not identical to the canonical-path rebuild); 15 registered entries
verified using installed files. Actual installed DAC44 selected the
optimized path automatically and passed 20 seconds, 960000 frames, 213
hops, sampled median/max 21.912/23.566 ms, no dropped trace entries.
The model-directory preference points to Windows AI-Storage/models/DAC44.
OBS was closed during deployment; no scene changes or forced restart.
Rollback plugin archive and preferences were verified byte-for-byte before
retiring the redundant Linux rollback copy. Archive location and receipts
are recorded in dac44-timing/local-install-backup-path and SHA256SUMS.
Full interactive OBS startup and all-effects simultaneous operation remain
unverified. No push. Legacy timing failure evidence is retained.

### Final frontend acceptance and legacy build retirement

Actual OBS 32.2.0 GUI launched the installed module in a disposable blank
XDG profile. Startup completed and both Audio Diffusion and Scylla Voice
Explorer docks registered. Shutdown and Sound unload were logged, but the
GUI close automation timed out (exit 4); do not claim clean process exit.
OBS reported two memory leaks at shutdown, not attributed to a particular
module. No user scenes or active profile settings were changed.
The real installed Scylla dock test passed all native rendering, feedback,
variations, profile review, collection, editor, weight edit, export,
expressive audition and cancellation checks. The shared Qt settings-page
contract passed separately (synthetic settings dialog, not an interactive
inspection of the user's actual settings).

Copied the pinned LiteRT 2.4.0 headers into Windows
`AI-Storage/dependencies/sound/litert-2.4.0-headers`, compared every file,
and updated the local canonical configuration. The seven obsolete generated
Sound build directories were archived on Windows; 2517 entries and
294868303 regular-file bytes verified before retiring the local copies.
Archive pointer: `dac44-timing/legacy-build-archive-path`. The tracked
`build-aux` tool directory is not a generated build and remains intact.
Legacy RVC/Sight contention verification now requires explicit
`--sound-module` or `--streaming-module`, never an implicitly stale build.
The selector regression checks missing and mutually exclusive arguments;
no new mixed GPU workload was run in that check.

Normal local build (from the repository on main):

```sh
cmake -S . -B /dev/shm/sound-main -G Ninja \
  -C "$HOME/.config/live-latent-lab-sound/local-build.cmake" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build /dev/shm/sound-main -j4
ctest --test-dir /dev/shm/sound-main --output-on-failure -j1
```

The profile is host-specific and depends on mounted local Windows/Seagate
storage; it is not a portable public release preset. Historical public
qualification presets remain available as explicit, reduced test profiles.
