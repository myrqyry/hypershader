import sys
import unittest
import tempfile
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from temporal_metrics import measure, estimate_translation, load_pairs
from PIL import Image


class TemporalMetrics(unittest.TestCase):
    def setUp(self):
        rng = np.random.default_rng(42)
        self.base = rng.uniform(.35, .65, (64, 80, 3))
        self.effect = rng.uniform(-.2, .2, (64, 80, 3))
        self.moves = [(0, 0), (0, 4), (0, 8)]
        self.before = np.stack([np.roll(self.base, m, axis=(0, 1)) for m in self.moves])

    def test_attached_effect_is_stable_and_follows(self):
        after = self.before + np.stack([np.roll(self.effect, m, axis=(0, 1)) for m in self.moves])
        result = measure(self.before, after, self.moves)
        self.assertLess(result["aligned_change_mae"], 1e-10)
        self.assertAlmostEqual(result["median_follow"], 1.0, places=2)

    def test_frozen_effect_is_not_stable_in_scene_space(self):
        result = measure(self.before, self.before + self.effect, self.moves)
        self.assertGreater(result["aligned_change_mae"], .08)
        self.assertAlmostEqual(result["median_follow"], 0.0, places=2)

    def test_constant_offset_and_flicker_are_different(self):
        result = measure(self.before, self.before + .1, self.moves)
        self.assertIsNone(result["median_follow"])
        self.assertLess(result["aligned_change_mae"], 1e-10)
        after = self.before + np.array([.1, -.1, .1])[:, None, None, None]
        self.assertAlmostEqual(measure(self.before, after, self.moves)["aligned_change_mae"], .2)

    def test_no_effect_and_unmeasurable_translation(self):
        result = measure(self.before, self.before, self.moves)
        self.assertEqual(result["effect_mae"], 0)
        self.assertIsNone(result["median_follow"])
        self.assertIsNone(estimate_translation(np.ones((64, 80)), np.ones((64, 80))))

    def test_estimated_translation_matches_known_shift(self):
        self.assertTrue(np.allclose(estimate_translation(self.base, np.roll(self.base, (3,-4), axis=(0,1))), (3,-4), atol=.15))

    def test_numbered_disk_pairs_require_exact_identity(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)
            image = Image.new("RGB", (8, 8), (100, 100, 100))
            for prefix in ("before", "after"):
                for index in (9, 10):
                    image.save(path / f"{prefix}_{index}.ppm")
            before, after = load_pairs(path)
            self.assertEqual(before.shape, (2, 8, 8, 3))
            np.testing.assert_equal(before, after)
            (path / "after_10.ppm").rename(path / "after_11.ppm")
            with self.assertRaises(ValueError):
                load_pairs(path)

    def test_invalid_inputs_are_not_silent_success(self):
        for frames, offsets in [(self.before[:2], self.moves), (self.before, [(0,0),(0,1000),(0,8)])]:
            with self.assertRaises(ValueError):
                measure(self.before, frames, offsets)
        with self.assertRaises(ValueError):
            measure(self.before, self.before * np.nan, self.moves)


if __name__ == "__main__":
    unittest.main()
