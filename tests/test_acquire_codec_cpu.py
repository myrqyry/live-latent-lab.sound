import hashlib
import io
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from acquire_codec_cpu import MEMBERS, PREFIX, prepare

class CodecPackTest(unittest.TestCase):
    def test_pinned_inventory(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            archive = root / "fixture.tar.gz"
            with tarfile.open(archive, "w:gz") as tar:
                for source in list(MEMBERS) + ["../../unexpected", "model.gguf"]:
                    contents = source.encode()
                    member = tarfile.TarInfo(PREFIX + source)
                    member.size = len(contents)
                    tar.addfile(member, io.BytesIO(contents))
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            pack = root / "pack"
            with self.assertRaises(ValueError):
                prepare(archive, pack, "0"*64)
            self.assertFalse(pack.exists())
            prepare(archive, pack, digest)
            self.assertEqual({str(p.relative_to(pack)) for p in pack.rglob("*") if p.is_file()}, set(MEMBERS.values()))
            self.assertFalse((root / "unexpected").exists())
            prepare(archive, pack, digest)
            (pack / "LICENSE").write_text("changed")
            with self.assertRaises(ValueError):
                prepare(archive, pack, digest)
            self.assertEqual((pack / "LICENSE").read_text(), "changed")

if __name__ == "__main__":
    unittest.main()
