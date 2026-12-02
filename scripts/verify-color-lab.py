"""Reference vectors, HDR assets, explicit residual reconstruction and quality gates."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import texture_packing as tp
import color_lab as c


class ColorLab(unittest.TestCase):
    def test_transfer_reference_vectors(self):
        np.testing.assert_allclose(c.srgb_to_linear(np.array([0., .04045, .5, 1.])),
                                   [0., .0031308, .21404114, 1.], atol=2e-7)
        v = np.array([0., 100., 203., 1000., 10000.])
        p = c.nits_to_pq(v)
        np.testing.assert_allclose(p[1:], [.50807842, .58068888, .7518271, 1.], atol=2e-6)
        np.testing.assert_allclose(c.pq_to_nits(p), v, atol=1e-6)
        with self.assertRaises(ValueError):
            c.pq_to_nits(np.array([1.1]))
        rgb = np.array([[[2., -.125, .5]]], np.float32)
        np.testing.assert_allclose(c.to_nits709(rgb, "scrgb"), rgb * 80)
        np.testing.assert_allclose(c.to_nits709(rgb, "linear709", 203), rgb * 203)
        neutral = np.array([[[c.nits_to_pq(100.)]*3]],np.float32)
        np.testing.assert_allclose(c.to_nits709(neutral, "pq2020"), 100., atol=2e-4)

    def test_quality_exact_and_changed(self):
        a = np.ones((32, 32, 4), np.float32)
        a[..., :3] *= .5
        same = c.compare(a, a, "linear709", 203., 1000.)
        self.assertTrue(same["exact_numeric"])
        self.assertIsNone(same["psnr_db"])
        self.assertAlmostEqual(same["pq_luma_ssim"], 1.)
        b = a.copy(); b[8:24, 8:24, :3] += .125; b[0,0,3] = .5
        result = c.compare(a, b, "linear709", 203., 1000.)
        self.assertFalse(result["exact_numeric"])
        self.assertAlmostEqual(result["max_rgb_error_nits"], 25.375)
        self.assertAlmostEqual(result["max_alpha_error"], .5)
        self.assertLess(result["pq_luma_ssim"], 1.)
        self.assertGreater(result["psnr_db"], 30)
        with self.assertRaises(ValueError):
            c.compare(a, b[:16], "linear709", 203., 1000.)

    def test_cli_quality_gates_and_gradient_export(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)
            a=np.full((16,16,3), .5,np.float32)
            np.save(p/"a.npy",a)
            np.save(p/"b.npy",a+.125)
            command=[sys.executable,str(ROOT/"tools/color_lab.py"),"compare",str(p/"a.npy"),str(p/"b.npy"),"--space","linear709","--white-nits","203","--max-error-nits"]
            failed=subprocess.run(command+["20"],capture_output=True,text=True)
            self.assertEqual(failed.returncode,1,failed.stderr)
            self.assertFalse(json.loads(failed.stdout)["pass"])
            passed=subprocess.run(command+["30"],capture_output=True,text=True)
            self.assertEqual(passed.returncode,0,passed.stderr)
            self.assertTrue(json.loads(passed.stdout)["pass"])

    def test_diagnostics_separate_gamut_and_brightness(self):
        a = np.array([[[0.,0.,0.],[1.,1.,1.],[5.,5.,5.],[-.1,.1,.1]]], np.float32)
        info = c.diagnostics(a, "linear709", 203.)
        self.assertEqual(info["above_reference_white_pixels"], 1)
        self.assertEqual(info["negative_rgb_pixels"], 1)
        self.assertAlmostEqual(info["peak_luminance_nits"], 1015.)
        self.assertEqual(sum(info["histogram_counts"]), 4)
        heat = c.false_color(a, "linear709", 203.)
        self.assertEqual(heat.shape, (1,4,4))
        self.assertEqual(heat.dtype, np.uint8)
        np.testing.assert_array_equal(heat[0,3], [255,0,255,255])

    def test_residual_retains_native_texture_and_alpha(self):
        y,x = np.indices((12,16))
        a = np.zeros((12,16,4), np.float32)
        a[...,:3] = (.25+.25*((x+y)%2))[...,None]
        a[...,3] = .75
        low = np.full((3,4,3), .375, np.float32)
        unchanged = c.matched_residual(a, low, low)
        np.testing.assert_array_equal(unchanged, a)
        restored = c.matched_residual(a, low, low+.25)
        np.testing.assert_allclose(restored[...,:3], a[...,:3]+.25, atol=1e-7)
        np.testing.assert_array_equal(restored[...,3], a[...,3])
        self.assertEqual(float(restored[0,1,0]-restored[0,0,0]), .25)
        with self.assertRaises(ValueError):
            c.matched_residual(a, low, low[:2])
        limited = c.matched_residual(a, low, low+10, max_delta=.1)
        np.testing.assert_allclose(limited[...,:3], a[...,:3]+.1, atol=1e-7)

    def test_hdr_gradient_preserves_intensity_and_independent_alpha(self):
        stops=[{"position":0.,"rgb":[1.,0.,0.],"intensity":2.,"alpha":0.},
               {"position":1.,"rgb":[0.,0.,1.],"intensity":4.,"alpha":1.}]
        a=c.gradient(stops,(3,2))
        np.testing.assert_array_equal(a[0,0],[2.,0.,0.,0.])
        np.testing.assert_array_equal(a[0,1],[1.5,0.,1.5,.5])
        np.testing.assert_array_equal(a[0,2],[0.,0.,4.,1.])
        np.testing.assert_array_equal(a[0],a[1])
        with self.assertRaises(ValueError):
            c.gradient([stops[0],stops[0]],(3,2))

    def test_cubemap_axes_and_longitude_seam(self):
        h,w=128,256
        lon=((np.arange(w)+.5)/w*2-1)*np.pi
        lat=(.5-(np.arange(h)+.5)/h)*np.pi
        # Encode signed direction directly in linear float, not display RGB.
        a=np.stack(np.broadcast_arrays(np.cos(lat[:,None])*np.cos(lon),
                   np.sin(lat[:,None]),np.cos(lat[:,None])*np.sin(lon)),axis=-1).astype(np.float32)
        for name,axis in c.FACE_AXES.items():
            f=c.cubemap_face(a,name,17)
            np.testing.assert_allclose(f[8,8],axis,atol=3e-3)
            np.testing.assert_allclose(np.linalg.norm(f,axis=2),1.,atol=3e-3)
        with self.assertRaises(ValueError):
            c.cubemap_face(a,"bad",17)


class Exr(unittest.TestCase):
    def test_signed_rgba_roundtrip_and_pack(self):
        import OpenEXR
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"a.exr"
            a=np.array([[[2.,-.125,.5,0.],[16.,.25,-2.,1.]]],np.float32)
            tp.save(p,a)
            np.testing.assert_array_equal(tp.load(p),a)
            with self.assertRaises(FileExistsError):
                tp.save(p,a)
            packed=tp.pack([tp.Slot(p,k) for k in "RGBA"],precision="f32")
            np.testing.assert_array_equal(packed,a)
            with OpenEXR.File(str(p),header_only=True) as f:
                self.assertEqual(f.header()["compression"],OpenEXR.ZIP_COMPRESSION)
            with self.assertRaises(ValueError):
                tp.save(Path(d)/"int.exr",np.zeros((1,1,4),np.uint8))

    def test_reject_multipart_and_nonfinite(self):
        import OpenEXR
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"bad.exr"
            plane=np.ones((1,2),np.float32)
            h={"type":OpenEXR.scanlineimage}
            OpenEXR.File([OpenEXR.Part(dict(h,name="a"),{"Y":plane}),OpenEXR.Part(dict(h,name="b"),{"Y":plane})]).write(str(p))
            with self.assertRaises(ValueError):
                tp.load(p)
            with self.assertRaises(ValueError):
                tp.save(Path(d)/"nan.exr",np.full((1,2),np.nan,np.float32))

if __name__ == "__main__":
    unittest.main()
