# Trained brosoundml models and RAVE context screen (2026-12-06)

Follow-up to [native backend screen](brosoundml-native-screen.md).
Same source fc2d58f187d5c6397b33b22cc2bc9d5b1bbe316e, pinned
dependency graph, native Linux CPU/CUDA build, RTX 2070 SUPER.
No production installation or dependency link into Sound.

## Trained listening stack

Two small checkpoints fetched to the mounted Windows volume
from https://huggingface.co/datasets/wlejon/brosoundml-data
revision 6bfa15dca649d6e6b52a9b27a1032f4e49abc362.
Read and preserve model-specific provenance/README and LICENSE.
Do not infer model license from the repository's MIT scaffold.

| Artifact | Bytes | SHA256 | License per publisher |
| --- | ---: | --- | --- |
| phoneme/english.bpm | 1112500 | c94eead6ba1ba34edea21c5554751508cffa596fc40098ab535250fbdba273b1 | Research-use-only; ESD training corpus restrictions |
| wake/computer.bw | 65713 | 5f119ff466924014bbc614d8fa42d858cbba6c251656447e10be4d3d77368b5e | Apache-2.0 |

The phoneme checkpoint is not suitable for general commercial
distribution without clearance/retraining; use only for local
research. Neither weight is bundled or automatically downloaded.

Test uses two loaded immutable nets (one per model), with two
independent sessions per net. One owner thread drives the direct
and shared ListenBus paths, checks each packet's event/score
agreement and finite posteriors. Shared PCEN mel serves phoneme,
wake and SensorHub. No cross-thread reads of upstream snapshots.
Reference template enrolled from one rendition at threshold .30,
then reconstructed from plain class sequence on both sessions.
Four renditions each of computer and banana, with one positive
also used for enrollment. 1 s leading and .5 s trailing silence,
20 ms packets, resampled to 16 kHz. Device explicitly checked.
Synthetic speech, not human-speech accuracy or calibrated FAR.

eSpeak-NG en-us/en-gb at 145/175 wpm; Kokoro using existing
qualified local audio.cpp CUDA backend, af_heart/bf_emma,
speed .9/1.1, seed 42. No new TTS model download. Speech
fixtures preserved as local WAVs. For eSpeak:
```sh
mkdir /new/speech
for word in computer banana; do
  for voice in en-us en-gb; do
    for speed in 145 175; do
      espeak-ng -v "$voice" -s "$speed" \
        -w "/new/speech/$word-$voice-$speed.wav" "$word"
    done
  done
done
```
Then:
```sh
BROSOUNDML_SOURCE=/path/to/brosoundml \
BROSOUNDML_BUILD=/path/to/build \
BROSOUNDML_WEIGHTS=/path/to/local/pinned/weights \
BROSOUNDML_SPEECH=/new/speech BROSOUNDML_DEVICE=CUDA \
BROSOUNDML_SCREEN_BUILD=/new/scratch \
  tests/verify-brosoundml-trained-listen.sh
```

| Fixture/device | Mel frames | Keyword hits | Keyword distractors | Wake hits | Wake distractors | Median ms/packet | p95 ms | Max ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| eSpeak CUDA | 1923 | 2/4 | 0/4 | 0/4 | 0/4 | 1.598 | 3.303 | 8.205 |
| eSpeak CPU | 1923 | 2/4 | 0/4 | 0/4 | 0/4 | 4.870 | 5.819 | 23.456 |
| Kokoro CUDA | 2248 | 4/4 | 0/4 | 2/4 | 0/4 | 1.384 | 5.147 | 9.769 |

Max direct/shared phoneme posterior difference 1.55e-6,
0, 1.58e-6 respectively. All event and wake-score parity checks
passed. Template lengths 9 (eSpeak), 17 (Kokoro). Fixed wake
detector fires twice on both US Kokoro target renditions; no
British renditions detected. Wake peak score includes untrusted
warmup scores (upstream explicitly suppresses fires before the
GAP window fills), not calibrated confidence. Reported detections
are per clip, not per unique event. Do not enable voice commands
from this screen. No real microphone, noisy speech, speaker
diversity or extended false-trigger assessment. CPU run is an
intentional baseline, not a neural fallback. Timing excludes
the subsequent standalone reference call and is not a controlled
whole-system performance benchmark.

## RAVE weights and recovered offline converter

Intelligent Instruments Lab's Thales magnets model:
https://huggingface.co/Intelligent-Instruments-Lab/rave-models
revision c25a03d625840c40cd3a48779ed72f2a1947d7b4.
File magnets_b2048_r48000_z8.ts, 113737572 bytes,
SHA256 724c6bc4ba380983d534374c016ed0331ddfd689e6168c08f99d44778c9c6f4e.
Collection license CC BY-NC 4.0; local noncommercial research
only, no redistribution as part of Sound. Checkpoint name matches
the historical upstream reference. Original converter and
reference scripts were removed at fc2d58f but are present at
1702f3da7f7f17c87ef514434da5e06fbb4de47a. No RAVE C++ source
diff between those two commits. Extract into private scratch,
not into the live project or upstream source tree:
```sh
git -C /path/to/brosoundml show \
  1702f3da7f7f17c87ef514434da5e06fbb4de47a:scripts/convert-rave.py > /scratch/convert-rave.py
git -C /path/to/brosoundml show \
  1702f3da7f7f17c87ef514434da5e06fbb4de47a:scripts/rave_reference.py > /scratch/rave_reference.py
CUDA_VISIBLE_DEVICES="" python /scratch/convert-rave.py /path/to/magnets_b2048_r48000_z8.ts /scratch/converted
CUDA_VISIBLE_DEVICES="" python /scratch/rave_reference.py --dump /scratch/converted /scratch/converted
```
Conversion uses local PyTorch 2.14.0+cu130/safetensors 0.8.0
on CPU; no Python runtime dependency for the native inference
path. Only load trusted, verified TorchScript assets. 106 tensors
round-trip bit-for-bit. Config and weights:
- config.json SHA256 8358c68ed1a27c956d46febed4230cdb19ad92221440536d4822e9ebfdc02df9
- model.safetensors SHA256 59b4eea19d5a1cbe922d42e8b0c69dcf4b7f9afc51677b48a245d83d6291da69

Actual upstream native CUDA test with the generated reference
fixtures (not a silent SKIP):
```sh
cmake --build /path/to/build --target brosoundml_test_rave
BROSOUNDML_RAVE_DIR=/scratch/converted BROTENSOR_DEFAULT_DEVICE=cuda \
  /path/to/build/tests/brosoundml_test_rave
```
Require explicit CUDA marker and PASS. Actual 16384-sample,
8-frame test, 48 kHz, 8 cropped/128 full latents, ratio 2048:
encoder peak error 1.323e-5, deterministic decoder 1.535e-6,
injected-noise 1.401e-6, stereo 1.416e-6.
These compare the original historical Python offline reference,
not a fresh TorchScript streaming parity oracle.

## Bounded deterministic context experiment

Tested actual local speech fixture resampled to 48 kHz, first
100 complete 2048-sample hops (4.267 seconds). Full clip encode
and deterministic decode are the reference. Each test hop
recomputes with up to C preceding aligned waveform hops, emits
only the newest decoded hop. No future context; warm start uses
all prior available frames. Error measured in float before WAV
writing. On this checkpoint only:

| Prior hops | Relative waveform L2 | Peak abs error | Median ms | p95 ms |
| ---: | ---: | ---: | ---: | ---: |
| 0 | .999903 | .248414 | 2.099 | 3.928 |
| 2 | 1.07588 | .373448 | 1.768 | 3.192 |
| 4 | 1.13125 | .278912 | 1.701 | 3.404 |
| 8 | 1.00068 | .182682 | 1.848 | 3.887 |
| 16 | .349783 | .125211 | 1.941 | 3.827 |
| 20 | .0436681 | .0147171 | 2.045 | 3.921 |
| 24 | .000653014 | .000419248 | 1.922 | 3.332 |
| 28 | .00000388046 | .00000249967 | 2.117 | 3.944 |
| 32 | .00000388046 | .00000249967 | 2.236 | 4.209 |

Initial 48-hop fixture yielded exact full-clip parity at
32 prior hops. The longer screen shows 8 prior waveform hops
sufficient for latent relative error 5.36844e-7, but decoder needs
a larger context. Cache 33 most recent latent frames, encode
with 8 preceding waveform hops, decode history and emit latest
2048 samples. Split path passes explicit relative <1e-4 and
peak <1e-5 gate: 3.88046e-6 relative, 2.49967e-6 peak.
Median/p95/max 2.148/4.199/4.618 ms per 42.667 ms hop.
The 32 historical hops are retained history, not lookahead.
This is isolated unpaced compute, not total host latency or
a guarantee for all model architectures. Working storage is
bounded in history length but uses heap vectors and full model
calls on the worker. No real-time callback integration yet.
Stochastic noise/stereo parity passed separate upstream offline
tests but their streaming continuity is not qualified.

Also decoded a copy of the full latent grid with axis 2 increased
by 1.5 at every frame. All 204800 samples finite, relative
waveform change 1.43778; actual audible waveform manipulation
demonstrated by numeric difference, not subjective listening.
Reference, modified, every context variant and split WAV saved.

```sh
BROSOUNDML_SOURCE=/path/to/brosoundml \
BROSOUNDML_BUILD=/path/to/build \
BROSOUNDML_RAVE_DIR=/scratch/converted \
BROSOUNDML_SPEECH=/path/to/local/fixture.wav \
BROSOUNDML_SCREEN_BUILD=/new/scratch \
  tests/verify-brosoundml-rave-context.sh
```

Next: a bounded resident CUDA RAVE worker with aligned 2048
sample transport, explicit model compatibility, cached latent
history, reset and discontinuity semantics, generation-safe
latent controls, followed by actual OBS filter and contention
qualification. Do not use short fresh-cache windows or silently
fall back to CPU. No production installation, push, sanitizer
suite, actual OBS run or listening assessment this pass.

Local evidence: `/media/myrqyry/Windows/brosoundml-eval.vBgGJ2`.
