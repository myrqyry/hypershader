#!/usr/bin/env python3
"""Optional local Qt texture workbench, using the same core as the headless tool."""
from __future__ import annotations

import json
import sys
from pathlib import Path
from dataclasses import asdict

import numpy as np
from PyQt6.QtCore import QObject, QRunnable, QThreadPool, Qt, pyqtSignal
from PyQt6.QtGui import QImage, QPixmap
from PyQt6.QtWidgets import (
    QApplication, QWidget, QVBoxLayout, QHBoxLayout, QGridLayout, QFormLayout,
    QTabWidget, QComboBox, QCheckBox, QLineEdit, QLabel, QPushButton, QFileDialog,
    QSpinBox, QDoubleSpinBox, QTableWidget, QHeaderView, QProgressBar,
)

import texture_packing as tp
import color_lab as cl
import block_texture as bt


class Signals(QObject):
    result = pyqtSignal(object)
    error = pyqtSignal(str)


class Task(QRunnable):
    def __init__(self, work):
        super().__init__()
        self.work = work
        self.signals = Signals()

    def run(self):
        try:
            self.signals.result.emit(self.work())
        except Exception as exc:
            self.signals.error.emit(str(exc))


def preview_size(size):
    tp.check_size(size)
    scale = min(1, 384 / max(size))
    return tuple(max(1, round(n * scale)) for n in size)


def display_pixels(data, channel):
    # Display clamps only; never mutates or quantizes the saved numeric data.
    a = tp._normalized(data)
    if channel == "RGB":
        a = a[..., :3]
    else:
        a = np.repeat(tp._extract(a, channel)[..., None], 3, axis=2)
    return np.ascontiguousarray(np.rint(np.clip(a, 0, 1) * 255), dtype=np.uint8)


class Workbench(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("hypershader · Texture Workbench")
        self.resize(760, 680)
        self.pool = QThreadPool(self)
        self.pool.setMaxThreadCount(1)
        self.task = None
        self.preview_data = None
        layout = QVBoxLayout(self)
        self.tabs = QTabWidget()
        layout.addWidget(self.tabs)
        self.status = QLabel("Linear data · no color conversion · local files only")
        self.status.setWordWrap(True)
        layout.addWidget(self.status)
        self.progress = QProgressBar()
        self.progress.setRange(0, 0)
        self.progress.setTextVisible(False)
        self.progress.setAccessibleName("Processing texture")
        self.progress.hide()
        layout.addWidget(self.progress)
        self.make_pack()
        self.make_unpack()
        self.make_gradient()
        self.make_block()

    def browse(self, field, save=False, filters="Textures (*.png *.npy *.exr *.tif *.tiff *.webp *.jpg);;All files (*)"):
        if save and field is getattr(self, "output", None):
            filters = self.pack_filter()
        elif save and field is getattr(self, "block_output", None):
            mode = self.block_format.currentText()
            filters = f"Native {mode} (*.{mode.lower()}.dds)"
        dialog = QFileDialog.getSaveFileName if save else QFileDialog.getOpenFileName
        file, _ = dialog(self, "Select file", field.text(), filters)
        if file:
            if save and field is getattr(self, "block_output", None):
                suffix = "." + self.block_format.currentText().lower() + ".dds"
                if not file.lower().endswith(suffix):
                    if file.lower().endswith((".bc1.dds", ".bc3.dds")):
                        file = file[:-8] + suffix
                    elif file.lower().endswith(".dds"):
                        file = file[:-4] + suffix
                    else:
                        file += suffix
            elif save and field is getattr(self, "output", None) and not Path(file).suffix:
                file += {"u8": ".png", "u16": ".npy", "f32": ".npy"}[self.precision.currentText()]
            field.setText(file)

    def path_row(self, field, save=False, filters=None):
        row = QHBoxLayout()
        row.addWidget(field, 1)
        button = QPushButton("Browse…")
        button.clicked.connect(lambda: self.browse(field, save, filters) if filters else self.browse(field, save))
        row.addWidget(button)
        return row

    def pack_filter(self):
        return {
            "u8": "PNG (*.png);;NumPy (*.npy)",
            "u16": "NumPy (*.npy)",
            "f32": "NumPy (*.npy);;OpenEXR float32 (*.exr)",
        }[self.precision.currentText()]

    def make_pack(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        form = QFormLayout()
        self.preset = QComboBox()
        self.preset.addItems(["Custom", *tp.PRESETS])
        self.preset.currentTextChanged.connect(self.apply_preset)
        form.addRow("Channel labels", self.preset)
        self.precision = QComboBox()
        self.precision.addItems(["u8", "u16", "f32"])
        form.addRow("Output precision", self.precision)
        format_hint = QLabel("u8 (8-bit): PNG or NPY · u16 (16-bit): NPY · f32 (32-bit float/HDR): NPY or EXR")
        format_hint.setWordWrap(True)
        format_hint.setToolTip("NPY preserves numeric channel data; OpenEXR stores floating-point textures.")
        form.addRow("", format_hint)
        self.auto = QCheckBox("Match largest input")
        self.auto.setChecked(True)
        dims = QHBoxLayout()
        dims.addWidget(self.auto)
        self.width = QSpinBox()
        self.height = QSpinBox()
        for item in (self.width, self.height):
            item.setRange(1, tp.MAX_DIM)
            item.setValue(512)
            item.setEnabled(False)
            self.auto.toggled.connect(lambda checked, widget=item: widget.setEnabled(not checked))
            dims.addWidget(item)
        form.addRow("Width × height", dims)
        layout.addLayout(form)
        grid = QGridLayout()
        for i, name in enumerate(("Output", "Input texture", "Source", "Invert", "Constant if empty")):
            grid.addWidget(QLabel(name), 0, i)
        self.rows = []
        for i, c in enumerate(tp.CHANNELS):
            label, path, source, invert, constant = QLabel(c), QLineEdit(), QComboBox(), QCheckBox(), QDoubleSpinBox()
            source.addItems(list(tp.CHANNELS))
            constant.setRange(-100000, 100000)
            constant.setDecimals(6)
            constant.setValue(float(i == 3))
            grid.addWidget(label, i + 1, 0)
            grid.addLayout(self.path_row(path), i + 1, 1)
            grid.addWidget(source, i + 1, 2)
            grid.addWidget(invert, i + 1, 3)
            grid.addWidget(constant, i + 1, 4)
            self.rows.append((label, path, source, invert, constant))
        layout.addLayout(grid)
        self.output = QLineEdit()
        layout.addLayout(self.path_row(self.output, True))
        actions = QHBoxLayout()
        for title, handler in (("Preview", self.preview), ("Pack / save", self.export), ("Save job…", self.save_job), ("Load job…", self.load_job)):
            button = QPushButton(title)
            button.clicked.connect(handler)
            actions.addWidget(button)
        layout.addLayout(actions)
        self.view = QComboBox()
        self.view.addItems(["RGB", *tp.CHANNELS])
        self.view.currentTextChanged.connect(self.paint_preview)
        layout.addWidget(self.view)
        self.picture = QLabel("Preview of packed data")
        self.picture.setAlignment(Qt.AlignmentFlag.AlignCenter)
        layout.addWidget(self.picture, 1)
        self.tabs.addTab(page, "Pack")

    def apply_preset(self, name):
        for c, label, row in zip(tp.CHANNELS, tp.PRESETS.get(name, tuple(tp.CHANNELS)), self.rows):
            row[0].setText(c + " · " + label if name != "Custom" else c)

    def config(self):
        slots = [tp.Slot(Path(path.text()) if path.text() else None, source.currentText(), invert.isChecked(),
                         None if path.text() else constant.value())
                 for _, path, source, invert, constant in self.rows]
        return slots, None if self.auto.isChecked() else (self.width.value(), self.height.value()), self.precision.currentText()

    def start(self, work, done):
        if self.task is not None:
            return
        self.tabs.setEnabled(False)
        self.progress.show()
        self.status.setText("Processing local texture…")
        self.task = Task(work)
        self.task.signals.result.connect(lambda result: self.finish(done, result))
        self.task.signals.error.connect(lambda error: self.finish(None, error))
        self.pool.start(self.task)

    def finish(self, done, result):
        self.tabs.setEnabled(True)
        self.progress.hide()
        self.task = None
        if done:
            try:
                done(result)
            except Exception as exc:
                self.status.setText(str(exc))
        else:
            self.status.setText(result)

    def preview(self):
        slots, size, precision = self.config()
        self.start(lambda: tp.pack(slots, preview_size(size or tp.target_size(slots)), precision), self.preview_ready)

    def preview_ready(self, data):
        self.preview_data = data
        self.paint_preview()
        self.status.setText("Preview only · export uses full selected dimensions")

    def paint_preview(self):
        if self.preview_data is not None:
            self.show_pixels(self.picture, display_pixels(self.preview_data, self.view.currentText()))

    @staticmethod
    def show_pixels(label, a):
        h, w, _ = a.shape
        img = QImage(a.data, w, h, a.strides[0], QImage.Format.Format_RGB888)
        label.setPixmap(QPixmap.fromImage(img.copy()))

    def export(self):
        slots, size, precision = self.config()
        if not self.output.text():
            self.status.setText("Select an output file")
            return
        path = Path(self.output.text().strip())
        extensions = {"u8": (".png", ".npy"), "u16": (".npy",), "f32": (".npy", ".exr")}
        if path.suffix.lower() not in extensions[precision]:
            self.status.setText(f"{precision} output requires " + " or ".join(extensions[precision]))
            return
        if path.exists() or path.is_symlink():
            self.status.setText("Output already exists; choose a new filename")
            return
        def work():
            data = tp.pack(slots, size, precision)
            tp.save(path, data)
            return tp.inspect(data)
        self.start(work, lambda info: self.status.setText(f"Saved {path} · {info['size']} · {info['dtype']}"))

    def save_job(self):
        path, _ = QFileDialog.getSaveFileName(self, "Save packing job", "", "JSON (*.json)")
        if not path:
            return
        slots, size, precision = self.config()
        config = {"slots": {c: {**asdict(s), "path": str(s.path.resolve()) if s.path else None} for c, s in zip(tp.CHANNELS, slots)},
                  "size": size, "precision": precision, "output": str(Path(self.output.text()).resolve()) if self.output.text() else "",
                  "preset": self.preset.currentText()}
        try:
            with open(path, "x") as stream:
                json.dump(config, stream, indent=2)
            self.status.setText("Saved reusable JSON job")
        except OSError as exc:
            self.status.setText(str(exc))

    def load_job(self):
        path, _ = QFileDialog.getOpenFileName(self, "Load packing job", "", "JSON (*.json)")
        if not path:
            return
        try:
            config = json.loads(Path(path).read_text())
            slots = [tp.Slot(**config["slots"].get(c, {})) for c in tp.CHANNELS]
            if any(s.channel not in tp.CHANNELS for s in slots):
                raise ValueError("Invalid input channel")
            size = config.get("size")
            if size is not None:
                tp.check_size(size)
            if config.get("precision", "u8") not in tp.DTYPES:
                raise ValueError("Invalid precision")
            for i, (row, s) in enumerate(zip(self.rows, slots)):
                _, field, source, invert, constant = row
                field.setText(str(Path(path).parent / s.path) if s.path else "")
                source.setCurrentText(s.channel)
                invert.setChecked(s.invert)
                constant.setValue(s.value if s.value is not None else float(i == 3))
            self.auto.setChecked(size is None)
            if size:
                self.width.setValue(size[0]); self.height.setValue(size[1])
            self.precision.setCurrentText(config.get("precision", "u8"))
            self.preset.setCurrentText(config.get("preset", "Custom"))
            self.output.setText(str(Path(path).parent / config["output"]) if config.get("output") else "")
            self.status.setText("Loaded JSON job")
        except (ValueError, OSError, TypeError, KeyError) as exc:
            self.status.setText(str(exc))

    def make_unpack(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        self.split_input = QLineEdit()
        self.split_prefix = QLineEdit()
        layout.addLayout(self.path_row(self.split_input))
        scan = QPushButton("Inspect channels")
        scan.clicked.connect(self.scan)
        layout.addWidget(scan)
        grid = QGridLayout()
        self.channel_views = []
        for i, c in enumerate(tp.CHANNELS):
            box = QVBoxLayout()
            check = QCheckBox(c)
            check.setChecked(True)
            pic = QLabel("—")
            pic.setAlignment(Qt.AlignmentFlag.AlignCenter)
            box.addWidget(check); box.addWidget(pic, 1)
            grid.addLayout(box, i // 2, i % 2)
            self.channel_views.append((check, pic))
        layout.addLayout(grid, 1)
        self.split_preset = QComboBox()
        self.split_preset.addItems(["Custom", *tp.PRESETS])
        layout.addWidget(self.split_preset)
        layout.addWidget(QLabel("Output path prefix (without extension)"))
        layout.addWidget(self.split_prefix)
        button = QPushButton("Unpack selected channels")
        button.clicked.connect(self.split)
        layout.addWidget(button)
        self.tabs.addTab(page, "Unpack")
        self.make_convert()

    def make_convert(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.addWidget(QLabel("Convert between standard PBR layouts without resampling."))
        form = QFormLayout()
        self.convert_input, self.convert_output = QLineEdit(), QLineEdit()
        self.convert_source, self.convert_target = QComboBox(), QComboBox()
        for combo in (self.convert_source, self.convert_target):
            combo.addItems(tp.MATERIAL_PRESETS)
        self.convert_target.setCurrentText("Unity-HDRP")
        form.addRow("Input texture", self.path_row(self.convert_input))
        form.addRow("Current layout", self.convert_source)
        form.addRow("Target layout", self.convert_target)
        form.addRow("Output file", self.path_row(self.convert_output, True, "PNG (*.png);;NumPy (*.npy);;OpenEXR float32 (*.exr)"))
        layout.addLayout(form)
        notes = QLabel("Missing AO/detail defaults to 1. Unused channels default to 0 (alpha 1). "
                       "Converting to a layout without a map discards that map.")
        notes.setWordWrap(True)
        layout.addWidget(notes)
        button = QPushButton("Convert and save")
        button.clicked.connect(self.convert)
        layout.addWidget(button)
        layout.addStretch()
        self.tabs.addTab(page, "Convert")

    def convert(self):
        if not self.convert_input.text() or not self.convert_output.text():
            self.status.setText("Select input and output files")
            return
        source, target = self.convert_source.currentText(), self.convert_target.currentText()
        path, output = Path(self.convert_input.text()), Path(self.convert_output.text())
        def work():
            data = tp.convert_preset(tp.load(path), source, target)
            tp.save(output, data)
            return tp.inspect(data)
        self.start(work, lambda info: self.status.setText(f"Saved {output} · {info['dtype']}"))

    def make_block(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        notes = QLabel("Offline lossy compression for native hypershader image channels. "
                       "BC1 requires opaque SDR; BC3 preserves approximate graduated alpha. "
                       "No resampling, HDR conversion or automatic overwrite.")
        notes.setWordWrap(True)
        layout.addWidget(notes)
        form = QFormLayout()
        self.block_input, self.block_output = QLineEdit(), QLineEdit()
        self.block_format = QComboBox()
        self.block_format.addItems(["BC1", "BC3"])
        form.addRow("8-bit SDR input", self.path_row(self.block_input))
        form.addRow("Compression", self.block_format)
        form.addRow("DDS output", self.path_row(self.block_output, True,
                    "Native BC1 (*.bc1.dds);;Native BC3 (*.bc3.dds)"))
        layout.addLayout(form)
        hint = QLabel("Choose dimensions divisible by four. Output names must end in "
                      ".bc1.dds or .bc3.dds to select the native upload path. "
                      "Requires local ImageMagick. Quality is measured after decoding.")
        hint.setWordWrap(True)
        layout.addWidget(hint)
        button = QPushButton("Encode and save")
        button.clicked.connect(self.export_block)
        layout.addWidget(button)
        layout.addStretch()
        self.tabs.addTab(page, "Compress")

    def export_block(self):
        if not self.block_input.text() or not self.block_output.text():
            self.status.setText("Select input and output files")
            return
        source, output = Path(self.block_input.text()), Path(self.block_output.text())
        mode = self.block_format.currentText()
        if not output.name.lower().endswith("." + mode.lower() + ".dds"):
            self.status.setText(f"{mode} output requires .{mode.lower()}.dds")
            return
        if output.exists() or output.is_symlink():
            self.status.setText("Output already exists; choose a new filename")
            return
        def work():
            return bt.encode(source, output, mode)
        def done(info):
            saved = 100*(1-info["payload_bytes"]/info["rgba8_bytes"])
            self.status.setText(f"Saved {output} · {mode} · {saved:.1f}% smaller GPU payload "
                                f"· RGB RMSE {info['rgb_rmse']:.2f}/255 "
                                f"· alpha max error {info['alpha_max_error']}/255")
        self.start(work, done)

    def make_gradient(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        notes = QLabel("Linear RGB, intensity and alpha are independent. Preview clips display values; the saved float texture retains HDR and hidden RGB.")
        notes.setWordWrap(True)
        layout.addWidget(notes)
        self.gradient_table = QTableWidget(0, 6)
        self.gradient_table.setHorizontalHeaderLabels(["Position", "Red", "Green", "Blue", "Intensity", "Alpha"])
        self.gradient_table.horizontalHeader().setSectionResizeMode(QHeaderView.ResizeMode.Stretch)
        layout.addWidget(self.gradient_table, 1)
        self.set_gradient_stops([
            {"position": 0., "rgb": [0.1, 0.3, 1.], "intensity": 1., "alpha": 1.},
            {"position": 1., "rgb": [1., 0.2, 0.1], "intensity": 4., "alpha": 1.},
        ])
        buttons = QHBoxLayout()
        add = QPushButton("Add stop")
        add.clicked.connect(self.add_gradient_stop)
        remove = QPushButton("Remove selected stop")
        remove.clicked.connect(self.remove_gradient_stop)
        buttons.addWidget(add)
        buttons.addWidget(remove)
        layout.addLayout(buttons)
        self.gradient_picture = QLabel("Preview")
        self.gradient_picture.setAlignment(Qt.AlignmentFlag.AlignCenter)
        layout.addWidget(self.gradient_picture)
        form = QFormLayout()
        self.gradient_width, self.gradient_height = QSpinBox(), QSpinBox()
        for field, value in ((self.gradient_width, 1024), (self.gradient_height, 32)):
            field.setRange(1, tp.MAX_DIM)
            field.setValue(value)
        form.addRow("Width", self.gradient_width)
        form.addRow("Height", self.gradient_height)
        self.gradient_output = QLineEdit()
        form.addRow("Float texture", self.path_row(self.gradient_output, True, "NumPy float32 (*.npy);;OpenEXR float32 (*.exr)"))
        layout.addLayout(form)
        actions = QHBoxLayout()
        preview = QPushButton("Preview gradient")
        preview.clicked.connect(self.preview_gradient)
        export = QPushButton("Export gradient")
        export.clicked.connect(self.export_gradient)
        actions.addWidget(preview)
        actions.addWidget(export)
        layout.addLayout(actions)
        self.tabs.addTab(page, "HDR Gradient")

    def gradient_stops(self):
        out = []
        for row in range(self.gradient_table.rowCount()):
            v = [self.gradient_table.cellWidget(row, col).value() for col in range(6)]
            out.append({"position": v[0], "rgb": v[1:4], "intensity": v[4], "alpha": v[5]})
        return out

    def set_gradient_stops(self, stops):
        self.gradient_table.setRowCount(0)
        for row, stop in enumerate(stops):
            self.gradient_table.insertRow(row)
            values = [stop["position"], *stop["rgb"], stop["intensity"], stop["alpha"]]
            for col, value in enumerate(values):
                field = QDoubleSpinBox()
                field.setDecimals(5)
                field.setRange(0., 65504. if col == 4 else 1.)
                field.setSingleStep(.05)
                field.setValue(value)
                field.setEnabled(not (col == 0 and row in (0, len(stops)-1)))
                self.gradient_table.setCellWidget(row, col, field)

    def add_gradient_stop(self):
        stops = self.gradient_stops()
        if len(stops) >= 256:
            return
        j = max(range(len(stops)-1), key=lambda i: stops[i+1]["position"]-stops[i]["position"])
        a, b = stops[j:j+2]
        pos = (a["position"]+b["position"])/2
        if b["position"]-a["position"] < .00002:
            self.status.setText("No room between stops")
            return
        stops.insert(j+1, {"position": pos, "rgb": [(x+y)/2 for x,y in zip(a["rgb"],b["rgb"])],
                           "intensity": (a["intensity"]+b["intensity"])/2, "alpha": (a["alpha"]+b["alpha"])/2})
        self.set_gradient_stops(stops)
        self.gradient_table.selectRow(j+1)

    def remove_gradient_stop(self):
        row = self.gradient_table.currentRow()
        stops = self.gradient_stops()
        if 0 < row < len(stops)-1:
            del stops[row]
            self.set_gradient_stops(stops)
        else:
            self.status.setText("Endpoint stops cannot be removed")

    def preview_gradient(self):
        stops = self.gradient_stops()
        size = (self.gradient_width.value(), self.gradient_height.value())
        def done(data):
            self.show_pixels(self.gradient_picture, display_pixels(data,"RGB"))
            self.status.setText("Clipped numeric preview · HDR values retained on export")
        self.start(lambda: cl.gradient(stops, preview_size(size)), done)

    def export_gradient(self):
        stops = self.gradient_stops()
        size = (self.gradient_width.value(), self.gradient_height.value())
        if not self.gradient_output.text():
            self.status.setText("Select a float texture destination")
            return
        path = Path(self.gradient_output.text())
        if path.suffix.lower() not in (".npy", ".exr"):
            self.status.setText("HDR gradients require float32 NPY or EXR")
            return
        def work():
            data = cl.gradient(stops,size)
            tp.save(path,data)
            return tp.inspect(data)
        self.start(work, lambda info: self.status.setText(f"Saved {path} · {info['size']} · float32"))

    def scan(self):
        if not self.split_input.text().strip():
            self.status.setText("Select an input texture first")
            return
        path = Path(self.split_input.text().strip())
        def work():
            a = tp.load(path)
            info = tp.inspect(a)
            size = preview_size(tuple(info["size"]))
            from PIL import Image
            thumbs = []
            for c in tp.CHANNELS:
                plane = tp._normalized(tp._extract(a, c))
                thumb = np.asarray(Image.fromarray(plane).resize(size, Image.Resampling.BOX))
                thumbs.append(display_pixels(thumb, "R"))
            return info, thumbs
        def done(result):
            info, thumbs = result
            for c, (check, pic), thumb in zip(tp.CHANNELS, self.channel_views, thumbs):
                uniform = info["uniform"][c]
                check.setChecked(not uniform)
                check.setText(c + (" · Uniform" if uniform else ""))
                self.show_pixels(pic, thumb)
            self.status.setText(f"{info['size']} · {info['dtype']} · uniform channels unchecked")
        self.start(work, done)

    def split(self):
        if not self.split_input.text() or not self.split_prefix.text():
            self.status.setText("Select input and output prefix")
            return
        path, prefix = Path(self.split_input.text()), Path(self.split_prefix.text())
        channels = "".join(c for c, (check, _) in zip(tp.CHANNELS, self.channel_views) if check.isChecked())
        preset = self.split_preset.currentText()
        self.start(lambda: tp.unpack(tp.load(path), prefix, channels, None if preset == "Custom" else preset),
                   lambda paths: self.status.setText(f"Saved {len(paths)} channel files"))

    def closeEvent(self, event):
        if self.task is not None:
            self.status.setText("Processing texture; close after the output is complete to avoid interrupting the save")
            event.ignore()
        else:
            event.accept()


def main():
    app = QApplication(sys.argv)
    window = Workbench()
    window.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
