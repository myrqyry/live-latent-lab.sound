#!/usr/bin/env bash
# Build-time provisioning, not an end-user setup step. No model downloads.
set -euo pipefail
[[ $# == 2 ]] || { echo "Usage: $0 pinned-audio.cpp-checkout build-directory" >&2; exit 2; }
source_root="$(realpath "$1")"
build="$(realpath -m "$2")"
revision=26b89278100deedf4d2c54488648b9ed43b9788c
[[ "$(git -C "$source_root" rev-parse HEAD)" == "$revision" ]]
git -C "$source_root" diff --quiet HEAD --
# Refuse an in-source build or an unrelated existing CMake cache.
[[ "$build" != "$source_root" ]]
if [[ -f "$build/CMakeCache.txt" ]]; then
    grep -Fxq "CMAKE_HOME_DIRECTORY:INTERNAL=$source_root" "$build/CMakeCache.txt"
fi
cmake -S "$source_root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DAUDIOCPP_BUILD_C_API=ON -DAUDIOCPP_MODEL_SET=custom -DAUDIOCPP_MODELS=meanvc2 \
    -DAUDIOCPP_DEPLOYMENT_BUILD=ON -DENGINE_ENABLE_CUDA=OFF -DENGINE_ENABLE_HIP=OFF \
    -DENGINE_ENABLE_VULKAN=OFF -DENGINE_ENABLE_METAL=OFF -DENGINE_ENABLE_NATIVE_CPU=OFF \
    -DENGINE_ENABLE_CPU_ALL_VARIANTS=OFF -DENGINE_BUILD_EXAMPLES=OFF -DENGINE_BUILD_TESTS=OFF
cmake --build "$build" --target audiocpp --parallel "${SOUND_BUILD_JOBS:-2}"
test -s "$build/bin/libaudiocpp.so.0.1.0"
printf 'SOUND_MEANVC2_AUDIOCPP_ROOT=%s\nSOUND_MEANVC2_AUDIOCPP_LIBRARY=%s\n' "$source_root" "$build/bin/libaudiocpp.so.0.1.0"
