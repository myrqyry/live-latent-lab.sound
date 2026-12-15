# Neural Resonator

For installation-level overrides, use **OBS Settings → Live Latent Lab →
lll.sound → Shared runtime dependencies → Configure engines → Neural resonator**
(native worker). A configured shared path applies on the next
instance update or creation and hides its duplicate Properties field.
Leave it empty to keep automatic discovery or the existing instance
selection. See [plugin settings](plugin-settings.md).

Add **lll.sound Neural Resonator** to an existing audio source, or to HyperDSP's MIDI Instrument configured as **Impulse exciter (resonator / percussion)**. Select a trusted directory containing the converted encoder.onnx and decoder.onnx pair. The packaged CPU worker is discovered automatically. Separately configured developer builds allow explicit CUDA hybrid. Edit the polygon and material, choose a strike position, and strike while the source is producing audio. Wet mix zero preserves dry audio. Input excitation is additive, not a replacement for the incoming audio.

The native Qt editor supports vertex editing and a separate strike-position control. The filter also accepts a binary PGM mask (P5, 64 x 64, maximum value 255); the lil-local Neural Resonator instrument exports this exact format. Material controls update the neural prediction asynchronously. The previous bank remains audible until a new prediction is ready, then transitions over 50 ms. Invalid geometry or a failed prediction returns to dry audio.

## Models and provenance

The export uses NeuralResonatorVST revision a847189d6f75159711b2aab6d66268aa403b6d57 (Rodrigo Diaz, Lewis Wolstanholme and Adan Benito; MIT license in tools/neural-resonator/LICENSE-UPSTREAM). Run tools/neural-resonator/export.py with the pinned upstream pretrained directory and a local output directory, using PyTorch 2.5.1 and ONNX Runtime 1.23.2. The script verifies source weights and compares the original model with the ONNX prediction. No model weights are bundled or downloaded by the filter. Model-specific redistribution rights should be checked before publishing converted weights.

The encoder accepts a 64 x 64 mask replicated into three channels; the decoder accepts 1000 encoder features and seven normalized position/material controls. The real-valued coefficient transformation preserves the upstream complex pole/zero equations. There are 32 parallel branches with two biquad sections each. Each channel owns its own delay state. Inference runs in a managed private worker, not the audio callback. The filter checks finite coefficients and pole stability before admitting a bank. The current digital resonances follow the host sample rate, as in the upstream implementation; physical calibration to a training sample rate is not established.

Build opt-in with neural_resonator in SOUND_EFFECTS. For the self-contained Linux x86_64 CPU build, use the builder-owned SOUND_WORKER_ORT_CPU_ROOT described in [worker runtime packaging](worker-ort-packaging.md). The original SOUND_RESONATOR_ORT_INCLUDE and SOUND_RESONATOR_ORT_LIBRARY inputs remain for developer builds. SOUND_RESONATOR_TEST_MODELS enables real-model tests.

## Qualification

Local export compared twelve shape/material cases against TorchScript (maximum absolute coefficient error 2.265e-6). Real libobs tests passed at 48 kHz CPU and CUDA hybrid, and 44.1 kHz CUDA hybrid, including independent stereo state, material/shape changes, additive strikes, exact zero-mix dry output, and invalid geometry bypass. CUDA profiling observed 380 encoder and 45 decoder CUDA node executions and no CPU nodes in the tested graphs. The complete selected Sound build passed 16 CTest cases and registered 19 sources. The real Qt editor test imported a browser-generated PGM, redrew a triangle and saved a new strike position.

The snapshot and strike procedures expose status, requested/published revisions, and audition to control clients. Direct HyperShader geometry synchronization and live Sight mask routing are not implemented. PGM is a manual interchange path. This is not yet a hard-real-time deadline guarantee, chromatic instrument, or calibrated physical-material simulator.
