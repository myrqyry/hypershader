"""Exercise real Qt controls, background jobs and exported PNGs."""
import sys
import tempfile
import time
from pathlib import Path

import numpy as np
from PIL import Image
from PyQt6.QtWidgets import QApplication, QFileDialog
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from texture_workbench import Workbench

app = QApplication([])
w = Workbench()
w.show()
app.processEvents()
w.scan()
assert w.task is None and w.status.text() == "Select an input texture first"
assert not w.progress.isVisible()
w.precision.setCurrentText("u16")
with patch.object(QFileDialog,"getSaveFileName",return_value=("", "")) as dialog:
    w.browse(w.output,True)
    assert dialog.call_args.args[-1]=="NumPy (*.npy)"
w.precision.setCurrentText("u8")


def wait():
    deadline = time.monotonic() + 15
    while w.task is not None and time.monotonic() < deadline:
        app.processEvents()
        time.sleep(.01)
    assert w.task is None, "worker failed to finish"
    assert w.tabs.isEnabled()
    assert not w.progress.isVisible()

with tempfile.TemporaryDirectory() as tmp:
    p = Path(tmp)
    a = np.array([[[12, 25, 37, 0], [46, 58, 69, 255]]], np.uint8)
    Image.fromarray(a).save(p / "input.png")
    w.rows[0][1].setText(str(p / "input.png"))
    w.rows[0][2].setCurrentText("B")
    w.rows[1][1].setText(str(p / "input.png"))
    w.rows[1][2].setCurrentText("R")
    w.rows[1][3].setChecked(True)
    w.preview()
    assert w.progress.isVisible()
    wait()
    assert w.picture.pixmap() is not None, w.status.text()
    w.view.setCurrentText("G")
    pix = w.picture.pixmap().toImage().pixelColor(0, 0)
    assert pix.red() == 243 and pix.green() == 243
    w.precision.setCurrentText("u16")
    w.output.setText(str(p / "invalid.png"))
    w.export()
    assert w.task is None and not (p / "invalid.png").exists()
    w.precision.setCurrentText("u8")
    w.output.setText(str(p / "packed.png"))
    w.export()
    wait()
    assert (p / "packed.png").exists(), w.status.text()
    actual = np.asarray(Image.open(p / "packed.png"))
    np.testing.assert_array_equal(actual[0], [[37, 243, 0, 255], [69, 209, 0, 255]])
    w.tabs.setCurrentIndex(1)
    w.split_input.setText(str(p / "packed.png"))
    w.scan()
    wait()
    assert [check.isChecked() for check, _ in w.channel_views] == [True, True, False, False], w.status.text()
    w.split_prefix.setText(str(p / "split"))
    w.split_preset.setCurrentText("ORM")
    w.split()
    wait()
    np.testing.assert_array_equal(np.asarray(Image.open(p / "split_AO.png")), actual[..., 0])
    np.testing.assert_array_equal(np.asarray(Image.open(p / "split_Roughness.png")), actual[..., 1])
    assert not (p / "split_Metallic.png").exists()
    w.tabs.setCurrentIndex(2)
    w.convert_input.setText(str(p / "packed.png"))
    w.convert_output.setText(str(p / "hdrp.png"))
    w.convert_source.setCurrentText("ORM")
    w.convert_target.setCurrentText("Unity-HDRP")
    w.convert()
    wait()
    assert (p / "hdrp.png").exists(), w.status.text()
    hdrp = np.asarray(Image.open(p / "hdrp.png"))
    np.testing.assert_array_equal(hdrp[...,0], actual[...,2])
    np.testing.assert_array_equal(hdrp[...,1], actual[...,0])
    np.testing.assert_array_equal(hdrp[...,3], 255-actual[...,1])
    w.tabs.setCurrentIndex(3)
    w.add_gradient_stop()
    assert w.gradient_table.rowCount()==3
    w.gradient_table.selectRow(1)
    w.remove_gradient_stop()
    assert w.gradient_table.rowCount()==2
    w.gradient_table.cellWidget(0, 4).setValue(2.)
    w.gradient_table.cellWidget(0, 5).setValue(0.)
    w.gradient_width.setValue(3)
    w.gradient_height.setValue(2)
    w.preview_gradient()
    wait()
    assert w.gradient_picture.pixmap() is not None, w.status.text()
    w.gradient_output.setText(str(p / "gradient.npy"))
    w.export_gradient()
    wait()
    out=np.load(p / "gradient.npy")
    assert out.shape==(2,3,4) and out.dtype==np.float32
    np.testing.assert_allclose(out[0,0], [.2,.6,2.,0.])
    np.testing.assert_allclose(out[0,-1], [4.,.8,.4,1.])
    np.testing.assert_array_equal(out[0],out[1])
    w.tabs.setCurrentIndex(4)
    alpha = np.zeros((8, 8, 4), np.uint8)
    alpha[:4] = (255, 0, 0, 64)
    alpha[4:] = (0, 255, 0, 192)
    Image.fromarray(alpha).save(p / "alpha.png")
    w.block_input.setText(str(p / "alpha.png"))
    w.block_format.setCurrentText("BC3")
    with patch.object(QFileDialog,"getSaveFileName",return_value=(str(p / "alpha.dds"), "")) as dialog:
        w.browse(w.block_output,True)
        assert dialog.call_args.args[-1]=="Native BC3 (*.bc3.dds)"
        assert w.block_output.text()==str(p / "alpha.bc3.dds")
    w.block_output.setText(str(p / "invalid.dds"))
    w.export_block()
    assert w.task is None
    w.block_output.setText(str(p / "alpha.bc3.dds"))
    w.export_block()
    wait()
    assert (p / "alpha.bc3.dds").exists(), w.status.text()
    np.testing.assert_array_equal(np.asarray(Image.open(p / "alpha.bc3.dds").convert("RGBA")), alpha)
    assert "alpha" in w.status.text().lower() and "RMSE" in w.status.text()
    print("WORKBENCH PASS: compressed DDS export; conversion, pack preview, channel switching, disk export, unpack preview, uniform detection and disk extraction")
w.close()
