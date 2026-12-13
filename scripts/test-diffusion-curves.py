#!/usr/bin/env python3
"""Bounded, deterministic local vectorization and editable curve interchange."""
import copy
import importlib.util
import json
import pathlib
import tempfile
import unittest
import cv2
import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("diffusion_curves", ROOT / "tools/diffusion_curves.py")
dc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dc)

def split():
    a = np.zeros((96, 160, 3), np.uint8)
    a[:, :80] = (230, 40, 20)
    a[:, 80:] = (20, 80, 230)
    return a

def document():
    return {"version": 1, "aspect": 160/96, "curves": [
        {"points": [[.5, 0], [.5, 1/3], [.5, 2/3], [.5, 1]],
         "left": [[1, 0, 0], [1, 0, 0]], "right": [[0, 0, 1], [0, 0, 1]]}]}

class DiffusionCurves(unittest.TestCase):
    def test_vectorize_deterministic(self):
        first = dc.vectorize(split())
        self.assertEqual(first, dc.vectorize(split()))
        self.assertGreaterEqual(len(first["curves"]), 1)
        self.assertLessEqual(len(first["curves"]), dc.MAX_CURVES)
        self.assertAlmostEqual(first["aspect"], 160/96)
        painted = dc.render(first, 160, 96)
        self.assertGreater(painted[48, 25, 0], 190)
        self.assertGreater(painted[48, 135, 2], 190)
        self.assertLess(painted[48, 25, 2], 65)
    def test_sides_and_edit(self):
        doc = document()
        a = dc.render(doc, 160, 96)
        self.assertGreater(a[48, 25, 0], 245)
        self.assertGreater(a[48, 135, 2], 245)
        doc["curves"][0]["left"] = [[0, 1, 0], [0, 1, 0]]
        b = dc.render(doc, 160, 96)
        self.assertGreater(b[48, 25, 1], 245)
        self.assertTrue(np.array_equal(a[:, 100:], b[:, 100:]))
    def test_validation_and_no_overwrite(self):
        for field, value in [("aspect", float("nan")), ("aspect", 0), ("version", 2), ("curves", []), ("curves", document()["curves"]*33)]:
            doc = document(); doc[field] = value
            with self.assertRaises(ValueError): dc.validate(doc)
        doc = document(); doc["curves"][0]["points"][0] = [float("inf"), 0]
        with self.assertRaises(ValueError): dc.validate(doc)
        doc = document(); doc["curves"][0]["points"] = [[.5, .5]]*4
        with self.assertRaises(ValueError): dc.validate(doc)
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "art.effect"
            dc.write_new(path, dc.effect(document()).encode())
            original = path.read_bytes()
            with self.assertRaises(FileExistsError): dc.write_new(path, b"no")
            self.assertEqual(path.read_bytes(), original)
    def test_empty_image_rejected(self):
        with self.assertRaisesRegex(ValueError, "no.*curve"):
            dc.vectorize(np.full((64,64,3), 128, np.uint8))
    def test_aspect_fit(self):
        doc = document(); doc["aspect"] = 1
        wide = dc.render(doc, 160, 96)
        tall = dc.render(doc, 96, 160)
        self.assertTrue(np.all(wide[:, :32] == 0))
        self.assertTrue(np.all(wide[:, 128:] == 0))
        self.assertGreater(wide[10, 40, 0], 245)
        self.assertTrue(np.all(tall[:32] == 0))
        self.assertTrue(np.all(tall[128:] == 0))
        self.assertGreater(tall[40, 10, 0], 245)
    def test_read_image_and_budget(self):
        from PIL import Image
        with tempfile.TemporaryDirectory() as tmp:
            p=pathlib.Path(tmp)/"input.png"
            Image.fromarray(split()).save(p)
            self.assertTrue(np.array_equal(dc.read_image(p),split()))
            Image.new("RGBA",(16,16),(255,0,0,127)).save(p)
            with self.assertRaisesRegex(ValueError,"transparent"):dc.read_image(p)
        doc=document();doc["aspect"]=10**1000
        with self.assertRaises(ValueError):dc.validate(doc)
        doc=document();doc["curves"]*=32
        with self.assertRaisesRegex(ValueError,"work budget"):dc.render(doc,2048,2048)
    def test_roundtrip(self):
        doc = dc.validate(json.loads(json.dumps(document())))
        self.assertEqual(doc, document())
        shader = dc.effect(doc)
        self.assertEqual(shader, dc.effect(doc))
        self.assertIn("technique Draw", shader)
        self.assertIn("uniform float boundary_softness", shader)
        with self.assertRaises(ValueError): dc.render(doc, 8192, 8192)

if __name__ == "__main__":
    unittest.main()
