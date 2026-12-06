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
