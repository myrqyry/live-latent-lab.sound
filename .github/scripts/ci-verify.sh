#!/usr/bin/env bash
# Source preview: no model downloads, external inference runtimes, or services.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
[[ "${TARGET:?}" == linux-x86_64 && "${OBS_VERSION:?}" == 32.2.0 && "${MODULE:?}" == live-latent-lab-sound && "${PUBLIC_NAME:?}" == "$MODULE" ]]
[[ "${ARCHIVE:?}" == "$MODULE-linux-x86_64-obs32.2.0-test.tar.gz" ]]
[[ "${MINIMUM_TESTS:?}" =~ ^[1-9][0-9]*$ ]]
work="${RUNNER_TEMP:?}/plugin-ci"
srcwork="$RUNNER_TEMP/plugin-ci-source"
mkdir -p "$work" "$srcwork"
sdk="${SOUND_OBS_SDK:-$RUNNER_TEMP/obs-sdk/sdk}"
if [[ -z "${SOUND_OBS_SDK:-}" ]]; then
 bash .github/scripts/prepare-obs32-sdk.sh "$RUNNER_TEMP/obs-sdk"
 test "$(cat "$sdk/OBS_SDK_VERSION")" = "$OBS_VERSION"
fi
test -s "$sdk/lib/cmake/libobs/libobsConfig.cmake"
test -s "$sdk/lib/cmake/obs-frontend-api/obs-frontend-apiConfig.cmake"
export SOUND_OBS_SDK="$sdk"
export PKG_CONFIG_PATH="$sdk/lib/pkgconfig:$sdk/share/pkgconfig:${PKG_CONFIG_PATH:-}"
export LIBRARY_PATH="$sdk/lib:${LIBRARY_PATH:-}"
export LD_LIBRARY_PATH="$sdk/lib:${LD_LIBRARY_PATH:-}"
export CMAKE_PREFIX_PATH="$sdk:${CMAKE_PREFIX_PATH:-}"
export QT_QPA_PLATFORM=offscreen PYTHONDONTWRITEBYTECODE=1
test "$(realpath "$(pkg-config --variable=prefix libobs)")" = "$(realpath "$sdk")"
# A working tree may contain ignored local resources; prove they are not packaged.
canary=$(mktemp "$root/data/.source-preview-canary.XXXXXX")
trap 'rm -f -- "$canary"' EXIT
printf 'SYNTHETIC_NOT_PRIVATE\n' > "$canary"
# Dependency-free fixtures are internal CI builds, not a user install choice.
fixture=(-S "$root" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFETCH_OBS=OFF
    -DOBS_HEADER_PATH="$sdk/include/obs"
    -DOBS_PLUGIN_DESTINATION=bin/64bit -DOBS_DATA_DESTINATION=data)
cmake "${fixture[@]}" -B "$work/build" -DSOUND_EFFECTS=yamnet
cmake --build "$work/build" --parallel 2
stage="$work/stage"
test ! -e "$stage"
cmake --install "$work/build" --prefix "$stage"
install -m 644 LICENSE "$stage/LICENSE"
install -m 644 NOTICE.md "$stage/NOTICE.md"
test -s "$stage/bin/64bit/$MODULE.so"
# Explicit file allowlist: this archive never ships external runtimes/weights.
printf '%s\n' LICENSE NOTICE.md "bin/64bit/$MODULE.so" data/locale/en-US.ini data/manifest.json | LC_ALL=C sort > "$work/expected-files"
(cd "$stage"; find . -type f -printf '%P\n' | LC_ALL=C sort) > "$work/actual-files"
cmp "$work/expected-files" "$work/actual-files"
test -z "$(find "$stage" -type l -print -quit)"
ldd "$stage/bin/64bit/$MODULE.so" > "$work/ldd.txt"
! grep -Eq 'not found|libonnxruntime|libwhisper|libggml|libcuda|libmediapipe' "$work/ldd.txt"
grep -F "$sdk/lib/" "$work/ldd.txt"
cxx="${CXX:-c++}"
inc="$sdk/include/obs"
"$cxx" -std=gnu++17 -O2 -I"$inc" tests/verify-module-load.cpp -Wl,--no-as-needed -lobs-frontend-api $(pkg-config --libs libobs) -Wl,--as-needed -o "$work/registry"
count=0
xvfb-run -a timeout 30 "$work/registry" "$stage/bin/64bit/$MODULE.so" "$stage/data" yamnet
count=$((count+1))
bash tests/verify-quarantine.sh
count=$((count+1))
"$cxx" -std=c++17 -O2 -pthread -Isrc tests/verify-ring-buffer.cpp -o "$work/ring"
"$work/ring"
count=$((count+1))
"$cxx" -std=c++17 -O2 -Isrc tests/verify-rt-queues.cpp -o "$work/rt-queues"
"$work/rt-queues"
count=$((count+1))
"$cxx" -std=c++17 -O2 -pthread -Isrc tests/verify-nam-handoff.cpp -o "$work/nam-handoff"
timeout 15 "$work/nam-handoff"
count=$((count+1))
"$cxx" -std=c++17 -O2 -Isrc/framework tests/verify-gpu-admission.cpp -o "$work/gpu-admission"
timeout 10 "$work/gpu-admission"
count=$((count+1))
"$cxx" -std=c++17 -O2 -Isrc tests/verify-audio-pressure.cpp -o "$work/audio-pressure"
timeout 10 "$work/audio-pressure"
count=$((count+1))
"$cxx" -std=c++17 -O2 -pthread -Isrc tests/verify-stem-managed.cpp -o "$work/stem-managed"
timeout 15 "$work/stem-managed" "$work/stem-managed-fixtures"
count=$((count+1))
# Validate the Linux/glibc callback interposer against a separate DSO,
# without requiring any models or inference runtimes.
"${CC:-cc}" -std=gnu11 -O2 -fno-builtin -fPIC -shared -pthread tests/rt-probe-fixture.c -o "$work/rt-probe-fixture.so"
"$cxx" -std=gnu++17 -O2 -pthread -rdynamic -I"$inc" tests/verify-rt-probe.cpp $(pkg-config --libs libobs) -ldl -o "$work/rt-probe"
"$work/rt-probe" "$work/rt-probe-fixture.so"
count=$((count+1))
for test in ddsp-pipeline ddsp-recovery classifier-capture stem-recovery stem-live-pipeline rvc-recovery rvc-window wet-queue-blocks worker-reuse; do
    "$cxx" -std=c++17 -O2 -pthread -Isrc "tests/verify-$test.cpp" -o "$work/$test"
    "$work/$test"
    count=$((count+1))
done
"$cxx" -std=c++17 -O2 -Isrc tests/verify-stt-config.cpp -o "$work/stt-config"
"$work/stt-config"
count=$((count+1))
for test in stt-capture stt-wake rt-wake translation-worker; do
    "$cxx" -std=c++17 -O2 -pthread -Isrc "tests/verify-$test.cpp" -o "$work/$test"
    "$work/$test"
    count=$((count+1))
done
# Compile the non-eventfd compatibility path on Linux as well.
"$cxx" -std=c++17 -O2 -pthread -DSOUND_RT_WAKE_POLLING -Isrc tests/verify-rt-wake.cpp -o "$work/rt-wake-polling"
"$work/rt-wake-polling"
count=$((count+1))
"$cxx" -std=c++17 -O2 -pthread -Isrc tests/verify-matchering-rt.cpp -o "$work/matchering-rt"
"$work/matchering-rt"
count=$((count+1))
bash tests/verify-matchering-obs.sh
count=$((count+1))
"$cxx" -std=c++17 -O2 -Isrc tests/verify-demucs-rt.cpp -o "$work/demucs-rt"
"$work/demucs-rt"
count=$((count+1))
"$cxx" -std=c++17 -O2 -pthread -Isrc tests/verify-deepfilter-transport.cpp -o "$work/deepfilter-transport"
"$work/deepfilter-transport"
count=$((count+1))
python3 tests/verify-legacy-whisper-rt.py
count=$((count+1))
python3 tests/test_public_repo_urls.py
count=$((count+1))
# Test the optional Qt bridge separately; keep the distributed baseline Qt-free.
"$cxx" -std=c++17 -O2 -fPIC tests/verify-plugin-settings.cpp $(pkg-config --cflags --libs Qt6Widgets) -o "$work/settings-page"
"$work/settings-page"
count=$((count+1))
cmake "${fixture[@]}" -B "$work/settings-build" -DSOUND_EFFECTS=yamnet -DSOUND_SETTINGS_PAGE=ON
cmake --build "$work/settings-build" --parallel 2
cmake --install "$work/settings-build" --prefix "$work/settings-stage"
"$cxx" -std=gnu++17 -O2 -fPIC -I"$inc" tests/verify-settings-picker.cpp $(pkg-config --cflags --libs Qt6Core) $(pkg-config --libs libobs) -o "$work/settings-picker"
xvfb-run -a timeout 30 "$work/settings-picker" "$work/settings-stage/bin/64bit/$MODULE.so" "$work/settings-stage/data"
count=$((count+1))
"$cxx" -std=gnu++17 -O2 -fPIC -I"$inc" tests/verify-sound-settings-defaults.cpp $(pkg-config --cflags --libs Qt6Widgets) $(pkg-config --libs libobs) -o "$work/settings-defaults"
xvfb-run -a timeout 30 "$work/settings-defaults" "$work/settings-stage/bin/64bit/$MODULE.so" "$work/settings-stage/data"
count=$((count+1))
# Preferences must also apply without Qt; exercise the exact staged baseline.
"$cxx" -std=gnu++17 -O2 -I"$inc" tests/verify-model-picker-defaults.cpp $(pkg-config --libs libobs) -o "$work/model-picker-defaults"
xvfb-run -a timeout 30 "$work/model-picker-defaults" "$stage/bin/64bit/$MODULE.so" "$stage/data" "$work/model-picker-config"
count=$((count+1))
xvfb-run -a timeout 30 "$work/model-picker-defaults" "$stage/bin/64bit/$MODULE.so" "$stage/data" "$work/fresh-model-picker-config" --fresh
count=$((count+1))
# Exercise managed TTS recovery without shipping speech runtimes or models.
# The shared workflow installs FFmpeg development packages but does not
# explicitly install libcurl headers. Only provision them on hosted CI.
if ! pkg-config --exists libcurl; then
    if [[ "${GITHUB_ACTIONS:-}" == true && "${RUNNER_ENVIRONMENT:-}" == github-hosted ]]; then
        sudo apt-get install -y --no-install-recommends libcurl4-openssl-dev
    else
        echo "TTS recovery verification requires libcurl development headers." >&2
        exit 1
    fi
fi
# Offline model installer verification includes complete and incomplete sets.
"$cxx" -std=c++17 -O2 -pthread -Isrc tests/verify-model-install-local.cpp $(pkg-config --cflags --libs libcurl openssl) -o "$work/model-install-local"
"$work/model-install-local" "$work/model-install-fixtures"
count=$((count+1))
cmake "${fixture[@]}" -B "$work/tts-build" -DSOUND_EFFECTS=tts
cmake --build "$work/tts-build" --parallel 2
bash tests/verify-tts-managed-recovery.sh "$work/tts-build/$MODULE.so"
count=$((count+1))
(( count >= MINIMUM_TESTS ))
echo "Verified $count independent model-free test groups; no inference qualification implied."
if [[ -n "${GITHUB_STEP_SUMMARY:-}" ]]; then
    cat >> "$GITHUB_STEP_SUMMARY" <<'SUMMARY'
### Sound CI artifacts are not installers

- **Binary artifact (`-test`)**: YAMNet-only registration fixture with no inference runtime or model. Do not install it in OBS.
- **Source artifact (`-source`)**: Source archive, not a plugin installer.

For the standard Sound build, follow the [Linux build instructions](https://github.com/myrqyry/live-latent-lab.sound/blob/main/docs/expanded-build.md).
SUMMARY
fi
(cd "$stage"; while read -r file; do sha256sum "$file"; done < "$work/expected-files" > "$srcwork/PAYLOAD-SHA256SUMS"; sha256sum -c "$srcwork/PAYLOAD-SHA256SUMS"; tar -czf "$work/$ARCHIVE" -T "$work/expected-files")
(cd "$work"; sha256sum "$ARCHIVE" > SHA256SUMS; sha256sum -c SHA256SUMS)
git diff --quiet HEAD -- .
git archive --format=tar --prefix="$MODULE/" HEAD | gzip -n > "$srcwork/$MODULE-source.tar.gz"
(cd "$srcwork"; sha256sum "$MODULE-source.tar.gz" > SHA256SUMS; sha256sum -c SHA256SUMS)
