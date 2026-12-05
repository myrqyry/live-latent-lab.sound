#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
: "${SOUND_RVC_HEADER_ROOT:?Pinned audio.cpp include root}"
: "${SOUND_RVC_LIBRARY:?Native audio.cpp RVC C ABI library}"
: "${SOUND_RVC_MODEL:?Pinned RVC F16 GGUF}"
: "${SOUND_RVC_FIXTURE:?Synthetic or authorized speech mono 16k PCM16 WAV}"
: "${SOUND_RVC_STAGE:?Staged Sound module with RVC selected}"
work="$(mktemp -d /tmp/sound-rvc-native-verify.XXXXXX)"
trap 'rm -rf "$work"' EXIT
ulimit -c 0
cxx="${CXX:-c++}"
"$cxx" -std=c++17 -O2 -I"$root/src" -I"$SOUND_RVC_HEADER_ROOT" "$root/tools/rvc-native-worker.cpp" -ldl -lcrypto -o "$work/worker"
"$cxx" -std=c++17 -O2 -I"$root/src" "$root/tests/verify-rvc-window.cpp" -o "$work/window"
"$work/window"
"$cxx" -std=c++17 -O2 -pthread -I"$root/src" "$root/tests/verify-rvc-recovery.cpp" -o "$work/recovery"
"$work/recovery"
timeout 100 python3 "$root/tests/verify-rvc-private.py" "$work/worker" "$SOUND_RVC_LIBRARY" "$SOUND_RVC_MODEL" "$SOUND_RVC_FIXTURE"
inc="$(pkg-config --variable=includedir libobs)/obs"
probe_flags=()
if [[ "${SOUND_RT_PROBE:-0}" == 1 ]]; then probe_flags=(-DSOUND_RT_PROBE -rdynamic -ldl);fi
"$cxx" -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-rvc-native-obs.cpp" $(pkg-config --libs libobs) "${probe_flags[@]}" -o "$work/obs"
for rate in 48000 44100;do
 ffmpeg -nostdin -v error -i "$SOUND_RVC_FIXTURE" -ar "$rate" -ac 1 -f f32le "$work/$rate.raw"
 SOUND_RVC_RATE="$rate" QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 65 "$work/obs" "$SOUND_RVC_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_RVC_STAGE/data" "$work/worker" "$SOUND_RVC_LIBRARY" "$SOUND_RVC_MODEL" "$work/$rate.raw" >"$work/$rate.log" 2>&1 || { tail -45 "$work/$rate.log";exit 1; }
 grep -F 'pass=1' "$work/$rate.log"
 # Same configured helper path repaired without a settings revision.
 SOUND_EXPLICIT_RECOVERY_TEST=1 SOUND_RVC_RATE="$rate" QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 90 "$work/obs" "$SOUND_RVC_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_RVC_STAGE/data" "$work/worker" "$SOUND_RVC_LIBRARY" "$SOUND_RVC_MODEL" "$work/$rate.raw" >"$work/explicit-$rate.log" 2>&1 || { tail -45 "$work/explicit-$rate.log";exit 1; }
 grep '^EXPLICIT_RECOVERY available=1 stale=1 accepted=1 duplicate=1' "$work/explicit-$rate.log"
 grep 'RVC_EXPLICIT_RECOVERY.*automatic_retries=0.*pass=1' "$work/explicit-$rate.log"
done
# Exercise the real filter's exit classification with isolated helpers.
# These do not allocate GPU memory or pretend to be real CUDA inference.
for pair in '20 gpu_headroom' '21 cuda_runtime' '1 worker_exit' '23 inference' 'missing spawn_failed'; do
 read -r exit_code expected <<< "$pair"
 helper="$work/fault-helper-$exit_code"
 if [[ "$exit_code" != missing ]]; then printf '#!/bin/sh\nexit %s\n' "$exit_code" >"$helper"; chmod +x "$helper"; fi
 SOUND_RVC_EXPECT_FAULT="$expected" QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 20 "$work/obs" "$SOUND_RVC_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_RVC_STAGE/data" "$helper" "$SOUND_RVC_LIBRARY" "$SOUND_RVC_MODEL" "$work/48000.raw" >"$work/fault-$expected.log" 2>&1 || { tail -45 "$work/fault-$expected.log";exit 1; }
 grep "RVC_FAULT expected=$expected actual=$expected dry=1 pass=1" "$work/fault-$expected.log"
done
# Protocol-only helper: force wet starvation without GPU or model changes.
SOUND_RVC_FIXTURE_STALL=1 SOUND_RVC_EXPECT_PIPELINE_FAULT=wet_underruns QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 20 "$work/obs" "$SOUND_RVC_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_RVC_STAGE/data" "$root/tests/rvc-protocol-fixture.py" "$SOUND_RVC_LIBRARY" "$SOUND_RVC_MODEL" "$work/48000.raw" >"$work/underrun.log" 2>&1 || { tail -45 "$work/underrun.log";exit 1; }
grep 'RVC_PIPELINE_FAULT counter=wet_underruns.*pass=1' "$work/underrun.log"
# Exercise a real timestamp discontinuity via libobs, first with a fast
# protocol fixture and then with the qualified actual CUDA worker.
for helper in "$root/tests/rvc-protocol-fixture.py" "$work/worker"; do
 SOUND_RVC_TIMESTAMP_GAP=1 QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 55 "$work/obs" "$SOUND_RVC_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_RVC_STAGE/data" "$helper" "$SOUND_RVC_LIBRARY" "$SOUND_RVC_MODEL" "$work/48000.raw" >"$work/gap.log" 2>&1 || { tail -45 "$work/gap.log";exit 1; }
 grep 'RVC_TIMESTAMP_GAP.*pass=1' "$work/gap.log"
done
# Isolated lock, never the live session's admission inode.
mkdir -m 700 "$work/admission"
(
 flock -x 9
 touch "$work/admission/held"
 sleep 3
) 9>"$work/admission/lll-gpu-init-v1.lock" &
holder=$!
for i in {1..100}; do [[ -e "$work/admission/held" ]] && break; sleep .01; done
chmod 600 "$work/admission/lll-gpu-init-v1.lock"
LLL_GPU_INIT_LOCK_DIR="$work/admission" SOUND_RVC_EXPECT_ADMISSION=1 QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 15 "$work/obs" "$SOUND_RVC_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_RVC_STAGE/data" "$root/tests/rvc-protocol-fixture.py" "$SOUND_RVC_LIBRARY" "$SOUND_RVC_MODEL" "$work/48000.raw" >"$work/admission.log" 2>&1 || { wait "$holder"; tail -45 "$work/admission.log";exit 1; }
wait "$holder"
grep 'RVC_ADMISSION waited=1 ready=1 pass=1' "$work/admission.log"
# Run serially: the helper has exclusive CUDA residency.
for mode in HOT_RELOAD CRASH_RECOVER IDLE_RECOVER; do
 env SOUND_RVC_RATE=48000 "SOUND_RVC_$mode"=1 QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 100 "$work/obs" "$SOUND_RVC_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_RVC_STAGE/data" "$work/worker" "$SOUND_RVC_LIBRARY" "$SOUND_RVC_MODEL" "$work/48000.raw" >"$work/$mode.log" 2>&1 || { tail -45 "$work/$mode.log";exit 1; }
 grep "RVC_$mode.*pass=1" "$work/$mode.log"
 grep '^RT_CALLBACK ' "$work/$mode.log" || true
done
SOUND_RVC_LEGACY=1 SOUND_RVC_MISSING=1 QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 25 "$work/obs" "$SOUND_RVC_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_RVC_STAGE/data" "$work/worker" "$SOUND_RVC_LIBRARY" "$SOUND_RVC_MODEL" "$work/48000.raw" >"$work/legacy.log" 2>&1 || { tail -45 "$work/legacy.log";exit 1; }
grep 'RVC_OBS.*status=error.*hops=0.*pass=1' "$work/legacy.log"
echo SOUND_RVC_NATIVE_FILTER_PASS=1
