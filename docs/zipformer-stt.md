# Zipformer CPU streaming and rolling captions

Inspired by [CaptionFlow](https://github.com/XWHQSJ/captionflow/tree/02d6961e363a1d70b795571decc631567c483667).
Sound's implementation uses its existing STT capture and publication path,
not a second filter. No CaptionFlow source was copied.

The optional backend accepts only the verified English 20M int8 transducer
from [Hugging Face](https://huggingface.co/csukuangfj/sherpa-onnx-streaming-zipformer-en-20M-2023-02-17)
at revision d42f2d9f7ca24806fb667456a18a9f1b60f70d16. The four files total
43,649,301 bytes. See tests/fixtures/zipformer-en-20m-int8.json. File sizes
and SHA256 are checked before invoking the native recognizer to reduce the
risk of loading malformed models. This is a fixed model contract rather
than a general model catalog.

## Runtime
Sherpa-ONNX v2.0.4 CPU no-TTS Linux x64 shared library release:
[sherpa-onnx-v2.0.4-linux-x64-shared-no-tts-lib.tar.bz2](https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4/sherpa-onnx-v2.0.4-linux-x64-shared-no-tts-lib.tar.bz2).
Archive SHA256:
`dcf27991f0c4becbc631087df6bb7459ebd9a87cbf7d92d5fbd4c77a7ba61293`.
Matched [C API header](https://github.com/k2-fsa/sherpa-onnx/blob/v2.0.4/sherpa-onnx/c-api/c-api.h) SHA256:
`584fab7e0a2e5efc2655fcf181f5949bf2fb506fbec0994c042cdf57b3ed277b`.
The bundled ONNX Runtime reports version 1.28.2 through its C API.
Include the [Sherpa v2.0.4 license](https://github.com/k2-fsa/sherpa-onnx/blob/v2.0.4/LICENSE)
and ONNX Runtime [v1.28.2 license](https://github.com/microsoft/onnxruntime/blob/v1.28.2/LICENSE)
and [third-party notices](https://github.com/microsoft/onnxruntime/blob/v1.28.2/ThirdPartyNotices.txt),
named SHERPA-LICENSE, ONNXRUNTIME-LICENSE and
ONNXRUNTIME-THIRDPARTYNOTICES.TXT respectively.

The staging process uses patchelf to rename the ORT SONAME to
libsound-zipformer-onnxruntime.so, replace the Sherpa C library's matching
NEEDED entry, rename its SONAME to libsound-zipformer-sherpa.so and set
RUNPATH to $ORIGIN. Keep these two renamed binaries with the matched
c-api.h and notices in one directory. Generate SHA256SUMS covering the two
binaries and notices. This avoids a generic libonnxruntime filename
collision. The production adapter uses a local, deep-bound dynamic library
handle and checks the Sherpa version before constructing a recognizer.
A real coexistence test ran the same two-float ONNX Identity model through
a globally loaded ORT 1.24.4 before, during and after recognition, and
through the distinct private ORT 1.28.2 while recognition was active.
This is not a guarantee of compatibility with arbitrary ORT consumers.
The recognizer runs in-process on Sound's existing STT worker thread.

Pass SOUND_ZIPFORMER_RUNTIME_DIR pointing to this directory to an explicitly
enabled STT build. Without it, there is no Zipformer registration in the
engine picker and no additional libcrypto dependency. OpenSSL verifies
weights at model load. The runtime is CPU-only. Model selection is a
directory picker, with one to eight CPU threads; the shared speech gate,
silence and maximum phrase settings still define finalization. No Python,
network inference or automatic model download is required.
Select **Download & install model** to acquire or verify the four pinned
files in the selected model directory. Existing files must match the pin;
none are overwritten. Use the verified model directory through **Use
installed model** only when all four files pass verification. The
recognizer does not download models during inference.

## Rolling caption display
All STT engines support one to eight caption history lines (default one,
preserving prior behavior). The changing partial occupies the last line,
then the finalized result replaces it. These lines are for the selected
text source only; V1/V2 signals and the STT-to-TTS relay retain individual
recognition results. History clears on expiry, source/target lifecycle
and timestamp discontinuities. The history count applies on the next
published result, not via an immediate UI repaint. There is no transcript
file recorder or word-by-word styling in this change.

## Verification

`tests/verify-zipformer-model-install-obs.cpp` exercises the native
installer against a pre-existing pinned cache: pass the staged module,
data directory, isolated OBS config directory and complete model directory.
The four files are verified without downloading or replacing them, then
the explicit Use installed model action is tested.
The native production-adapter probe loads the exact runtime and feeds a
real 16 kHz JFK fixture, checking changing partials and recognized words.
With two CPU threads in one run, decoding the ~11-second recording took
191 ms with 18 distinct greedy partials and 217 ms with 20 beam-search
partials. The probe also exercises cancellation and recognizer reopening.
The model omitted/misrecognized the opening words; this is a lightweight
option, not a demonstrated accuracy improvement.

Real OBS tests (both 48 and 44.1 kHz) verify actual dry audio, expected
recognized words, caption routing, changed partials, rolling display across
two uninterrupted utterances, hot-update stability, silence, mute,
stopped-source flush, disable/missing-model recovery, and unchanged signal
semantics. See tests/verify-zipformer-obs.sh. Unified property layout and
configuration policy, model-free caption history, exact runtime packaging,
and zero-effect quarantine also passed. No arbitrary model loading,
hotwords, token-time signal, censorship, native endpointer, cross-backend
switching, or arbitrary third-party ORT coexistence is qualified.

### Advanced decoding

Modified beam search, active paths (1–8, default 4) and blank
penalty (0–3, default 0) are available in the Zipformer advanced
property group. Greedy remains the default; beam paths apply only
to modified beam search. Changing these session options reloads
the recognizer. Actual OBS tests with beam 4 and blank penalty .1
passed both 44.1 and 48 kHz, including rolling partials and recovery.
Hotwords require the matching BPE vocabulary, absent from the
currently pinned package; no unsupported placeholder is shown.


### Runtime upgrade acceptance

The model and existing property/settings contract are unchanged.
The previous v1.12.40 runtime must be replaced together with the plugin
module built against the v2.0.4 header; mismatched runtime versions fail
explicitly rather than being passed an incompatible recognizer config.

To reproduce the native coexistence probe, compile
`tests/verify-zipformer-runtime.cpp` with C++17, the repository src
directory, the pinned Sherpa header directory and an ONNX Runtime C API
header directory (1.17.1 used for this test), linking libcrypto and libdl.
Pass the new renamed Sherpa library, verified model directory, 16 kHz
mono float32 speech fixture and the original unmodified ORT 1.24.4
library as its four arguments. The probe runs inference through both
ORT API tables, not only version queries.
