#!/usr/bin/env python3
import hashlib
import pathlib
import subprocess
import sys
import tempfile
import unittest

IMPORTER = pathlib.Path(__file__).with_name("import-ravu-local.py")
class LocalImport(unittest.TestCase):
    def test_reject_unknown_and_preserve_destination(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            source = root / "wrong.hook"
            source.write_text("not the pinned shader")
            dest = root / "out"
            result = subprocess.run([sys.executable, str(IMPORTER), str(source), str(dest)],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("unsupported source digest", result.stderr)
            self.assertFalse(dest.exists())
    def test_pinned_source(self):
        if len(SOURCE) == 0:
            self.skipTest("local upstream reference not supplied")
        with tempfile.TemporaryDirectory() as directory:
            dest = pathlib.Path(directory) / "ravu"
            args = [sys.executable, str(IMPORTER), SOURCE, str(dest)]
            subprocess.run(args, check=True)
            self.assertEqual((dest/"weights.rgba16f").stat().st_size, 45*2592*8)
            self.assertEqual((dest/"antiring.rgba16f").stat().st_size, 18*2592*8)
            self.assertIn("GNU Lesser General Public License", (dest/"ravu.effect").read_text())
            self.assertEqual((dest/"original.hook").read_bytes(), pathlib.Path(SOURCE).read_bytes())
            before = hashlib.sha256((dest/"ravu.effect").read_bytes()).digest()
            self.assertNotEqual(subprocess.run(args,capture_output=True).returncode,0)
            self.assertEqual(before,hashlib.sha256((dest/"ravu.effect").read_bytes()).digest())
SOURCE = sys.argv.pop(1) if len(sys.argv)>1 else ""
if __name__ == "__main__":
    unittest.main()
