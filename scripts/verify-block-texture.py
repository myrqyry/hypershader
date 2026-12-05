"""Independent decoder checks for the native-compatible offline exporter."""
import sys
import tempfile
import unittest
from pathlib import Path
import numpy as np
from PIL import Image
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from block_texture import encode

class BlockTextureTests(unittest.TestCase):
    def test_bc3_preserves_orientation_and_partial_alpha(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pixels = np.zeros((8, 8, 4), dtype=np.uint8)
            pixels[:4] = (255, 0, 0, 64)
            pixels[4:] = (0, 255, 0, 192)
            source, out = root / "in.png", root / "out.bc3.dds"
            Image.fromarray(pixels).save(source)
            before = source.read_bytes()
            report = encode(source, out, "BC3")
            with Image.open(out) as image:
                decoded = np.asarray(image.convert("RGBA"))
            np.testing.assert_array_equal(decoded, pixels)
            self.assertEqual(report["payload_bytes"], 64)
            self.assertEqual(report["alpha_max_error"], 0)
            self.assertEqual(source.read_bytes(), before)
            with self.assertRaises(FileExistsError):
                encode(source, out, "BC3")

    def test_nested_destination_and_no_clobber(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source, out = root / "in.png", root / "new" / "nested" / "out.bc1.dds"
            Image.new("RGB", (4, 4), (0, 255, 0)).save(source)
            self.assertEqual(encode(source, out, "BC1")["payload_bytes"], 8)
            before = out.read_bytes()
            with self.assertRaises(FileExistsError):
                encode(source, out, "BC1")
            self.assertEqual(out.read_bytes(), before)

    def test_grayscale_is_opaque_not_a_grayscale_alpha_mask(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source, out = root / "gray.png", root / "out.bc1.dds"
            Image.new("L", (4, 4), 128).save(source)
            encode(source, out, "BC1")
            self.assertEqual(Image.open(out).convert("RGBA").getpixel((1, 1))[3], 255)

    def test_bc1_opaque_and_rejects_alpha_hdr_and_odd_size(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source, out = root / "in.png", root / "out.bc1.dds"
            Image.new("RGB", (8, 4), (0, 255, 0)).save(source)
            self.assertEqual(encode(source, out, "BC1")["payload_bytes"], 16)
            self.assertEqual(Image.open(out).convert("RGBA").getpixel((1, 1)), (0, 255, 0, 255))
            for size, mode, color in [((8, 4), "RGBA", (255, 0, 0, 64)), ((5, 4), "RGB", (0, 0, 0))]:
                Image.new(mode, size, color).save(source)
                with self.assertRaises(ValueError):
                    encode(source, root / "rejected.bc1.dds", "BC1")
                self.assertFalse((root / "rejected.bc1.dds").exists())
            np.save(root / "hdr.npy", np.ones((4, 4, 3), dtype=np.float32)*2)
            with self.assertRaises(ValueError):
                encode(root / "hdr.npy", root / "rejected.bc3.dds", "BC3")
            self.assertFalse((root / "rejected.bc3.dds").exists())

if __name__ == "__main__":
    unittest.main()
