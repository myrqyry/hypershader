#!/usr/bin/env python3
"""Local editable cubic diffusion-curve workbench. No network or live OBS writes."""
import json
import sys
from threading import Event
from pathlib import Path
from PyQt6.QtCore import Qt, QPointF, QRectF, QTimer, QObject, QRunnable, QThreadPool, pyqtSignal
from PyQt6.QtGui import QColor, QImage, QPainter, QPainterPath, QPen
from PyQt6.QtWidgets import (QApplication, QWidget, QHBoxLayout, QVBoxLayout,
    QPushButton, QLabel, QFileDialog, QColorDialog, QComboBox, QMessageBox,
    QSpinBox, QDoubleSpinBox, QCheckBox)
import diffusion_curves as dc
import diffusion_harmonic as dh


def initial_curve():
    return {"points":[[.5,0],[.4,.33],[.6,.67],[.5,1]],
            "left":[[.9,.4,.22],[.95,.72,.35]],
            "right":[[.13,.4,.65],[.25,.75,.65]]}


class HarmonicSignals(QObject):
    finished=pyqtSignal(object,object,object)


class HarmonicTask(QRunnable):
    def __init__(self,document,width,height):
        super().__init__()
        self.document=dc.validate(document)
        self.width=width;self.height=height
        self.cancel=Event()
        self.signals=HarmonicSignals()

    def run(self):
        try:
            rgb,stats=dh.render(self.document,self.width,self.height,cancel=self.cancel.is_set)
            self.signals.finished.emit(self,(rgb,stats),None)
        except Exception as exc:
            self.signals.finished.emit(self,None,str(exc))


class Canvas(QWidget):
    def __init__(self, owner):
        super().__init__()
        self.owner=owner
        self.preview=QImage()
        self.drag=None
        self.setMinimumSize(400,300)
        self.setMouseTracking(True)

    def fit_rect(self):
        a=self.owner.document["aspect"]
        w,h=max(self.width()-24,1),max(self.height()-24,1)
        fw,fh=min(w,h*a),min(h,w/a)
        return QRectF((self.width()-fw)/2,(self.height()-fh)/2,fw,fh)

    def screen_point(self,p):
        r=self.fit_rect()
        return QPointF(r.x()+p[0]*r.width(),r.y()+p[1]*r.height())

    def paintEvent(self,event):
        p=QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.fillRect(self.rect(),QColor("#20242d"))
        r=self.fit_rect()
        if not self.preview.isNull():
            p.drawImage(r,self.preview)
        else:
            p.fillRect(r,QColor("#343b48"))
        if not self.owner.handles.isChecked():
            return
        for i,c in enumerate(self.owner.document["curves"]):
            a,b,cc,d=[self.screen_point(q) for q in c["points"]]
            path=QPainterPath(a);path.cubicTo(b,cc,d)
            p.setPen(QPen(QColor("#ffffff" if i==self.owner.selected else "#9da8b6"),2 if i==self.owner.selected else 1))
            p.drawPath(path)
            if i==self.owner.selected:
                p.setPen(QPen(QColor("#d9e1e9"),1,Qt.PenStyle.DashLine))
                p.drawLine(a,b);p.drawLine(cc,d)
                for k,q in enumerate([a,b,cc,d]):
                    p.setPen(QPen(QColor("#151923"),1.5))
                    p.setBrush(QColor("#ffd27d" if k in (1,2) else "#f4f7fa"))
                    p.drawEllipse(q,6,6)

    def mousePressEvent(self,event):
        if event.button()!=Qt.MouseButton.LeftButton or not self.owner.handles.isChecked():
            return
        c=self.owner.document["curves"][self.owner.selected]
        p=event.position()
        dist=[(self.screen_point(q)-p).manhattanLength() for q in c["points"]]
        k=min(range(4),key=dist.__getitem__)
        if dist[k]<=18:
            self.drag=k

    def mouseMoveEvent(self,event):
        if self.drag is None:
            return
        r=self.fit_rect();p=event.position()
        q=[min(1,max(0,(p.x()-r.x())/r.width())),
           min(1,max(0,(p.y()-r.y())/r.height()))]
        c=self.owner.document["curves"][self.owner.selected]
        before=c["points"][self.drag]
        c["points"][self.drag]=q
        try:
            dc.validate(self.owner.document)
        except ValueError:
            c["points"][self.drag]=before
            return
        self.owner.changed()
        self.update()

    def mouseReleaseEvent(self,event):
        if self.drag is not None:
            self.mouseMoveEvent(event)
            self.drag=None
            self.owner.schedule_preview()


class Editor(QWidget):
    def __init__(self):
        super().__init__()
        self.document={"version":1,"aspect":16/9,"curves":[initial_curve()]}
        self.selected=0
        self.dirty=False
        self.harmonic_task=None
        self.harmonic_result=None
        self.setWindowTitle("HyperShader · Diffusion Curve Editor")
        self.resize(940,640)
        outer=QHBoxLayout(self)
        self.canvas=Canvas(self);outer.addWidget(self.canvas,1)
        panel=QVBoxLayout();outer.addLayout(panel)
        self.status=QLabel("Local curve document · drag the handles");self.status.setWordWrap(True)
        def button(label,slot):
            b=QPushButton(label);b.clicked.connect(slot);panel.addWidget(b);return b
        button("Open curve document",self.choose_open)
        button("Trace local image",self.choose_image)
        button("Save document as…",self.choose_save)
        button("Export analytic source…",self.choose_export)
        panel.addWidget(QLabel("GPU solver grid (longest axis)"))
        self.gpu_grid=QSpinBox();self.gpu_grid.setRange(16,64);self.gpu_grid.setValue(48);panel.addWidget(self.gpu_grid)
        button("Export compact GPU filter…",self.choose_gpu)
        button("Export GPU texture bundle…",self.choose_gpu_texture)
        button("Publish atlas edits…",self.choose_publish_atlas)
        panel.addWidget(QLabel("Selected curve"))
        self.choice=QComboBox();self.choice.currentIndexChanged.connect(self.select);panel.addWidget(self.choice)
        button("Add curve",self.add_curve);button("Delete selected",self.delete_curve)
        self.colors={}
        for side in ("left","right"):
            for k in range(2):
                b=button(f"{side.title()} {'start' if k==0 else 'end'}",lambda checked=False,s=side,i=k:self.choose_color(s,i))
                self.colors[side,k]=b
        panel.addWidget(QLabel("Trace threshold"))
        self.threshold=QSpinBox();self.threshold.setRange(5,200);self.threshold.setValue(55);panel.addWidget(self.threshold)
        panel.addWidget(QLabel("Trace simplification (px)"))
        self.tolerance=QDoubleSpinBox();self.tolerance.setRange(.5,10);self.tolerance.setSingleStep(.2);self.tolerance.setValue(1.6);panel.addWidget(self.tolerance)
        self.handles=QCheckBox("Show curve handles");self.handles.setChecked(True);self.handles.toggled.connect(self.canvas.update);panel.addWidget(self.handles)
        button("Fast analytic preview",self.refresh_preview)
        self.solve_button=button("Solve harmonic preview",self.solve_harmonic)
        self.save_solved=button("Save solved preview PNG…",self.choose_solved)
        self.save_solved.setEnabled(False)
        panel.addWidget(self.status);panel.addStretch()
        self.timer=QTimer(self);self.timer.setSingleShot(True);self.timer.setInterval(80);self.timer.timeout.connect(self.refresh_preview)
        self.sync();self.refresh_preview()

    def changed(self):
        self.invalidate_harmonic()
        self.dirty=True
        self.status.setText("Edited · save as a new document to preserve the original")

    def schedule_preview(self):
        self.timer.start()

    def sync(self):
        self.choice.blockSignals(True);self.choice.clear()
        self.choice.addItems([f"Curve {i+1}" for i in range(len(self.document["curves"]))])
        self.choice.setCurrentIndex(self.selected);self.choice.blockSignals(False)
        c=self.document["curves"][self.selected]
        for (side,i),b in self.colors.items():
            color=QColor.fromRgbF(*c[side][i])
            b.setStyleSheet(f"QPushButton {{border-left: 12px solid {color.name()}; padding: 6px;}}")
        self.canvas.update()

    def select(self,index):
        if 0<=index<len(self.document["curves"]):
            self.selected=index;self.sync()

    def set_color(self,side,index,color):
        if color.isValid():
            self.document["curves"][self.selected][side][index]=[color.redF(),color.greenF(),color.blueF()]
            self.changed();self.sync();self.schedule_preview()

    def choose_color(self,side,index):
        c=self.document["curves"][self.selected][side][index]
        self.set_color(side,index,QColorDialog.getColor(QColor.fromRgbF(*c),self))

    def add_curve(self):
        if len(self.document["curves"])>=dc.MAX_CURVES:
            self.status.setText("32-curve limit reached");return
        self.document["curves"].append(initial_curve())
        self.selected=len(self.document["curves"])-1
        self.changed();self.sync();self.schedule_preview()

    def delete_curve(self):
        if len(self.document["curves"])<=1:
            self.status.setText("A document must retain at least one curve");return
        del self.document["curves"][self.selected]
        self.selected=min(self.selected,len(self.document["curves"])-1)
        self.changed();self.sync();self.schedule_preview()

    def preview_size(self):
        a=self.document["aspect"];w=240;h=max(16,round(w/a))
        if h>240:
            h=240;w=max(16,round(h*a))
        return w,h

    def invalidate_harmonic(self):
        if self.harmonic_task is not None:
            self.harmonic_task.cancel.set()
        self.harmonic_result=None
        self.save_solved.setEnabled(False)

    def solve_harmonic(self):
        if self.harmonic_task is not None:
            return
        self.timer.stop()
        self.invalidate_harmonic()
        self.harmonic_task=HarmonicTask(self.document,*self.preview_size())
        self.harmonic_task.signals.finished.connect(self.harmonic_finished)
        self.solve_button.setEnabled(False)
        self.status.setText("Solving harmonic color field…")
        QThreadPool.globalInstance().start(self.harmonic_task)

    def harmonic_finished(self,task,result,error):
        if task is not self.harmonic_task:
            return
        self.harmonic_task=None
        self.solve_button.setEnabled(True)
        if task.cancel.is_set():
            return
        if error:
            self.status.setText(error)
            return
        rgb,stats=result
        self.harmonic_result=rgb
        h,w=rgb.shape[:2]
        self.canvas.preview=QImage(rgb.data,w,h,3*w,QImage.Format.Format_RGB888).copy()
        self.canvas.update()
        self.save_solved.setEnabled(True)
        self.status.setText(f"Harmonic · {stats['iterations']} iterations · residual {stats['residual']:.2g}")

    def save_harmonic(self,path):
        if self.harmonic_result is None:
            raise ValueError("solve the current document first")
        ok,png=dc.cv2.imencode(".png",self.harmonic_result[:,:,::-1])
        if not ok:
            raise ValueError("PNG encoding failed")
        dc.write_new(path,png.tobytes())
        self.status.setText(f"Saved harmonic preview {path.name}")

    def choose_solved(self):
        self.perform(self.save_harmonic,QFileDialog.getSaveFileName(self,"Save harmonic preview","harmonic.png","PNG image (*.png)")[0])

    def refresh_preview(self):
        self.timer.stop()
        self.invalidate_harmonic()
        w,h=self.preview_size()
        rgb=dc.render(self.document,w,h)
        self.canvas.preview=QImage(rgb.data,w,h,3*w,QImage.Format.Format_RGB888).copy()
        self.canvas.update()

    def open_document(self,path):
        new=dc.read_document(path)
        self.document=new;self.selected=0;self.dirty=False
        self.sync();self.refresh_preview();self.status.setText(f"Opened {path.name}")

    def trace_image(self,path):
        new=dc.vectorize(dc.read_image(path),self.threshold.value(),self.tolerance.value())
        self.document=new;self.selected=0;self.changed()
        self.sync();self.refresh_preview()

    def save_document(self,path):
        dc.write_new(path,(json.dumps(dc.validate(self.document),indent=2,allow_nan=False)+"\n").encode())
        self.dirty=False;self.status.setText(f"Saved {path.name}")

    def export_effect(self,path):
        dc.write_new(path,dc.effect(self.document).encode())
        self.status.setText(f"Exported {path.name} · load via HyperShader Builder")

    def export_gpu(self,path):
        import diffusion_gpu as dg
        dc.write_new(path,dg.effect(self.document,self.gpu_grid.value()).encode())
        self.status.setText(f"Exported {path.name} · apply to a HyperShader filter")

    def choose_gpu(self):
        self.perform(self.export_gpu,QFileDialog.getSaveFileName(self,"Export harmonic GPU filter","filter.imported_harmonic.effect","Native effect (*.effect)")[0])

    def export_gpu_texture(self,path):
        import diffusion_gpu as dg
        dg.export_texture(self.document,path,self.gpu_grid.value())
        self.status.setText(f"Exported {path.name} · apply effect and select constraints.png in Inputs")

    def choose_gpu_texture(self):
        parent=QFileDialog.getExistingDirectory(self,"Choose a parent folder for the new bundle")
        if parent:
            from PyQt6.QtWidgets import QInputDialog
            name,ok=QInputDialog.getText(self,"New texture bundle","New folder name:",text="harmonic-curves")
            if ok:
                if not name or Path(name).name!=name or name in (".",".."):
                    QMessageBox.warning(self,"Curve editor","Choose a single new folder name")
                    return
                self.perform(self.export_gpu_texture,str(Path(parent)/name))

    def publish_atlas(self,path):
        import diffusion_gpu as dg
        dg.update_texture(self.document,path,self.gpu_grid.value())
        self.status.setText("Atlas updated · click Reload Image in the existing HyperShader input")

    def choose_publish_atlas(self):
        folder=QFileDialog.getExistingDirectory(self,"Choose existing texture bundle")
        if folder and QMessageBox.question(self,"Publish atlas edits","Replace constraints.png in this bundle? The shader and original document will be kept.")==QMessageBox.StandardButton.Yes:
            self.perform(self.publish_atlas,folder)

    def confirm_replace(self):
        return not self.dirty or QMessageBox.question(self,"Unsaved edits","Discard unsaved document edits?")==QMessageBox.StandardButton.Yes

    def perform(self,fn,path):
        if not path:return
        try:fn(Path(path))
        except (OSError,ValueError,RuntimeError,ImportError,dc.cv2.error) as e:QMessageBox.warning(self,"Curve editor",str(e))

    def choose_open(self):
        if self.confirm_replace():
            self.perform(self.open_document,QFileDialog.getOpenFileName(self,"Open curve document",filter="Curve JSON (*.json)")[0])

    def choose_image(self):
        if self.confirm_replace():
            self.perform(self.trace_image,QFileDialog.getOpenFileName(self,"Trace image",filter="Images (*.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff)")[0])

    def choose_save(self):
        self.perform(self.save_document,QFileDialog.getSaveFileName(self,"Save new document","curves.json","Curve JSON (*.json)")[0])

    def choose_export(self):
        self.perform(self.export_effect,QFileDialog.getSaveFileName(self,"Export native source","source.imported_curves.effect","Native effect (*.effect)")[0])

    def closeEvent(self,event):
        if self.confirm_replace():
            self.invalidate_harmonic();event.accept()
        else:event.ignore()


if __name__=="__main__":
    app=QApplication(sys.argv)
    editor=Editor();editor.show()
    sys.exit(app.exec())
