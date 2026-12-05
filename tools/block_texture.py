#!/usr/bin/env python3
"""Explicit offline SDR image compression for native OBS texture channels."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

import numpy as np
from PIL import Image
import texture_packing as tp

def encode(source, output, mode):
    source, output = Path(source), Path(output)
    if mode not in ("BC1", "BC3") or not output.name.lower().endswith("." + mode.lower() + ".dds"):
        raise ValueError("Choose BC1 or BC3 and a matching .bc1.dds or .bc3.dds output")
    if output.exists() or output.is_symlink():
        raise FileExistsError(f"Output already exists: {output}")
    data = tp.load(source)
    h, w = data.shape[:2]
    if data.dtype != np.uint8:
        raise ValueError("Only explicit 8-bit SDR input is supported; HDR and higher precision are not quantized")
    if w < 4 or h < 4 or w > 8192 or h > 8192 or w % 4 or h % 4:
        raise ValueError("Native DDS requires block-aligned dimensions (multiples of four, 4–8192)")
    rgb = [tp._extract(data,c) for c in "RGB"]
    alpha = (np.full((h,w),255,dtype=np.uint8) if data.ndim==2 or data.shape[2]==1
             else tp._extract(data,"A"))
    rgba = np.stack([*rgb,alpha], axis=-1)
    if mode == "BC1" and np.any(rgba[...,3] != 255):
        raise ValueError("BC1 exporter requires opaque input; use BC3 for alpha")
    converter = shutil.which("magick") or shutil.which("convert")
    if not converter:
        raise RuntimeError("ImageMagick is required for offline DDS encoding (magick or convert)")
    fourcc = b"DXT1" if mode == "BC1" else b"DXT5"
    payload = w*h//(2 if mode == "BC1" else 1)
    # Temporary files in destination directory enable atomic no-clobber publication.
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".hs-dds-", dir=output.parent) as temp:
        png, dds = Path(temp)/"source.png", Path(temp)/"encoded.dds"
        Image.fromarray(rgba if mode == "BC3" else rgba[...,:3]).save(png)
        subprocess.run([converter,str(png),"-define","dds:compression="+fourcc.decode().lower(),
                        "-define","dds:mipmaps=0",str(dds)],check=True,timeout=120,
                        capture_output=True)
        raw = dds.read_bytes()
        if len(raw) != payload+128 or raw[:4] != b"DDS ":
            raise ValueError("Encoder did not produce the expected native DDS payload")
        header = struct.unpack("<31I",raw[4:128])
        if (header[0]!=124 or header[1]&0x81007!=0x81007 or header[1]&0x800000
                or header[2:5]!=(h,w,payload) or header[5]>1 or header[6]>1
                or header[18]!=32 or header[19]!=4 or raw[84:88]!=fourcc
                or header[26]!=0x1000 or any(header[27:30])):
            raise ValueError("Encoder output does not match the native single-level profile")
        with Image.open(dds) as image:
            decoded = np.asarray(image.convert("RGBA"))
        if decoded.shape != rgba.shape:
            raise ValueError("Decoded dimensions differ")
        error = decoded.astype(np.int16)-rgba.astype(np.int16)
        report = {"size":[w,h],"format":mode,"payload_bytes":payload,
                  "rgba8_bytes":w*h*4,"rgb_rmse":float(np.sqrt(np.mean(error[...,:3].astype(np.float32)**2))),
                  "alpha_max_error":int(np.abs(error[...,3]).max())}
        os.link(dds, output)  # fails rather than replacing existing files
        return report

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source")
    parser.add_argument("output")
    parser.add_argument("--format", choices=["BC1","BC3"], required=True)
    args = parser.parse_args()
    print(json.dumps(encode(args.source,args.output,args.format),indent=2))
