# Lossless compact FP16 RVC retrieval (2026-12-06)

An opt-in resident index representation inspired by Mobile RVC.
No FAISS serialization change, new index files, wire protocol,
callback work, GPU retrieval or production package modifications.
The existing FP32 implementation remains the default.

Set RVC_RETRIEVAL_FP16=1 in the environment of the experimental
retrieval helper (or its OBS parent) to request compact mode.
The offline native verification action respects the same setting.
On supported x86 GCC/Clang builds, runtime AVX/F16C availability
is checked before executing targeted intrinsic functions; the
rest of the binary retains its ordinary compilation target.
Unsupported CPU/build or lossy vector input rejects the explicit
request, rather than silently selecting FP32. No ARM optimization
in this pass.

FP32 centroids, original list geometry, IDs and index digest
checks are unchanged. Vectors are converted one list at a time
to uint16 binary16 storage. Every decoded eight-component group
must be byte-identical to its FP32 source (including signed zero);
finite/range checks are retained. This rejects underflow, rounding
and overflow rather than accepting approximation. The temporary
FP32 list is released during construction. Distances use FP32
lanes and reconstruction uses FP64 weights/accumulation with
only the eight selected rows expanded. Exact-match weighting,
sparse-list bypass, strength and protection controls remain.
No general claim of bit-exact arithmetic across compilers or
different execution targets.

## Actual index qualification

Three existing local voice indexes, 16 separate 19200-sample
windows of actual speech through the existing ContentVec graph,
59 query rows/window, four interleaved paired timings per window,
50% blend. CPU Ryzen 7 7700, ordinary optimized C++17 build.
Reference FP32 and compact mode use the same loaded index and
query features. Final results:

| Voice | Rows | FP32 bytes | FP16 bytes | Retrieved frames | Original median ms | Compact median ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Miku | 10170 | 31242240 | 15621120 | 944 | 1.983 | 1.355 |
| Soothsayer | 64084 | 196866048 | 98433024 | 929 | 6.950 | 6.418 |
| Mabel | 34392 | 105652224 | 52826112 | 942 | 4.224 | 3.613 |

Independent FP16 round-trip inventory checked all 83,440,128
stored vector components with zero mismatches. Final native
bitwise guard accepts all three. Across 2832 frame comparisons,
2815 successful retrievals, all 22520 nearest neighbor positions
and ordering matched exactly; same 17 sparse bypasses; zero
maximum absolute and relative feature error. Resident vector
payload halves (not total RSS or on-disk size). Isolated timings
include the effects of explicitly vectorized F16C/AVX distance
versus the original compiler-generated FP32 implementation, so
they do not isolate memory-bandwidth effects. No general latency
or quality guarantee.

RED missing compact storage; GREEN exact synthetic and real index
tests. RED initial implementation accepted lossy values; GREEN
rejects 1.0001, 65505, 70000, and FP32 subnormal 1e-40 without
changing the default reader. Duplicate exact matches, sparse
bypass and zero blend checked. Final ASan/UBSan synthetic tests
pass without diagnostics; GCC and Clang strict compilation and
storage tests pass. Existing FP32 package/rejection gate and real
NumPy Miku reference pass. No fuzzing or exhaustive cross-CPU
test performed.

## Actual native runtime

Same existing Soothsayer native-import mixed-precision package,
48 kHz host, private isolated OBS, rebuilt CUDA retrieval helper,
original then compact environment. Both actual retrieval control
trials pass changes 5050 -> 8180 -> 0, same worker generation,
wet output and exact 21600-sample dry delay. 1500 observed
callbacks each, zero queue faults/retries, allocation/free/lock/
wait or >10 ms. FP32/compact callback p99 16.320/11.561 us,
max 4002.212/27.461 us. Available GPU memory differs (5204/5852
MiB), so do not attribute callback timing changes to storage.
These OBS runs predate the final numeric-equality to bitwise
round-trip guard tightening. Child stderr discarded by OBS;
environment is passed to child. Final native socket test below
directly verifies activation marker.

Final rebuilt bitwise-guard worker, private Soothsayer package,
15 seconds paced actual CUDA conversion, 100/100 hops,
600000 finite samples, zero processing or scheduled misses,
p50/p95/p99/max 27.695/30.062/31.654/37.833 ms, resident reset
wet output and malformed frame rejection pass. Exact
RVC_RETRIEVAL_FP16 enabled vector_bytes=98433024 marker captured
in child log. Native verification passed. This is a single
compact run, not a matched end-to-end performance comparison.
Existing library package files unchanged. No installation,
full combined suite, mixed Sight qualification or listening test.

Reproduce focused tests on supported hardware:
```sh
c++ -std=c++17 -O3 -Wall -Wextra -Werror -I src tests/verify-rvc-compact.cpp -o /tmp/compact-test
c++ -std=c++17 -O3 -Wall -Wextra -Werror -I src tests/benchmark-rvc-compact.cpp -o /tmp/compact-bench
python tests/verify-rvc-compact-fixtures.py --test /tmp/compact-test --bench /tmp/compact-bench
python tests/prepare-rvc-retrieval-queries.py --hubert /path/hubert.onnx --speech /path/16k.wav --output /new/queries.raw
/tmp/compact-bench /path/retrieval.index /new/queries.raw
```

Next: explicit user-facing lossless compact mode and package
preflight reporting, or independent formant shifting work.

Evidence: `/media/myrqyry/Seagate Hub/AI-Library/Audio/rvc-compact-retrieval.sS3XxZ`.
