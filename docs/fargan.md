# Experimental native FARGAN speech resynthesis

Opt into a separate Sound candidate build on Linux with the pinned upstream
Opus 1.6.1 source archive (SHA256
6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1).
No network model download or general inference runtime required.

```sh
cmake -S . -B build-fargan -DCMAKE_BUILD_TYPE=Release \
  -DSOUND_EFFECTS=fargan -DSOUND_EXPERIMENTAL=ON \
  -DSOUND_FARGAN_OPUS_ARCHIVE=/absolute/path/opus-1.6.1.tar.gz
cmake --build build-fargan -j2
ctest --test-dir build-fargan --output-on-failure
```

The adapter is compiled inside the private static Opus target using
its actual internal headers and flags. It uses LPCNet feature analysis,
FARGAN continuation initialization and synthesis with built-in weights.
The internal ABI is deliberately pinned; do not substitute system
libopus or arbitrary weights. The upstream license is installed with
the optional effect. No effect is linked into the quarantined default
build. Permanent source ID: lll.sound.fargan_filter.

48 kHz mono/stereo host, existing 20 ms DDSP resampling and fixed-delay
mono-wet pipeline; nominal 200 ms buffering. Two 160-sample 16 kHz
inference frames per hop. First feature frame primes recurrent history.
Intrinsic analysis/synthesis and resampling delay/phase not separately
compensated; this is creative speech resynthesis, not a transparent
enhancer or sample-accurate vocoder. Wet output is mono; stereo dry
retained at mix zero. Silence gate suppresses generated output for
nearly silent input. Worker owns all model and recurrent state; bounded
queue failure falls back to delayed dry and restarts with fresh state.
Large timestamp discontinuities invalidate wet and clear dry history.
Status procedure sound_fargan_status_v1 exposes status (0 loading, 1
ready, 2 error), hops, restarts, max_ns, delay_ms. No physical listening,
speech intelligibility, voice cloning, arbitrary feature-input or
full end-to-end qualification of every combined effect.

Direct real model fixture: 200 x 160 sample frames, independent
instances produced identical finite output. Actual OBS stereo route:
75 paced hops, 233.037 us max worker hop, zero restarts, mono wet
energy 382.427, stereo difference 1.45e-12, delayed dry stereo
difference 201.508 and gated silence energy zero. These are observed
synthetic tests, not a real-time deadline bound. The isolated candidate
must not replace an existing combined Sound installation.

## Combined profile verification (2026-12-02)

The installed Linux combined module registers all 12 expected types,
including FARGAN and DAC44, with the native stem picker enabled.
A separate libobs process loaded that exact installed module and ran
the FARGAN stereo wet/dry and silence test successfully with zero
worker restarts. This qualifies FARGAN coexistence and registration,
not a fresh full acceptance run of every other effect. The default
release profile remains unchanged; a single-effect candidate must
not replace a combined installation.
