# Rejected RVC shared CUDA arena experiment — 2026-12-05

Inspection found streaming RVC already uses kSameAsRequested in its
standard CUDA session options. The tested candidate shared an
environment-owned CUDA allocator among the four sequential sessions,
using the ORT CreateAndRegisterAllocatorV2 API and
session.use_env_allocators=1. No model, pitch, TF32, search or wire
configuration change. The research patch is NOT applied to production.

The actual fixed-shape socket helpers used the identical pinned voice
graphs and local speech fixture, 12 warm calls, reset, 80 measured
calls with semitone changes 0/3/-3/12/-12. Four sequential trials each
(session/shared/shared/session) per pitch helper. Both diagnostic
series intentionally exited nonzero because exact PCM parity failed.
All requests were finite/bounded and nonempty wet RMS, but that is not
perceptual equivalence.

| Helper | Separate compact MiB (two controls) | Shared MiB (two candidates) | Median processing ms (control / shared / shared / control) |
| --- | --- | --- | --- |
| FCPE | 964 / 966 | 954 / 954 | 30.656 / 31.803 / 30.496 / 32.258 |
| RMVPE | 1362 / 1362 | 1338 / 1338 | 51.021 / 46.922 / 49.236 / 48.329 |

10–12 MiB and 24 MiB savings, respectively. No compelling latency
advantage; tails vary with external activity. The initial candidate
failed the strict PCM gate (480,000 unequal samples). Repeated controls
also failed: FCPE ordinary/ordinary 480,000 unequal samples, maximum
absolute error 1.09856, RMS error 0.112895; RMVPE ordinary/ordinary
479,996 unequal samples, maximum 1.17691, RMS error 0.101872.
The actual decoder graph contains unseeded RandomUniformLike and
RandomNormalLike operators in its excitation generator. A host RNG
reset cannot guarantee equality of those graph-generated samples.
This explains the missing deterministic guarantee, not proof that
allocator changes have no influence. A controlled seeded decoder or
separate deterministic stage qualification would be required before
making a numerical equivalence claim. No parity threshold was relaxed.
Diagnostic mode completes all four trials and still fails if unequal.

Given marginal memory savings and unresolved PCM equivalence,
the RVC candidate was removed from production sources. Existing
compact allocation, pitch helper selection and worker policy remain.
The exact research patch is preserved at
`tests/research/rvc-shared-arena.patch` and the socket experiment at
`tests/benchmark-rvc-shared-arena.py`. Apply only to a separate clean
research checkout of commit 387d8a3, build with the existing explicit
pitch comparison script, and run with the qualified local CUDA
runtime, worker, Miku static120 (or matching FCPE) package and
48 kHz float fixture. For example:

```sh
git apply tests/research/rvc-shared-arena.patch
tests/build-rvc-fcpe-worker.sh
python tests/benchmark-rvc-shared-arena.py "$worker" "$voice" "$fixture" "$new_evidence_dir" --diagnostic
```

The patch is stored in the later source checkpoint; copy it and the
benchmark to the research checkout before applying. Do not apply to
the production working tree. Windows raw evidence:
AI-Storage/benchmarks/rvc-shared-arena-20261205, including the
failed RED log, initial FCPE failure, both four-run diagnostic
JSON/log series and exact source patch. No new models or downloads.
