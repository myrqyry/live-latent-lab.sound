# Neural Inference (Anira)

For installation-level overrides, use **OBS Settings → Live Latent Lab →
lll.sound → Shared runtime dependencies → Configure engines → Neural inference**
(Anira native worker). A configured shared path applies on the next
instance update or creation and hides its duplicate Properties field.
Leave it empty to keep automatic discovery or the existing instance
selection. See [plugin settings](plugin-settings.md).

The experimental **lll.sound Neural Inference (Anira)** filter consumes
the same planar ONNX and TorchScript model exports produced by HyperDSP's local Neural
Audio Lab. It is distinct from the existing direct CPU NAM Neural
Capture filter and does not change the existing inference runtimes.

The qualified contract is 48 kHz stereo, fixed 256-frame float32 planar
audio [1,2,256], one streamed input and output with optional explicit
recurrent-state pairs, and a measured comfortable ONNX Runtime or LibTorch CPU plan.
The worker currently requires exactly 256 samples of Anira latency.
Unsupported layouts, rates, backends, providers or latency plans are not silently
converted. The manifest must select a single model entry; an omitted provider
means CPU for compatibility with the first exports. The actual selected
engine and provider are checked against the request and reported after
the first audio block. The pinned ONNX Runtime 1.26.0 SDK exposes only
CPUExecutionProvider; explicit CUDA requests are rejected rather than
falling back. Select a trusted local model manifest and its neighboring
contract manifest and ONNX or TorchScript model. No automatic downloads or cloud use.

## Architecture and latency

- Anira, ONNX Runtime and its dependent engines live in a private child
  process. The plugin itself does not link any of those libraries for
  this feature.
- The audio callback only uses the existing fixed-delay stereo pipeline,
  bounded queues and nonblocking wake. Model loading, preparation,
  inference, IPC, and child teardown run outside it.
- The worker validates request sequence, model stream shapes, finite
  audio and the actual selected plan. The private socket checks same-user
  parent identity. Each attempt owns its recurrent state; no old state
  or wet samples are used after a failed/replaced epoch.
- The host removes the first 256-sample Anira latency block and uses
  a common 4096-sample (85.33 ms) delay for both wet and dry. Initial
  delay is silent; load failure and underruns fall back to delayed dry
  rather than bypassing the timeline. Wet mix ramps in; an underrun
  can still cause an audible transition. Retry recreates the worker.
- Account for this fixed delay when synchronizing video and other audio
  sources. The filter does not change OBS timestamps or automatically
  compensate other sources. A full timestamp-discontinuity and streaming
  stress qualification remains outstanding.

## Local developer build

Use the explicit Linux x86_64 shared SDK for
[Anira v3.0.0-alpha.3](https://github.com/anira-project/anira/releases/tag/v3.0.0-alpha.3).
The release archive SHA-256 used for qualification is
`a7f465af783e7af24a748fd2be1ad6a23c83d6189110045cfcba1066149cc7b2`.
It is an alpha SDK, not a production runtime commitment.

```sh
cmake -S . -B build-anira -DCMAKE_BUILD_TYPE=Release \
  -DSOUND_EXPERIMENTAL=ON -DSOUND_EFFECTS=neural_inference \
  -DSOUND_ANIRA_ROOT=/local/anira-sdk
cmake --build build-anira
```

In the filter select the built `sound-anira-worker` executable and
a local `*.model.json` file. The matching `*.contract.json` is loaded
from the same directory. For example, export an HNN1 model using
HyperDSP's `tools/neural-model.py export-onnx` with
`--frames 256 --channels 2`. Select the newer planar exports, not
the previous time-major experiment. The model file is trusted local
configuration; it can refer to additional local model assets.

For a private relocatable stage, explicitly enable the checksum-pinned
local component. The normal install does not include these runtimes:

```sh
cmake -S . -B build-anira -DSOUND_ANIRA_LOCAL_STAGE=ON
cmake --build build-anira
cmake --install build-anira --prefix /local/private-stage
cmake --install build-anira --prefix /local/private-stage --component anira-local
```

The eight required libraries are checked against the qualified SDK
at configure time. The staged worker resolves them through its own
`$ORIGIN` path. OBS discovers the staged worker in its module data
directory, without an explicit helper override. This is a private
local-use stage, **not a redistributable release**: the upstream alpha
archive omits the license/notice inventory. The explicit component
is excluded from the normal install. The build does not download the
SDK or alter the existing OBS configuration. For a combined developer
build append neural_inference to the existing explicitly selected
effects.

## Verification

Optional native libobs tests use the three trusted exported NNComp
manifests:

```sh
cmake -S . -B build-anira \
  -DSOUND_ANIRA_TEST_MODELS=/local/onnx-planar-256-stereo \
  -DSOUND_ANIRA_TEST_TORCH_MODELS=/local/torchscript-planar-256-stereo
cmake --build build-anira
ctest --test-dir build-anira --output-on-failure -R '^sound-anira-'
```

All six RNN, GRU and LSTM cases across both engines passed stereo wet processing, mix-zero dry
audio, invalid model delayed dry fallback and valid model recovery.
The independent HyperDSP Anira probe matched the native reference
within 7.1e-7 on all six with no missed blocks at a paced 48 kHz
callback cadence. This does not qualify arbitrary model shapes, GPU
execution, LiteRT/ExecuTorch, physical listening quality, cross-platform
packaging, or every streaming load. All are separate future gates.
