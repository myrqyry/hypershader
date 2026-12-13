#!/usr/bin/env python3
"""Exercise the standalone local editor under a disposable Qt display."""
import sys
from pathlib import Path
import tempfile
import unittest
import numpy as np
from PyQt6.QtCore import Qt, QPoint
from PyQt6.QtGui import QColor
from PyQt6.QtTest import QTest
from PyQt6.QtWidgets import QApplication
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
import diffusion_curves as dc
import diffusion_curve_editor as editor

class Editor(unittest.TestCase):
    def test_harmonic_preview_and_save(self):
        w=editor.Editor()
        w.show()
        try:
            w.solve_harmonic()
            self.assertIsNotNone(w.harmonic_task)
            for _ in range(600):
                if w.harmonic_task is None:break
                QTest.qWait(20)
            self.assertIsNone(w.harmonic_task)
            self.assertIsNotNone(w.harmonic_result)
            self.assertIn("residual",w.status.text())
            with tempfile.TemporaryDirectory() as tmp:
                path=Path(tmp)/"solved.png"
                w.save_harmonic(path)
                self.assertTrue(path.is_file())
                with self.assertRaises(FileExistsError):w.save_harmonic(path)
            w.solve_harmonic()
            w.set_color("left",0,QColor("#00ff00"))
            for _ in range(600):
                if w.harmonic_task is None:break
                QTest.qWait(20)
            self.assertIsNone(w.harmonic_result)
            self.assertFalse(w.save_solved.isEnabled())
        finally:
            w.dirty=False;w.close()
            QApplication.processEvents()

    def test_edit_save_export_and_reopen(self):
        w=editor.Editor()
        w.show()
        QTest.qWait(80)
        try:
            self.assertEqual(len(w.document["curves"]),1)
            before=w.canvas.preview.copy()
            w.set_color("left",0,QColor("#00ff00"))
            w.refresh_preview()
            self.assertNotEqual(w.canvas.preview.pixelColor(25,75),before.pixelColor(25,75))
            r=w.canvas.fit_rect()
            start=w.canvas.screen_point(w.document["curves"][0]["points"][1]).toPoint()
            dest=QPoint(int(r.x()+r.width()*.27),int(r.y()+r.height()*.23))
            QTest.mousePress(w.canvas,Qt.MouseButton.LeftButton,pos=start)
            QTest.mouseMove(w.canvas,dest)
            QTest.mouseRelease(w.canvas,Qt.MouseButton.LeftButton,pos=dest)
            point=w.document["curves"][0]["points"][1]
            self.assertAlmostEqual(point[0],.27,delta=.02)
            self.assertAlmostEqual(point[1],.23,delta=.02)
            w.add_curve()
            self.assertEqual(len(w.document["curves"]),2)
            w.delete_curve()
            self.assertEqual(len(w.document["curves"]),1)
            with tempfile.TemporaryDirectory() as tmp:
                path=Path(tmp)/"curves.json";effect=Path(tmp)/"curves.effect"
                w.save_document(path);w.export_effect(effect)
                gpu=Path(tmp)/"filter.harmonic.effect"
                w.export_gpu(gpu)
                import diffusion_gpu as dg
                self.assertEqual(gpu.read_text(),dg.effect(w.document,w.gpu_grid.value()))
                bundle=Path(tmp)/"texture-bundle"
                w.export_gpu_texture(bundle)
                shader,atlas=dg.texture_effect(w.document,w.gpu_grid.value())
                from PIL import Image
                self.assertEqual((bundle/"filter.harmonic.effect").read_text(),shader)
                np.testing.assert_array_equal(np.array(Image.open(bundle/"constraints.png")),atlas)
                with self.assertRaises(FileExistsError):w.export_gpu_texture(bundle)
                saved_shader=(bundle/"filter.harmonic.effect").read_bytes()
                w.set_color("left",0,QColor("#ff0080"))
                w.publish_atlas(bundle)
                self.assertEqual(saved_shader,(bundle/"filter.harmonic.effect").read_bytes())
                np.testing.assert_array_equal(np.array(Image.open(bundle/"constraints.png")),dg.texture_effect(w.document,w.gpu_grid.value())[1])
                w.open_document(path)



                original=dc.read_document(path)
                self.assertEqual(original,w.document)
                self.assertEqual(effect.read_text(),dc.effect(original))
                w.open_document(path)
                self.assertEqual(original,w.document)
                with self.assertRaises(FileExistsError):w.save_document(path)
        finally:
            w.close()
            QApplication.processEvents()

if __name__=="__main__":
    app=QApplication(sys.argv)
    unittest.main(argv=[sys.argv[0]])
