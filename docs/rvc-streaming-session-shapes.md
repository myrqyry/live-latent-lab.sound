# Fixed ORT session dimensions for streaming RVC

Experimental opt-in build, independent of the device-resident bridge. No graph/manifest mutations, extra resident pitch sessions, wire ABI or configured delay changes. Existing common graph SHA checks unchanged.

The worker always feeds ContentVec [1,19200] and the decoder [1,192,29] with pitch [1,29] and sid [1]. Native decoder output is 9280/11600/13920 samples at 32/40/48 kHz, respectively. ORT AddFreeDimensionOverrideByName specializes ContentVec samples, and decoder batch/time, before session creation. Symbolic graph outputs are inferred by the runtime. RMVPE needs both padded 128-frame warmup and 64-frame steady inputs; remains dynamic and single resident session. The static voice encoder remains the separately prepared graph from the preceding qualification.

## Evidence

Offline exploratory explicit CPU ORT BASIC folding on Miku graphs: ContentVec 987 -> 496 nodes; decoder 572 -> 266; RMVPE 348 -> 331 for either fixed shape. Three synthetic cases per profile passed allclose for ContentVec and RMVPE, and exact decoder output for the three observed cases. This scratch experiment did not replace the original graph files; the implemented option specializes existing graph dimensions at runtime instead. RMVPE showed little graph simplification relative to duplication cost, so no static pitch sessions were introduced.

RED missing session-shapes header; GREEN actual ORT 1.23.2 CPU session contract checks at all three native voice rates (9 checks). Explicit offline Python ORT 1.30.0 CPU comparisons, 24/24 across 3 rates (4 ContentVec speech/silence cases + 4 decoder latent/pitch cases each). Maximum ContentVec absolute error 4.247e-6, relative L2 1.476e-6; all twelve observed decoder comparisons exact. These do not establish exact CUDA waveform identity. Strict separate baseline and candidate worker builds with -Wall -Wextra -Werror and reproducible build wrapper passed.

Actual CUDA Miku static encoder package, sequential 20 s tests:

| Path | p50 ms | p99 ms | max ms | misses |
|---|---:|---:|---:|---:|
| Baseline | 48.72 | 53.52 | 53.95 | 0 |
| Session overrides | 47.01 | 53.81 | 62.43 | 0 |

Both 133 blocks/798000 samples, nonempty wet, reset and malformed frame rejection passed. Both actual three-block profiles passed all four inspected heavy operator CUDA placement checks. Profile event counts over 25 calls:

| Stage | Baseline CPU | Candidate CPU | Baseline CUDA | Candidate CUDA |
|---|---:|---:|---:|---:|
| ContentVec | 2000 | 0 | 9700 | 10375 |
| Decoder | 875 | 0 | 8475 | 6675 |

These are profiled operator executions, not unique nodes or total CPU work. No internal Memcpy events in these two stage profiles for either path. Ordinary host inputs/outputs remain. ContentVec CUDA summed event duration increased in this run despite removal of CPU shape operations; p99 was essentially unchanged. No substantial latency speedup established. RMVPE remained unchanged; prior profile indicates it is a larger GPU compute target than its small shape overhead.

Actual isolated OBS with candidate, existing static encoder packages:

| Model native rate | Host rate | Hops | Last processing ms | Callback p99 us |
|---|---:|---:|---:|---:|
| Soothsayer 32000 | 44100 | 66 | 44.9 | 9.407 |
| Mabel 48000 | 48000 | 66 | 48.5 | 9.818 |
| Miku 40000 | 48000 | 66 | 44.4 | 9.026 |

All three pass wet mono/dry stereo, exact 450 ms dry marker, zero retries and queue fault counters, 1000 observed callbacks per run with no observed allocations/frees/locks/waits or 10 ms overruns.

Actual 25 s mixed Miku/Sight qualification (6131 MiB initially free): 167 hops, zero retries/faults, peak whole-device 3749 MiB, sampled last-hop median 46.9 ms (range 43.6–56.3), four Sight CUDA sessions, three successful GPU warp probes (2/3/2, no CPU warp/denials), actual matte and pixel changes, 25 overlapping samples. 3200 callbacks p99 12.723 us, max 37.358 us, zero observed allocation/free/lock/wait or over-budget callback. Prior two static encoder host mixed runs sampled medians 47.8 and 48.9 ms, peak 3866/3864 MiB. These are separate sequential trials, not isolated memory or full per-hop latency distributions. One candidate mixed trial does not prove universal reliability.

## Reproduce

```sh
d="$HOME/loam/.cache/dac44-onnx-c831ed0"
export RVC_ORT_INCLUDE="$HOME/loam/live-latent-lab-sight/external/onnxruntime-linux-x64-1.17.1/include"
export RVC_ORT_LIBRARY="$d/cuda-runtime/libonnxruntime.so.1"
export RVC_BUILD_DIR=/tmp/rvc-session-shapes-build
export LD_LIBRARY_PATH="$d/cuda-runtime:$d/cuda-deps/nvidia/cudnn/lib"
tests/build-rvc-session-shapes.sh
"$RVC_BUILD_DIR/shapes-test" "$HOME/loam/.cache/rvc-streaming-voices/miku-static120" 40000
# Compare using verify-rvc-streaming-native.py and verify-rvc-session-shape-parity.py.
# Select the candidate helper explicitly for isolated OBS qualification.
```

Evidence external `AI-Library/Audio/rvc-static-stages.mJaJQl/` including probe.log, qualification/*.log and per-stage profiles, mixed audio/video/summary logs, and obs-*.log. Native reports/WAV in Miku static package (stage-baseline/stage-shapes labels). Scratch optimized graphs in external directory, original assets preserved. No model weights committed. No deployment, push, full Sound suite, subjective listening or full cross-rate host matrix this pass. Candidate remains separate build; no default worker promotion. Next investigate FCPE/SwiftF0 against actual RMVPE pitch/voicing accuracy and GPU budget, without changing working default.

## Current preparation workflow

See [streaming pitch alternatives and one-command checkpoint preparation](rvc-streaming-pitch.md) for the integrated local importer, explicit FCPE helper and latest qualification. Earlier measurements above remain historical evidence.
