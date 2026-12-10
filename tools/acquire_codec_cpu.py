"""Extract only the qualified codec.cpp CPU speech runtime, not models or tools."""
import argparse
import hashlib
from pathlib import Path
import shutil
import tarfile
import tempfile

ARCHIVE_SHA = "c633855f06400c396fde0b1550d326209efa79355b5423342f61c99c82140232"
PREFIX = "codec-v0.1.0-bin-linux-x64-cpu/"
MEMBERS = {
    "bin/tts-server": "bin/tts-server",
    "lib/libttsbackbone.so": "lib/libttsbackbone.so",
    "lib/libcodec.so": "lib/libcodec.so",
    "lib/libggml.so.0.26.0": "lib/libggml.so.0",
    "lib/libggml-base.so.0.26.0": "lib/libggml-base.so.0",
    "lib/libggml-cpu.so.0.26.0": "lib/libggml-cpu.so.0",
    "LICENSE": "LICENSE",
}

def prepare(archive, output, digest=ARCHIVE_SHA):
    archive, output = Path(archive), Path(output)
    with archive.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != digest:
            raise ValueError("Unqualified codec archive")
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        candidate = Path(tmp) / "pack"
        candidate.mkdir()
        with tarfile.open(archive, "r:gz") as tar:
            for source, dest in MEMBERS.items():
                matches = [m for m in tar.getmembers() if m.name == PREFIX + source]
                if len(matches) != 1 or not matches[0].isreg() or not 0 < matches[0].size <= 32*1024*1024:
                    raise ValueError("Unexpected codec archive member: " + source)
                path = candidate / dest
                path.parent.mkdir(exist_ok=True)
                with tar.extractfile(matches[0]) as src, path.open("xb") as dst:
                    shutil.copyfileobj(src, dst)
                path.chmod(0o755 if dest.startswith("bin/") else 0o644)
        if output.exists() or output.is_symlink():
            if output.is_symlink() or not output.is_dir():
                raise ValueError("Invalid existing codec pack")
            actual = {str(p.relative_to(output)) for p in output.rglob("*") if not p.is_dir() or p.is_symlink()}
            if actual != set(MEMBERS.values()):
                raise ValueError("Unexpected codec pack inventory")
            for dest in actual:
                p = output / dest
                if p.is_symlink() or p.read_bytes() != (candidate / dest).read_bytes():
                    raise ValueError("Changed codec pack member")
        else:
            candidate.rename(output)

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    prepare(args.archive, args.output)
