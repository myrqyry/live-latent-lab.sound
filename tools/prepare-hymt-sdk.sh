#!/usr/bin/env bash
# Prepare a private, in-process runtime without altering the original llama build.
set -euo pipefail
if [[ $# != 3 ]]; then
    echo "Usage: $0 LLAMA_SOURCE LLAMA_CUDA_BUILD OUTPUT_SDK" >&2;exit 2
fi
src=$(realpath "$1")
build=$(realpath "$2")
out=$(realpath -m "$3")
revision=f2cc7282ce0042641df55e0e563b75e824e2b647
[[ $(git -C "$src" rev-parse HEAD) == "$revision" && -z $(git -C "$src" status --porcelain --untracked-files=no) ]]
grep -Fx "CMAKE_HOME_DIRECTORY:INTERNAL=$src" "$build/CMakeCache.txt" >/dev/null
grep -Fx 'GGML_BACKEND_DL:BOOL=OFF' "$build/CMakeCache.txt" >/dev/null
grep -Fx 'GGML_CUDA:BOOL=ON' "$build/CMakeCache.txt" >/dev/null
[[ ! -e "$out" ]]
mkdir -p "$(dirname "$out")"
tmp=$(mktemp -d "$(dirname "$out")/.hymt-sdk.XXXXXX")
trap 'if [[ -d "$tmp" ]];then rm -r -- "$tmp";fi' EXIT
mkdir -p "$tmp"/{include,lib,licenses}
cp "$src/include/llama.h" "$tmp/include/"
cp "$src/ggml/include/"*.h "$tmp/include/"
cp "$src/LICENSE" "$tmp/licenses/LLAMA-LICENSE"
for n in llama ggml ggml-base ggml-cpu ggml-cuda;do
    cp -L "$build/bin/lib$n.so.0" "$tmp/lib/liblll-hymt-$n.so.0"
done
for file in "$tmp/lib/"*.so.0;do
    patchelf --set-soname "$(basename "$file")" "$file"
    patchelf --set-rpath '$ORIGIN' "$file"
    while IFS= read -r dep;do
        case "$dep" in libggml*.so.0|libllama.so.0)
            patchelf --replace-needed "$dep" "liblll-hymt-${dep#lib}" "$file";;
        esac
    done < <(patchelf --print-needed "$file")
    [[ "$(patchelf --print-soname "$file")" == "$(basename "$file")" ]]
    if patchelf --print-needed "$file" | grep -Eq '^lib(ggml|llama).*\.so';then
        echo "Unisolated dependency: $file" >&2;exit 1
    fi
done
printf '%s\n' "$revision" >"$tmp/LLAMA_REVISION"
(cd "$tmp";sha256sum lib/* include/* licenses/* LLAMA_REVISION > SHA256SUMS)
mv -T "$tmp" "$out"
echo "Prepared isolated SDK: $out"
