#!/usr/bin/env bash
# CPU package acceptance. Model assets are explicitly supplied, never staged.
set -euo pipefail
[[ $# == 3 || $# == 4 ]] || { echo "usage: $0 build crepe-model crepe|both [resonator-models]" >&2; exit 2; }
build="$(realpath "$1")"; model="$(realpath "$2")"; mode="$3"
root="$(cd "$(dirname "$0")/.." && pwd)"
stage="$(mktemp -d)"
trap 'rm -rf -- "$stage"' EXIT
cmake --install "$build" --prefix "$stage/package" >"$stage/install.log"
data="$stage/package/data"
module="$stage/package/bin/64bit/live-latent-lab-sound.so"
for entry in crepe-worker/sound-crepe-worker neural-resonator/sound-neural-resonator; do
    dir="$data/${entry%/*}"
    test -x "$data/$entry"
    test -s "$dir/libonnxruntime.so.1.17.1" || { echo "Missing packaged ORT: $entry"; exit 1; }
    for notice in LICENSE ThirdPartyNotices.txt Privacy.md; do
        test -s "$dir/ort-notices/$notice"
    done
    (cd "$dir" && sha256sum --check --status <<'HASHES'
a34d8c226994dd4af2b2250442fc236ebba97aefc7ec451c35a86216588d2f69  libonnxruntime.so.1.17.1
2f07c72751aed99790b8a4869cf2311df85a860b22ded05fa22803587a48922c  ort-notices/LICENSE
4f9e2bb7b4b407d710a68168615bbc6f70e3d7cc8ba9410fb6c65d92fa71accf  ort-notices/ThirdPartyNotices.txt
9a15f9fd9d4c7b6dfc35f237f461863f84f8f73cf6189e330818a674d3828871  ort-notices/Privacy.md
HASHES
    )
    env -u LD_LIBRARY_PATH ldd "$data/$entry" >"$stage/links"
    grep -F "libonnxruntime.so.1.17.1 => $dir/libonnxruntime.so.1.17.1 " "$stage/links"
    ! grep -q 'not found' "$stage/links"
done
if env -u LD_LIBRARY_PATH ldd "$module" | grep -E 'not found|libonnxruntime'; then exit 1; fi
if find "$stage/package" -type f -name '*.onnx' -print -quit | grep -q .; then exit 1; fi
inc="$(pkg-config --variable=includedir libobs)/obs"
c++ -std=gnu++17 -O2 -I"$root/src" -I"$inc" "$root/tests/verify-crepe-obs.cpp" $(pkg-config --libs libobs) -pthread -o "$stage/crepe"
c++ -std=gnu++17 -O2 -fPIC -shared -I"$root/src" -I"$inc" "$root/tests/sound-signal-client-module.cpp" $(pkg-config --libs libobs) -o "$stage/client.so"
mkdir -p "$stage/home" "$stage/config" "$stage/cache" "$stage/data"
export HOME="$stage/home" XDG_CONFIG_HOME="$stage/config" XDG_CACHE_HOME="$stage/cache" XDG_DATA_HOME="$stage/data"
unset LD_LIBRARY_PATH
for rate in 48000 44100; do
    xvfb-run -a timeout 30 "$stage/crepe" "$module" "$data" - "$model" "$rate" cpu "$stage/client.so"
done
if [[ "$mode" == both ]]; then
    c++ -std=gnu++17 -O2 -I"$inc" "$root/tests/verify-neural-resonator-obs.cpp" $(pkg-config --libs libobs) -pthread -o "$stage/resonator"
    xvfb-run -a timeout 50 "$stage/resonator" "$module" "$data" - "$(realpath "$4")" 48000 cpu
fi
echo "SOUND_STAGED_ORT_WORKERS mode=$mode pass=1"
