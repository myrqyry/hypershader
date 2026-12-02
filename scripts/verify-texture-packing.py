import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import texture_packing as tp


class Packing(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.rgba = np.array([[[10, 40, 80, 0], [20, 50, 90, 255]],
                              [[30, 60, 100, 255], [40, 70, 110, 255]]], np.uint8)
        Image.fromarray(self.rgba).save(self.root / "in.png")

    def test_repack_preserves_hidden_rgb_and_independent_inversion(self):
        p = self.root / "in.png"
        out = tp.pack([tp.Slot(p, "B"), tp.Slot(p, "G", True), tp.Slot(p, "R"), tp.Slot(p, "A")])
        expected = self.rgba[..., [2, 1, 0, 3]].copy()
        expected[..., 1] = 255 - expected[..., 1]
        np.testing.assert_array_equal(out, expected)

    def test_missing_defaults_rectangular_resize_and_constant(self):
        out = tp.pack([tp.Slot(self.root / "in.png", "G"), tp.Slot(), tp.Slot(value=.25), tp.Slot()], size=(6, 3))
        self.assertEqual(out.shape, (3, 6, 4))
        np.testing.assert_array_equal(out[..., 1], 0)
        np.testing.assert_array_equal(out[..., 2], 64)
        np.testing.assert_array_equal(out[..., 3], 255)

    def test_16bit_grayscale_no_eight_bit_truncation(self):
        original = np.array([[0, 32768, 65535, 17]], np.uint16)
        Image.fromarray(original).save(self.root / "height.png")
        out = tp.pack([tp.Slot(self.root / "height.png", "G"), tp.Slot(), tp.Slot(), tp.Slot()], precision="u16")
        np.testing.assert_array_equal(out[..., 0], original)
        tp.save(self.root / "packed.npy", out)
        np.testing.assert_array_equal(tp.load(self.root / "packed.npy"), out)

    def test_float_preserves_signed_sdf_and_inversion(self):
        a = np.array([[-2.0, .125, 3.5]], np.float32)
        np.save(self.root / "sdf.npy", a)
        out = tp.pack([tp.Slot(self.root / "sdf.npy"), tp.Slot(self.root / "sdf.npy", invert=True), tp.Slot(), tp.Slot()], precision="f32")
        np.testing.assert_array_equal(out[..., 0], a)
        np.testing.assert_array_equal(out[..., 1], 1-a)
        with self.assertRaises(ValueError):
            tp.pack([tp.Slot(self.root / "sdf.npy"), tp.Slot(), tp.Slot(), tp.Slot()])

    def test_uniform_detection_and_unpack_exact(self):
        data = tp.pack([tp.Slot(self.root / "in.png", "R"), tp.Slot(value=.5), tp.Slot(), tp.Slot()])
        self.assertEqual(tp.inspect(data)["uniform"], {"R": False, "G": True, "B": True, "A": True})
        paths = tp.unpack(data, self.root / "split", channels="RG")
        self.assertEqual(len(paths), 2)
        np.testing.assert_array_equal(np.asarray(Image.open(paths[0])), self.rgba[..., 0])
        with self.assertRaises(FileExistsError):
            tp.unpack(data, self.root / "split", channels="RG")

    def test_material_preset_conversion_on_real_atlas(self):
        p = ROOT / "data/materials/classic_red_brick/orm.png"
        original = tp.load(p)
        hdrp = tp.convert_preset(original, "ORM", "Unity-HDRP")
        np.testing.assert_array_equal(hdrp[..., 0], original[..., 2])
        np.testing.assert_array_equal(hdrp[..., 1], original[..., 0])
        np.testing.assert_array_equal(hdrp[..., 2], 255)
        np.testing.assert_array_equal(hdrp[..., 3], 255 - original[..., 1])
        restored = tp.convert_preset(hdrp, "Unity-HDRP", "ORM")
        np.testing.assert_array_equal(restored[..., :3], original[..., :3])
        with self.assertRaises(ValueError):
            tp.convert_preset(original, "Unity-HDRP", "ORM")

    def test_full_range_uint16_conversion_and_virtual_alpha(self):
        raw = np.arange(65536, dtype=np.uint16).reshape(256, 256)
        a = np.stack((raw, raw, raw), axis=-1)
        result = tp.convert_preset(a, "ORM", "MRA")
        np.testing.assert_array_equal(result[..., :3], a)
        np.testing.assert_array_equal(result[..., 3], 65535)
        self.assertEqual(tp.inspect(a)["range"]["A"], [65535, 65535])

    def test_invalid_input_and_size(self):
        p = self.root / "in.png"
        for slots, size in [([tp.Slot(p)], None), ([tp.Slot(p, "Q")]*4, None), ([tp.Slot(p)]*4, (0, 2)), ([tp.Slot()]*4, None)]:
            with self.assertRaises(ValueError):
                tp.pack(slots, size=size)
        np.save(self.root / "bad.npy", np.array([[np.nan]], np.float32))
        with self.assertRaises(ValueError):
            tp.pack([tp.Slot(self.root / "bad.npy")]*4, precision="f32")

    def test_atomic_no_overwrite_and_format(self):
        p = self.root / "out.png"
        p.write_bytes(b"original")
        with self.assertRaises(FileExistsError):
            tp.save(p, self.rgba)
        self.assertEqual(p.read_bytes(), b"original")
        with self.assertRaises(ValueError):
            tp.save(self.root / "16.png", self.rgba.astype(np.uint16))

    def test_cli_job_relative_paths_and_exact_png(self):
        job = {"slots": {"R": {"path":"in.png","channel":"B"}, "G":{"value":.5}, "B":{"value":0}, "A":{"path":"in.png","channel":"A"}}, "output":"result.png"}
        (self.root / "job.json").write_text(json.dumps(job))
        cmd = [sys.executable, str(ROOT / "tools/texture_packing.py"), "pack", str(self.root / "job.json")]
        result = subprocess.run(cmd, cwd="/tmp", capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)["status"], "ok")
        a = np.asarray(Image.open(self.root / "result.png"))
        np.testing.assert_array_equal(a[...,0], self.rgba[...,2])
        np.testing.assert_array_equal(a[...,3], self.rgba[...,3])
        result = subprocess.run(cmd, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(json.loads(result.stdout)["error"], "output_exists")


if __name__ == "__main__":
    unittest.main()
