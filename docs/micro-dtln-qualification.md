# Opt-in native Micro DTLN spectral stage

Host-verified experimental worker-owned adapter `stts::micro::DtlnStage`.
No OBS filter registration or default dependency. A fixed 16 KiB arena,
three registered operators and persistent recurrent interpreter accept
exactly 257 model-domain INT8 spectral values and return 257 INT8 values.
Explicit reset revokes recurrent state at discontinuities; this is not a
PCM denoiser. FFT, feature quantization, output interpretation, inverse
transform, overlap-add and the second DTLN enhancement stage are not
implemented. Keep off the audio callback.

Upstream TensorFlow Lite Micro revision
c30ea54c20a5ca2c0ac5d43280c61ceef78e7fb0, Apache-2.0.
Model: tensorflow/lite/micro/examples/dtln/dtln_noise_suppression.tflite,
372720 bytes, SHA-256
91e94316d1a4747dd3bddcf58423927e97213913a9b4210edca3f9402b2ff0fe.
Build the pinned trusted checkout:
```sh
make -f tensorflow/lite/micro/tools/make/Makefile -j3 test_dtln_test
```
From Sound:
```sh
tests/verify-micro-dtln.sh "$TFLM_ROOT" "$OUTPUT_BINARY"
```
The helper checks HEAD but not arbitrary prebuilt object identity.
Use objects generated from that trusted checkout, Linux x86_64 GCC.
On yuzu-mint Ryzen 7 7700/GCC 13.3.0, all 257 first-invocation
quantized values matched upstream golden output; null/short inputs
rejected; 500 repeated frames invoked successfully; reset restored
the exact golden output. Arena used 5584 B. Last run p50 0.209 ms,
p95 0.273 ms including tensor copies, excluding FFT/PCM and transport.
No claim of quality, steady-state heap instrumentation, stream parity,
or end-to-end latency. Next compare waveform output and streaming
state against a complete reference before any OBS deployment.
Existing DeepFilter and larger accelerator paths unchanged.
