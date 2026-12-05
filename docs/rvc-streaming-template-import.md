# RVC split ONNX template import — 2026-12-04

Experimental local checkpoint import without graph tracing, using our independently qualified split FP32 graph templates. Inspired by the reusable weight-template approach documented by [Ramo-Inc/rvc-realtime](https://github.com/Ramo-Inc/rvc-realtime), inspected at 810c84dd9446b4cf603c0e42c584e8fb70250ae4. Its README says the license is undecided; no upstream implementation or assets copied. The existing independently exported graphs and our own checkpoint mapping are used instead.

The importer uses torch weights-only loading on CPU, exact qualified config/profile including speaker count, exact pinned template SHA256, and ONNX initializer substitution. It reconstructs weight normalization in FP32, handles the two transposed MatMul weights and relative-position parameter aliases in our templates. Every checkpoint key must be consumed and every initializer must have a matching finite FP32 value/shape. No graph tracing, model construction, GPU inference or Python fallback in the runtime worker. The importer itself still needs Python, torch and onnx. No native Rust checkpoint reader yet. Templates are narrow: only exact 32/40/48 kHz qualified v2 F0 configs; do not silently substitute a similar topology. This is not an authenticity signature or a sandbox for hostile input. Trusted local checkpoints only.

## Actual verification

Three independent full exports compared against template imports; exact numerical equality for all 186 encoder and 168 decoder initializer tensors per voice, complete serialized graph equality after stripping those initializers, and identical voice.json. RED missing importer and unqualified 32k template; GREEN all three profiles. Timings are observed single local runs (not a controlled repeated benchmark):

| Voice | Native rate | Template import including process startup |
|---|---:|---:|
| Miku V3 | 40000 | 3.49 s |
| Snow White | 32000 | 1.93 s |
| Muscle Man | 48000 | 1.87 s |

Total 1062/1062 exact initializer comparisons. The first 48k attempt selected an incorrect filename; discovered actual local checkpoint and reran successfully. All three packaged using existing checked packager and passed native worker --verify-package. Negative tests rejected wrong-rate config, existing output, unqualified metadata and missing parameter; no partial staged output, existing sentinel preserved.

Evidence: external drive `AI-Library/Audio/rvc-template-import.pmjqtW/`, green.log, green-32000.log, green-48000.log, rejections.log and independent reference exports. Actual packages in `~/loam/.cache/rvc-streaming-voices/template-{miku,fast-32000,fast-48000}`. The new packages have not separately been run through live CUDA/OBS; exact full-export parity and integrity are not live qualification. No full Sound suite rerun, no install, push or weights committed. Concurrent DAC44 changes excluded.

## Reproduce

Use existing pinned local template and trusted checkpoint paths:

```sh
p="$HOME/loam/droplette-music/.venv/bin/python"
shared='/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-streaming-qualification.ySTtwY'
"$p" tests/import-rvc-template.py --template "$shared" --checkpoint /path/to/voice.pth --output /new/voice/export
"$p" tests/package-rvc-streaming-voice.py --shared "$shared" --voice /new/voice/export --output /new/voice/package
```

Use the already qualified 32000/48000 template directories for those exact configs instead of the 40k template. Existing full exporter remains the explicit fallback for unsupported profiles, not a silent fallback. Next: independent native safe checkpoint reader and external weight-data layout, exact parity before replacing this Python importer, UI-driven cancellable import and caching; persistent GPU tensor binding and retrieval are separate optimization tracks.

## Current preparation workflow

See [streaming pitch alternatives and one-command checkpoint preparation](rvc-streaming-pitch.md) for the integrated local importer, explicit FCPE helper and latest qualification. Earlier measurements above remain historical evidence.

## OBS preparation follow-up

See [Prepare a local voice inside OBS](rvc-streaming-import-obs.md) for the integrated offline preparation job, optional index pairing and explicit activation. Earlier evidence above remains historical.
