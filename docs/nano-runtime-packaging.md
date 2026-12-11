# Chatterbox Nano CUDA runtime candidate

The optional Linux x86_64 Nano pack is independent of the CPU
Kokoro/Piper reader. It uses private CPython 3.11.12, Torch and
torchaudio 2.6.0 CUDA 12.4, Transformers 5.2.0, and the existing
local checkpoint contract. No user-installed Python environment
or manual server startup is required.

## Builder provisioning

Use the pinned upstream Chatterbox source revision
`5de7a54aa4e5e2baadb0182dde554908b48b85c2` and Perth source revision
`ff1c8ac55a976971245cdd53c18d6131ca00d993`. The helper exports
only their tracked runtime sources, license and build metadata,
builds wheels with the package metadata intact, and installs the
91 hash-locked binary dependencies separately. The original
watermark implementation and its required checkpoint are preserved.
The wheel build backend versions are not yet hash-pinned.

    bash tools/build-nano-runtime.sh /builder/chatterbox /builder/Perth /builder/new-nano-pack

Configure Sound with `SOUND_NANO_RUNTIME_DIR` set to the resulting
pack. CMake checks the lock, revision manifest, interpreter,
licenses and mandatory runtime files. This pack may be included
without the general reader package. The installed worker is
always the current Sound worker source. No speech model files
are installed. The private interpreter and complete locked Torch
CUDA dependency set add approximately 5.8 GiB on the qualified
machine; this is an optional large runtime rather than a mandatory
core plugin dependency.

## OBS settings

Select Chatterbox Nano, then choose **Local model directory**.
The user-owned Nano checkpoint is in the `chatterbox-nano/`
subdirectory of that root, including its built-in conditioning,
tokenizer files and original safetensors. Use only authorized,
trusted model and reference files. The package launcher requires
the qualified checkpoint layout, starts the local CUDA worker
in an owner-only socket directory and preserves the existing
inference settings, reference conditioning and model leases.
Multiple sources sharing the canonical directory share one Nano
worker; the general reader is a distinct service family.
Nonempty paths use the managed local route only; blank preserves
the existing external-worker contract. No CPU or cloud fallback.

## Qualification

Actual relocated Linux staged acceptance passed CUDA loader closure,
private interpreter imports, invalid model-directory rejection,
source property visibility, two sources sharing one PID, built-in
speech, generation controls with an explicitly supplied local
reference WAV, playout cancellation/recovery and final reaping.
Three completed utterances, zero failed utterances or invalid samples;
first audio capture 80608 frames (65100 nonzero). The direct cold
synthesis probe took 53.8 seconds on the Windows-mounted volume,
exceeding the former 45-second HTTP deadline. Managed Nano now has a
bounded 120-second request deadline; other backends and external
Nano retain their old deadlines. This is not a real-time performance
claim or proof that in-progress Torch inference is interrupted.


    bash tests/verify-staged-nano-runtime.sh build /models/chatterbox-nano /large/scratch

The optional SOUND_TTS_TEST_REFERENCE environment variable accepts
an authorized local test WAV/FLAC fixture matching the existing
reference bounds. Use a large scratch volume for staging.

The two pinned upstream repositories retain their MIT licenses;
wheel and interpreter license files are preserved, including
NVIDIA notices (including the cuSPARSELt license in cusparselt/LICENSE.txt) and Torch LICENSE/NOTICE. Perth's original
watermark checkpoint is a necessary runtime asset and is not a
user speech model. Complete dependency/weight redistribution
review, independent-host portability and hosted packaging remain
release gates. The package is not a public distribution release.
