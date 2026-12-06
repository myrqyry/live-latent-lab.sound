# Mobile RVC-inspired decoder experiments (2026-12-06)

Two independent test-only experiments inspired by Mobile RVC at
0d392d20d67dcb1e167aace1aa14f7c1e362c016
(see [native research](rvc-mobile-native-research.md)). No changes
to the live worker, package manifests, precision-report schema,
production graph assets or audio callbacks. Both experiments are
screening, not promotion gates.

## Polyphase upsampling

Mobile RVC packs transposed convolution into output phases for its
native CPU kernel. Our ONNX-specific experiment packs the phases
into one ordinary stride-1 Conv, followed by reshape, transpose
and interleaving reshape. For output phase r, upsample factor s,
left padding p and input offset q, the weight tap is
k = r + p - q*s; taps outside the original kernel are zero.
Output bias is repeated per phase. The restricted converter only
accepts flat graphs with constant non-overridable weights/bias,
single-group 1D dilation-one transposed convolution, zero output
padding and exact integer upsampling geometry. It preserves the
original input/output tensors, rejects unsupported attributes and
caps packed weight allocation. Not a general ConvTranspose
converter or Mobile RVC's actual ARM NEON kernel.

RED missing converter; GREEN 36 CPU ORT edge/random comparisons,
six stride/kernel/pad geometries, lengths 1/2/29, multi-batch and
boundary impulse; unsupported output padding and overridable
initializer rejection. Existing graph not mutated.

Reproduce with the existing local ORT CUDA environment:
```sh
python tests/verify-rvc-polyphase.py
python tests/benchmark-rvc-polyphase.py --decoder /path/voice.dec.onnx \
  --output /new/scratch
```

Actual RTX 2070 SUPER, ORT 1.23.2, fixed batch 1/time 29, same
latent/pitch feeds, eight seeded numerical pairs per decoder,
40 timed calls per session, profiling enabled. Order original,
polyphase, original repeat. All 32 waveform comparisons pass
existing candidate numerical bounds (2% relative L2 and 0.02
absolute); exact reference repeat for every voice. 4032 inspected
heavy CUDA events per session, no inspected heavy CPU events.
This is isolated inference, not actual OBS streaming.

| Decoder | Original p50 ms | Polyphase p50 ms | Original repeat ms | Original bytes | Polyphase bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| Miku FP32 40k | 15.738 | 15.795 | 15.749 | 58135345 | 67407450 |
| Soothsayer native FP32 32k | 13.540 | 13.212 | 12.956 | 60216113 | 66603610 |
| Mabel FP32 48k | 16.763 | 17.089 | 16.958 | 62853937 | 70555226 |
| Soothsayer native mixed 32k | 5.139 | 6.304 | 5.904 | 30171767 | 33365986 |

Worst FP32 peak waveform difference 1.189e-6; mixed precision
worst relative L2 0.000549, peak 0.000489. Graphs are not
byte-identical. Size increases 10.6–16.0%. No consistent speedup;
mixed precision slows down. Do not create importable precision
reports or select these graphs. The ONNX packing overhead is not
representative of a fused/interleaved native CPU kernel; future
ARM or CPU experiments remain possible.

## Native single-harmonic source

Original decoder source closure at /dec/Transpose_output_0 has
358 nodes, takes only nsff0, and contains both random ops, FP32
phase generation and single-harmonic linear/tanh projection.
Implemented bounded test-only C++ oscillator with per-frame
phase accumulation, externally supplied standard-normal samples,
exact rate-derived 10ms upsampling, voiced/unvoiced amplitude
and learned scalar weight/bias. No allocation, no RNG or phase
lock state, no audio callback or runtime integration. Caller
must provide valid nonoverlapping buffers. Supports only 32/40/48
kHz, 1–120 frames, finite nonnegative pitch up to 4000 Hz.
Focused C++ tests for silence, first voiced sample, invalid
rate/count and nonfinite input pass.

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror -I tests \
  tests/verify-rvc-native-source.cpp -o /tmp/source-test
/tmp/source-test
c++ -std=c++17 -O3 -shared -fPIC -I tests \
  tests/probe-rvc-native-source.cpp -o /tmp/source.so
python tests/benchmark-rvc-native-source.py --decoder /path/voice.dec.onnx \
  --rate 32000 --library /tmp/source.so --cuda --waveform
```

Extract original source graph and actual synthesis tail for the
benchmark. Expose the source's own sampled RandomNormalLike noise
and feed those same samples into C++, so differences are not due
to unrelated noise. Seed diagnostic graph only. Same latent and
speaker inputs for both tail runs, same CUDA synthesis session.
Eight pitch cases per rate (silence, 110/220/440/880, rising and
falling ramps, repeated voiced/unvoiced transitions). Source gate
0.2% relative L2 and 0.002 peak; full waveform gate 2% and 0.02.
The native C++ source does not implement original ORT random
number generation, and this test is not a streaming equivalence
or subjective listening assessment.

| Native rate | Isolated CUDA source median ms | C++ median ms | Worst source relative L2 | Worst waveform relative L2 | Waveform cases passed |
| --- | ---: | ---: | ---: | ---: | ---: |
| 32k | 0.379 | 0.109 | 0.043270 | 0.055742 | 7/8 |
| 40k | 0.436 | 0.138 | 0.097997 | 0.190617 | 7/8 |
| 48k | 0.495 | 0.163 | 0.102671 | 0.297302 | 7/8 |

CPU ORT source-only first screen also failed at all three rates.
The paired CUDA waveform screen fails at all three rates, despite
21/24 passing output cases. Repeated voiced/unvoiced case fails
at every rate (peak absolute waveform difference 0.047709,
0.091885, 0.163254 respectively). 48k 880 Hz additionally fails
the stricter source gate. The reported source-only timings
include Python call overhead; ORT also produces/transfers the
noise, whereas C++ consumes supplied noise. They cannot establish
an end-to-end speedup. Do not promote.

## Phase discrepancy diagnosis

```sh
python tests/diagnose-rvc-source-phase.py --decoder /path/voice.dec.onnx --rate 32000
```

At a repeated 0/220/220 Hz 29-frame sequence, actual extracted
CPU ORT intermediate voiced/unvoiced mask matches exact
sample repetition at all three rates. The graph interpolates a
cumulative phase trajectory, adds integer corrections and
performs a long FP32 CumSum. The corrections can drive the
accumulator hundreds of cycles below zero. Recompute the actual
Add_8 graph increments with FP64 cumulative summation and
compare against ideal per-sample phase integration, modulo one.

| Rate | Minimum graph accumulator (cycles) | Max FP32 vs FP64 accumulation error (cycles) | Max FP64 vs ideal wrapped error (cycles) |
| --- | ---: | ---: | ---: |
| 32k | -572.0634 | 0.01580392 | 0.000006610 |
| 40k | -717.0970 | 0.04030249 | 0.000007080 |
| 48k | -627.0938 | 0.03529744 | 0.000006960 |

This directly identifies accumulated FP32 rounding as the main
phase discrepancy in the tested interrupted-pitch fixture, not
a different voiced mask. The simpler phase oscillator avoids
large accumulators, but numerical improvement relative to ideal
phase does not demonstrate better audible output or compatibility
with the trained synthesis model. Treat phase stabilization as
a separate intentional behavior change requiring actual streaming,
reset/overlap and listening evaluation, not a transparent
optimization. No production install, push, mixed workload, live
OBS or full combined-suite test for these rejected candidates.

Evidence: `/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-polyphase.cEMumJ`.

## Phase stabilization follow-up

[Independent FP64 phase experiment](rvc-phase-stabilized-synthesis.md)
preserves original stochastic source and synthesis network, passes
phase-accuracy screening for all four CUDA decoder configurations
and actual paired native streaming. Measurable FP64 cost; not
waveform-equivalent, not promoted. Listening WAVs preserved.
