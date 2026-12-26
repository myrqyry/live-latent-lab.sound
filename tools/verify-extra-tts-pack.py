#!/usr/bin/env python3
"""Verify the complete local-only pack inventory before CMake accepts it."""
import hashlib,json,pathlib,sys
root=pathlib.Path(sys.argv[1]).resolve(strict=True)
manifest=root/'PACK-SHA256.json'
expected=json.loads(manifest.read_text())
if not isinstance(expected,dict) or not expected:raise SystemExit('Empty pack manifest')
actual={}
for p in sorted(root.rglob('*')):
    if p.is_symlink():raise SystemExit('Extra TTS pack must not contain symlinks')
    if p.is_file() and p!=manifest:
        actual[str(p.relative_to(root))]=hashlib.file_digest(p.open('rb'),'sha256').hexdigest()
if actual!=expected:raise SystemExit('Extra TTS pack content/hash mismatch')
print(f'EXTRA_TTS_PACK_PASS files={len(actual)}')
