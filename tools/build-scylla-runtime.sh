#!/usr/bin/env bash
set -euo pipefail
[[ $# == 5 ]] || { echo "usage: $0 v2|v4 pinned-source native-library reader-pack new-output" >&2; exit 2; }
root="$(cd "$(dirname "$0")/.." && pwd)"
gen="$1"; source="$(realpath "$2")"; library="$(realpath "$3")"; reader="$(realpath "$4")"; output="$(realpath -m "$5")"
case "$gen" in
 v2) revision=a32552b28021a60eeb9ebab10f644b08e5cea0a5; digest=ca9f72762cbbb285202fdbf8b61b9cf4d2f37edacd25a811b887c1fb579bc3c7;;
 v4) revision=2753ac1eb72fd4623915da4d8d12fcc6bfca7058; digest=8ece4e96f067a5a45a2cf3f4dedbee927bf5a41d13f64a0a703d9cbce9648513;;
 *) exit 2;;
esac
[[ ! -e "$output" && ! -L "$output" ]]
printf '%s  %s\n' "$digest" "$library" | sha256sum -c -
mkdir -p "$(dirname "$output")"
work="$(mktemp -d "$(dirname "$output")/scylla-provision.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work/pack/"{source,native,site}
# Export only the tracked Python package and upstream license texts.
git -C "$source" archive "$revision" scyllasband LICENSE libscyllasband/third_party/litert/LICENSE libscyllasband/third_party/onnxruntime/LICENSE | tar -x -C "$work/pack/source"
if find "$work/pack/source" -type f \( -name '*.tflite' -o -name '*.onnx' -o -name '*.safetensors' \) -print -quit | grep -q .; then exit 1; fi
cp "$library" "$work/pack/native/libscyllasband.so"
cp "$root/tools/scylla-runtime/$gen.lock" "$work/pack/requirements.lock"
printf '%s\n' "$revision" > "$work/pack/SOURCE-REVISION"
UV_CACHE_DIR="$work/cache" uv --no-config pip install --python "$reader/python/bin/python3.12" --target "$work/pack/site" --index-url https://pypi.org/simple --only-binary :all: --require-hashes --no-deps -r "$work/pack/requirements.lock"
rm -rf -- "$work/pack/site/bin"
"$reader/python/bin/python3.12" -I -B -c 'import sys; from pathlib import Path; p=Path(sys.argv[1]);sys.path[:0]=[str(p/"site"),str(p/"source")];import numpy,ai_edge_litert.interpreter,scyllasband.voice_studio; assert Path(numpy.__file__).is_relative_to(p); print(numpy.__version__)' "$work/pack"
mv -T "$work/pack" "$output"
