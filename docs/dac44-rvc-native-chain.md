# DAC44 and streaming RVC native OBS filter chain — 2026-12-05

Previous concurrent qualification used separate libobs processes.
This probe loads a fresh combined Sound module with rvc,
rvc_streaming and codec_dac44 selected, creates one actual audio
source with both native filters, and exercises both add orders.
Both workers start before either readiness wait, through the
existing common GPU initialization lease. No priority or pressure
policy enabled. DAC44 uses crop, partial encoder, compact/shared
arena; RVC uses the already qualified fixed-shape FCPE helper and
matching local Miku package. Actual RTX 2070 SUPER/CUDA/ORT 1.23.2;
no production install or default change.

At 48 kHz stereo, send an impulse at index 17 with distinct channel
amplitudes while both filters have mix=0. Require every returned
sample exactly equal to the expected delayed impulse at index
17+44,640. 480+450 ms is the configured combined dry delay, not
measured perceptual wet latency. Set mix=1 on both, settle for 3 s,
then feed paced 10-ms packets of local speech. Require complete
finite bounded mono wet capture, nonzero energy, ready states,
zero pipeline fault counters and zero automatic RVC retries.
Initial 12/15-second stress runs passed. Final 10-second repeats
also inspect actual callback order on the dispatch thread via the
existing test-only interposer; order is observed, not assumed from
source enumeration. This adds no production callback or runtime
dependency.

| Final repeat | DAC44 then RVC | RVC then DAC44 |
| --- | ---: | ---: |
| Dry frames (exact) | 72,000 | 72,000 |
| Combined dry delay samples | 44,640 | 44,640 |
| Wet stress frames | 480,000 | 480,000 |
| DAC44/RVC stress hops | 107/67 | 107/67 |
| Actual packet order checks | 1,450 | 1,450 |
| Incorrect callback order | 0 | 0 |
| DAC44 whole hop p50/p95/p99/max ms | 22.581/32.582/35.674/38.769 | 22.860/39.620/41.673/41.736 |
| RVC whole hop p50/p95/p99/max ms | 34.300/53.351/57.547/57.547 | 33.054/51.148/56.486/56.486 |
| DAC44 encoder cache reuse | 107/107 | 107/107 |
| Simultaneous host work ms | 739.634 | 780.483 |
| Dispatch p99/max us | 57.297/1147.133 | 44.422/3495.488 |

All four trials passed. The first two longer runs completed 290 DAC44
and 180 RVC stress hops; the instrumented repeats add 214 and 134,
respectively. All 8 configured CTests passed on the fresh combined
build. Final repeats had no observed callback allocations, frees,
locks or waits and no callback or whole-dispatch >=10 ms.
The first longer DAC44-first test had one whole libobs dispatch
15.359 ms, despite individual callback max 571.168 and 28.082 us.
Do not erase that scheduler/dispatch outlier or claim a hard
real-time guarantee. Instrumentation does not intercept every
possible custom allocator. Full retired DAC parent/child and RVC
hop traces have contiguous IDs, zero drops, correct child matching,
and measured host interval intersection. Not GPU-kernel overlap.
Five negative trace checks rejected corrupted evidence.

This tests audio chaining, not identical output between orders,
actual perceptual wet delay, full desktop OBS frontend, simultaneous
Sight in the same process, dynamic filter removal or prolonged
contention. No claim about other GPUs or combined modules with
all experimental effects selected.

## Reproduction

Build using the previous qualified ORT headers/library and runtime
path in a new Unix build directory with:
```sh
cmake -S . -B "$build" -G Ninja -DSOUND_EXPERIMENTAL=ON \
  '-DSOUND_EFFECTS=rvc;rvc_streaming;codec_dac44' -DBUILD_TESTING=ON \
  -DCMAKE_BUILD_TYPE=Release \
  -DSOUND_RVC_STREAMING_ORT_INCLUDE="$ort_include" \
  -DSOUND_RVC_STREAMING_ORT_LIBRARY="$ort_library" \
  -DSOUND_RVC_STREAMING_RUNTIME_PATH="$runtime_path" \
  -DSOUND_DAC44_ORT_INCLUDE="$ort_include" \
  -DSOUND_DAC44_ORT_LIBRARY="$ort_library" \
  -DSOUND_DAC44_RUNTIME_PATH="$runtime_path"
cmake --build "$build" -j2
ctest --test-dir "$build" --output-on-failure
```

Use the existing trusted prepared DAC44 and FCPE packages and helper.
Check >=5500 MiB free before each run (local conservative admission
guard, not a minimum VRAM recommendation). Use a fresh private Unix
directory for each order and copy retired evidence to the desired
storage. Do not stop unrelated GPU processes.

```sh
private=$(mktemp -d /tmp/sound-chain.XXXXXX)
mkdir "$private/config"
export SOUND_CHAIN_TEST_CONFIG="$private/config"
export LLL_GPU_INIT_LOCK_DIR="$private"
export SOUND_DAC44_CHILD_TRACE_DIR="$private"
export SOUND_DAC44_HOP_TRACE=1 SOUND_RVC_STREAM_HOP_TRACE=1
export SOUND_DAC44_LIVE_CROP=1 SOUND_DAC44_LIVE_ENCODER=1
export SOUND_DAC44_COMPACT_ARENA=1 SOUND_DAC44_SHARED_ARENA=1
export LLL_GPU_AUDIO_PRIORITY=0 LLL_GPU_ADAPTIVE_CADENCE=0
timeout 80 xvfb-run -a "$build/verify-dac44-rvc-chain" \
  "$build/live-latent-lab-sound.so" "$PWD/data" \
  "$build/sound-dac44-native" "$dac_model_root" \
  "$fcpe_worker" "$fcpe_model_root" "$speech48" dac-rvc 10 \
  >"$evidence/chain.log" 2>&1
python3 tests/verify-dac44-rvc-chain-trace.py "$evidence/chain.log" \
  "$private"/dac44-child-*-compact-shared-partial-crop.bin
```

Repeat with rvc-dac and separate private directory/evidence.
The CMake probe is manual, not an automatically registered GPU test.
Raw logs, retired traces, per-order JSON, fresh build and CTest logs,
and matching four executable hashes are preserved at Windows
AI-Storage/benchmarks/sound-native-chain-20261205.

## Live removal, cancellation and replacement follow-up

The same manual probe accepts SOUND_CHAIN_LIFECYCLE=waiting, dac,
or rvc. The ordinary steady-state mode is unchanged. This follow-up
used the previously hash-verified combined module and helpers built
for the 5940588 checkpoint, not a rebuild of concurrent RVC import
changes. The updated test executable was built separately.

Waiting mode holds a freshly created private initialization lease
before creating both filters, verifies both waiting_gpu states and
absence of either direct helper child, removes both filters, and
requires both real destructor callbacks to return before releasing
the lease. The test interposes destruction only in this executable,
alongside the existing callback timing probe. The initial experiment
showed that obs_wait_for_destroy_queue alone can return before the
destructor: its sub-millisecond queue-submission timings are not
retirement measurements. Final results supersede those timings.

Live modes begin with the ordinary exact 930 ms marker and wet
stress checks. The first effect is removed on a management thread
while the fixture continues paced 10 ms dispatch. During the
transition either the prior chain order or the surviving callback
alone is accepted; afterwards the latter is required. The test
matches exact helper executables among this process's direct
children, opens pidfds for both, requires the removed filter's
actual destructor return and old helper exit within two seconds,
and checks that the surviving helper retains its original PID,
ready state, advancing hops and zero pipeline faults/retries.
It then verifies settled exact single-filter dry delay, creates a
replacement off-chain while continuing survivor dispatch, waits
for the replacement's new helper to become ready, attaches it and
checks actual callback order, restored exact combined dry delay and
five seconds of full wet audio. No production filter lifecycle or
audio behavior was changed.

| Final test | Result |
| --- | --- |
| Cancel both waiting, DAC44 created first | 100.645 ms, no helper spawned |
| Cancel both waiting, RVC created first | 90.623 ms, no helper spawned |
| Remove DAC44, RVC survives | 110.808 ms, old 1913275 exited, survivor 1913314, new 1913682 |
| Remove RVC, DAC44 survives | 130.839 ms, old 1913906 exited, survivor 1913964, new 1914261 |

| Live replacement | Remove DAC44 | Remove RVC |
| --- | ---: | ---: |
| Transition interval dispatched frames | 9,600 | 9,600 |
| Settled survivor dry delay | 21,600 samples (450 ms) | 23,040 samples (480 ms) |
| Restored combined delay | 44,640 samples (930 ms) | 44,640 samples (930 ms) |
| Final wet frames | 240,000 | 240,000 |
| Total dispatched 10-ms packets | 3,090 | 3,020 |
| Dispatch p99 / max us | 40.757 / 742.683 | 46.838 / 722.915 |
| Callback order errors / packet budget misses | 0 / 0 | 0 / 0 |

Both live tests also passed in the preliminary series before the
destructor measurement correction. All four final lifecycle cases
passed. No observed callback allocations, frees, locks or waits,
and no callback over 10 ms in either final live run. All four
executable hashes matched before/after. Eight CTests in the
existing combined build passed again. The current import changes
were not included in that binary or this test's commit.

The transition frame count covers the paced dispatch chunks
around retirement; it is not the count of frames executed
simultaneously with the destructor. Marker comparisons occur
after settling the changed chain and flushing its dry histories,
not at the instant the filter is removed. These tests establish
retirement, survivor continuity, reinitialization and settled
alignment, not click-free editing or sample continuity across
a deliberate change in total delay. The same-process Sight,
perceptual quality and extended live desktop tests remain open.

For reproduction use the prior chain build and explicit trusted
helper/model paths. Repeat the original probe command with a
new private directory and duration 5, adding the following
environment option for each case:

```sh
SOUND_CHAIN_LIFECYCLE=waiting # both add orders; no GPU allocation
SOUND_CHAIN_LIFECYCLE=dac     # use dac-rvc order
SOUND_CHAIN_LIFECYCLE=rvc     # use rvc-dac order
```

Export the selected variable before running the probe (or prefix
the command with the assignment). Keep the existing >=5500 MiB
free guard for the live modes; the waiting fixture holds the
lease and requires no CUDA allocation. Do not kill unrelated
GPU workloads. The earlier guard initially blocked this live
test until the unrelated inference job released VRAM on its own.
Use a fresh Unix private directory with /tmp/sound-chain- prefix.
The ordinary single-lifetime trace validator is for steady
chains only: lifecycle logs deliberately contain multiple
worker lifetimes. Raw logs, per-helper retired traces and hashes
are preserved on Windows at
AI-Storage/benchmarks/sound-chain-lifecycle-20261205.
No installation, default change or push.


## Same-process video follow-up

See [native chain with dual XL Sight](dac44-rvc-sight-native-chain.md)
for both actual audio filter orders with simultaneous live video motion,
valid matte geometry, complete retired traces and pinned binary receipts.
The lifecycle mode remains an audio-only test.
