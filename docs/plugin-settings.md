# Native plugin preferences

OBS already provides a Plugin Manager for discovering, enabling and
updating plugins. Sound does not replace it or modify its state.

The optional Qt settings bridge attaches a single **Live Latent Lab** category to
the existing OBS Settings list and page stack. Sound contributes its
own **lll.sound** tab; other plugins can independently use the same
versioned widget convention in `src/ui/plugin-settings-page.hpp`.
No dependency on Aftermarket, no cross-module C++ object exchange,
and no changes to OBS's native page definitions. This approach is based
on Aftermarket's existing settings injection. Unsupported or mismatched
settings-dialog layouts are left alone. Only the owned tab is removed
on unload; the category disappears when its last contributor is removed.

## Sound settings

- Model library: initial browsing location for YAMNet, STT, DDSP, RVC,
  Stable Audio and LoRA model selectors, including custom RVC checkpoints/indexes. The Audio Diffusion dock uses the saved source directory when valid, otherwise the model library.
- Runtime library: initial browsing location for supported native library
  and RVC helper selectors.
- Shared runtime dependencies: optional authoritative paths for compiled engines.
- Streaming RVC shared setup: opt-in library and preparation dependencies.
- Backend-specific links grouped in native OBS-style sections for the effects compiled into the module.
  Setup guides explain required runtime/model provenance; model
  downloads and license decisions remain user-initiated.

Both library fields are prefilled with their effective paths. On a fresh installation these are the plugin-owned `models/` and `runtimes/` folders. Type or paste an existing absolute directory, or use Browse. Reset restores the plugin default. Apply validates both paths before saving; invalid paths do not replace the saved preferences. Defaults are stored as automatic (empty override), not an installation-specific absolute path. Qt-free builds also read the same plugin preferences.ini ([General], models and runtimes); only editing via the embedded settings page requires Qt. Missing configured directories fall back to their plugin-owned defaults. Qt-enabled builds also recognize legacy QSettings-escaped paths and save them in the common format on Apply; Qt-free users with an older escaped path can re-save from the settings-enabled build. The preference is a starting location, not automatic model selection.
Apply or OK saves the preferences in the plugin's own config directory.
Cancel discards unsaved changes. A native validation rejection must not
commit the draft. The folder preferences do not set or migrate a source's selected model,
change a running inference engine or configure external workers.
Per-source devices and voices stay per-source; no global device override
is offered because backend capabilities differ.

The default lightweight public-linux preset remains Qt-free.
To build its optional settings-enabled variant:

```sh
cmake --preset public-linux -B build-public-settings -DSOUND_SETTINGS_PAGE=ON
cmake --build build-public-settings --parallel 2
cmake --install build-public-settings --prefix "$PWD/stage-settings"
```

For other opt-in effects, add the same CMake option to the corresponding
build. Qt6 Widgets development/runtime dependencies are required.
The OBS Settings integration relies on private Qt widget structure,
not an official OBS extension API. It is verified on Linux OBS 32.2.0;
other OBS versions are not qualified. Aftermarket's existing separate
page has not been migrated. Sight also contributes its own tab to this shared category. The navigation and tab glyphs follow the native palette, including selected and disabled ink.


### Unified model browsing folder

On a fresh install, no preferences file or external model library is
required. Sound lazily creates one writable `models/` directory under
its OBS plugin configuration directory. On Linux this is normally
`~/.config/obs-studio/plugin_config/live-latent-lab-sound/models/`.
Model Browse controls create and open their family subfolder on first use
(e.g. STT/Whisper, TTS, sa3-gguf, RVC-GGUF and RVC-ONNX) and retain their
own file-type filters. These directories contain no weights until a user
installs or selects a model.

A custom Model Library preference remains supported. For compatibility,
existing matching family subdirectories within that library and
existing absolute `[ModelDirectories]` overrides in preferences.ini
retain precedence. If a custom library has no matching family folder,
Browse opens the configured root. If no valid library is configured,
the plugin-owned family folder is used. If it cannot be created,
the normal system chooser is the fallback. No existing model file or
selected source setting is moved or changed. Runtime selectors likewise start in the unified plugin-owned `runtimes/` directory unless a valid custom runtime library is configured. Reference audio selectors are unchanged.


### Shared runtime dependencies

Expand **Configure engines** and choose the installed backend. A configured
absolute worker/library path (or runtime directory) is authoritative for
all instances using that backend on their next source update or creation.
Its duplicate Properties picker is hidden. Reset restores automatic
discovery or the previously saved per-instance selection. Applying the
Settings page does not restart active inference workers or change model
selections, device choices, audio processing, external socket endpoints
or other effect controls.

The registry uses the following backend groups and keys in
`preferences.ini` under `[RuntimeOverrides]`. The fields are
conditional on the compiled effects; an empty value means no override.

| Backend group | Key | Local asset |
| --- | --- | --- |
| MediaPipe | `mediapipe` | MediaPipe Tasks 1.2.3 library (YAMNet and Parakeet) |
| Speech recognition | `moshi_worker` | Moshi native executable |
| Speech recognition | `moshi_runtime` | Moshi release library directory |
| Speech recognition | `nemotron_library` | Nemotron native library |
| DDSP | `ddsp_runtime` | LiteRT CPU library |
| RVC GGUF | `rvc_helper`, `rvc_library` | Worker and CUDA runtime library |
| RAVE | `rave_helper`, `rave_context_helper` | Ordinary and optional CUDA-context workers |
| Stem separation | `stem_python`, `stem_safetensors` | Python executable and optional safetensors package directory |
| CREPE | `crepe_helper` | Native worker |
| Neural resonator | `resonator_helper` | Native worker |
| Neural inference | `anira_helper` | Anira native worker |
| DAC | `dac_helper` | Native worker |
| DAC44 | `dac44_helper` | Native worker |

The GUI is an optional editor for the same preference file used by the
native runtime; it does not install these files or select a GPU.
Only the installed backends are listed. New paths must identify existing
local files/directories; runtime ABI and model compatibility are still
checked by the actual engine. A saved path that becomes unavailable is
reported by the engine rather than silently selecting another executable.
Streaming RVC's voice preparation configuration uses its separate
shared setup below.

### Streaming RVC shared setup

In a streaming-RVC build, the Sound tab includes **Streaming RVC — shared
setup**. Enable **Manage library and preparation paths for all instances**
and expand **Library and runtime paths** to configure checkpoint and
prepared-voice roots, qualification reports, Python, common models,
templates and helper executables once. Apply/OK persists the setup in
the plugin preferences; invalid relative paths do not replace saved
configuration. Cancel discards unapplied edits.

Every existing or new Streaming RVC filter reads the shared paths for
its next scan, verification or preparation action. The per-filter
dependency fields and legacy Save/Load buttons are hidden while shared
management is enabled. The chosen voice, live helper paired with that
voice, pitch shift, wet/dry, retrieval controls, preparation backend,
pitch-model choice, selected checkpoint/index and output remain
instance/job-specific. Changing shared setup does not restart a live
worker. Disable shared management to restore the legacy per-source
fields; saved instance paths are not overwritten. Existing shared
preferences seed the central form without automatically activating it.
The shared management switch is `managed` in the
`[RVCStreamingLibrary]` section. In managed mode, the configured paths
are authoritative, including intentionally empty entries; do not assume
an empty central path falls back to a scene-specific preparation path.

## Verification

The CI caller builds a separate settings-enabled public variant and
runs `tests/verify-sound-settings-defaults.cpp` against its staged
module. The same harness supports expanded builds: it checks shared
MediaPipe resolution in two classifier instances, conditional runtime
fields, and (when compiled) the shared streaming RVC library in two
existing filters, including invalid-path rejection and Reset.
The reduced YAMNet-only variant must also pass without expecting
properties for uncompiled effects. The December 15 hosted source-preview
run at 9f3a392 passed this conditional registry coverage and the
Qt-free configured/fresh model picker checks. The fixture verifies
configuration and worker error reporting, not full model inference or
runtime ABI compatibility. See
[the CI caller](../.github/scripts/ci-verify.sh) for the matching SDK,
compiler and staged-module test invocation.
