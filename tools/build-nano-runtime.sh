#!/usr/bin/env bash
# Build a private Python 3.11 CUDA inference pack, not a development venv.
set -euo pipefail
[[ $# == 3 ]] || { echo "usage: $0 pinned-chatterbox-source pinned-perth-source new-output" >&2; exit 2; }
root="$(cd "$(dirname "$0")/.." && pwd)"
chatterbox="$(realpath "$1")"; perth="$(realpath "$2")"; output="$(realpath -m "$3")"
[[ ! -e "$output" && ! -L "$output" ]]
[[ "$(uname -s)" == Linux && "$(uname -m)" == x86_64 ]]
cb_revision=5de7a54aa4e5e2baadb0182dde554908b48b85c2
perth_revision=ff1c8ac55a976971245cdd53c18d6131ca00d993
mkdir -p "$(dirname "$output")"
work="$(mktemp -d "$(dirname "$output")/nano-provision.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT
export UV_CACHE_DIR="$work/cache"
uv --no-config python install --install-dir "$work/interpreters" --no-bin 3.11.12
mkdir -p "$work/pack/source/"{chatterbox,perth}
mv "$work/interpreters/cpython-3.11.12-linux-x86_64-gnu" "$work/pack/python"
python="$work/pack/python/bin/python3.11"
# Build the two pinned source packages as actual wheels so package metadata
# is present. The runtime dependency lock deliberately excludes their
# web UI and development extras.
mkdir -p "$work/build-source/"{chatterbox,perth} "$work/wheels"
git -C "$chatterbox" archive "$cb_revision" src/chatterbox LICENSE README.md pyproject.toml | tar -x -C "$work/build-source/chatterbox"
git -C "$perth" archive "$perth_revision" src/perth LICENSE README.md pyproject.toml | tar -x -C "$work/build-source/perth"
for name in chatterbox perth; do
    uv --no-config build --wheel --python "$python" --out-dir "$work/wheels" "$work/build-source/$name"
    cp "$work/build-source/$name/LICENSE" "$work/pack/source/$name/LICENSE"
done
uv --no-config pip install --python "$python" --target "$work/pack/source/chatterbox/src" --no-deps "$work"/wheels/chatterbox_tts-*.whl
uv --no-config pip install --python "$python" --target "$work/pack/source/perth/src" --no-deps "$work"/wheels/resemble_perth-*.whl
rm -rf -- "$work/pack/source/perth/src/bin"
test -s "$work/pack/source/perth/src/perth/perth_net/pretrained/implicit/perth_net_250000.pth.tar"
uv --no-config pip install --python "$python" --target "$work/pack/python/lib/python3.11/site-packages" \
    --index-url https://pypi.org/simple --only-binary :all: --require-hashes --no-deps \
    -r "$root/tools/nano-runtime/requirements.lock"
rm -rf -- "$work/pack/python/lib/python3.11/site-packages/bin"
printf 'chatterbox=%s\nperth=%s\n' "$cb_revision" "$perth_revision" > "$work/pack/SOURCE-PINS"
cp "$root/tools/nano-runtime/requirements.lock" "$work/pack/requirements.lock"
HF_HUB_OFFLINE=1 TRANSFORMERS_OFFLINE=1 "$python" -I -B -c '
import sys
from pathlib import Path
p=Path(sys.argv[1]).resolve()
sys.path[:0]=[str(p/"source/chatterbox/src"),str(p/"source/perth/src")]
import torch, torchaudio, perth, chatterbox.tts_turbo
assert torch.__version__=="2.6.0+cu124" and torch.version.cuda=="12.4"
assert all(Path(m.__file__).resolve().is_relative_to(p) for m in (torch,torchaudio,perth,chatterbox.tts_turbo))
print("SOUND_NANO_RUNTIME_IMPORT_PASS=1")
' "$work/pack"
mv -T "$work/pack" "$output"
printf 'SOUND_NANO_RUNTIME_DIR=%s\n' "$output"
