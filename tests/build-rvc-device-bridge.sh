#!/usr/bin/env bash
# Explicit local CUDA bridge build; separate executable, no install/default changes.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${RVC_ORT_INCLUDE:?qualified ORT headers}" "${RVC_ORT_LIBRARY:?qualified ORT GPU library}" "${RVC_BUILD_DIR:?private output directory}" "${RVC_CUDA_ROOT:?explicit CUDA toolkit}" "${RVC_CUDA_ARCH:?explicit GPU architecture, e.g. sm_75}"
mkdir -p "$RVC_BUILD_DIR"
flags=(-std=c++17 -O2 -Wall -Wextra -Werror -I"$repo/src" -isystem "$RVC_ORT_INCLUDE" -isystem "$RVC_CUDA_ROOT/include")
libs=("$RVC_ORT_LIBRARY" -lfftw3f -lcrypto -ldl -L"$RVC_CUDA_ROOT/lib64" -lcudart -Wl,-rpath,"$(dirname "$RVC_ORT_LIBRARY")")
"$RVC_CUDA_ROOT/bin/nvcc" -std=c++17 -O2 -arch="$RVC_CUDA_ARCH" -I"$repo/src" -c "$repo/src/engines/rvc_device_bridge.cu" -o "$RVC_BUILD_DIR/bridge.o"
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-device-bridge.cpp" "$RVC_BUILD_DIR/bridge.o" "${libs[@]}" -o "$RVC_BUILD_DIR/bridge-test"
"${CXX:-c++}" "${flags[@]}" -DRVC_DEVICE_BRIDGE "$repo/tools/rvc-streaming-worker.cpp" "$RVC_BUILD_DIR/bridge.o" "${libs[@]}" -o "$RVC_BUILD_DIR/rvc-device-worker"
"${CXX:-c++}" "${flags[@]}" "$repo/tools/rvc-streaming-worker.cpp" "$RVC_ORT_LIBRARY" -lfftw3f -lcrypto -ldl -Wl,-rpath,"$(dirname "$RVC_ORT_LIBRARY")" -o "$RVC_BUILD_DIR/rvc-host-worker"
echo 'Built host and device workers. Run bridge-test with explicit qualified CUDA runtime library path.'
