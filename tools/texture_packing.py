#!/usr/bin/env python3
"""Linear-data texture packing. NumPy and Pillow; no OBS or engine dependency."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import json
import os
from pathlib import Path
import tempfile

import numpy as np
from PIL import Image

CHANNELS = "RGBA"
MAX_PIXELS = 16_777_216
MAX_DIM = 16384
DTYPES = {"u8": np.dtype("uint8"), "u16": np.dtype("uint16"), "f32": np.dtype("float32")}
PRESETS = {
    "ORM": ("AO", "Roughness", "Metallic", "Unused"),
    "MRA": ("Metallic", "Roughness", "AO", "Unused"),
    "Unity-HDRP": ("Metallic", "AO", "Detail", "Smoothness"),
    "Unity-URP": ("Metallic", "UnusedG", "UnusedB", "Smoothness"),
    "AUX": ("Height", "Curvature", "Cavity", "Mask"),
}


@dataclass(frozen=True)
class Slot:
    path: Path | None = None
    channel: str = "R"
    invert: bool = False
    value: float | None = None


def check_size(size):
    if (len(size) != 2 or any(type(n) is not int or not 1 <= n <= MAX_DIM for n in size)
            or size[0] * size[1] > MAX_PIXELS):
        raise ValueError("Dimensions must be positive, at most 16384 per side and 16M pixels total")
    return tuple(size)


def _validate_array(a):
    if a.ndim not in (2, 3) or (a.ndim == 3 and a.shape[2] not in (1, 2, 3, 4)):
        raise ValueError("Expected HxW or HxWx(1-4) array")
    check_size((a.shape[1], a.shape[0]))
    if (a.dtype.kind, a.dtype.itemsize) not in (("u", 1), ("u", 2), ("f", 4)):
        raise ValueError("Expected uint8, uint16 or float32 samples")
    return a


def _exr_module():
    try:
        import OpenEXR
    except ImportError as exc:
        raise ValueError("EXR needs OpenEXR >=3.5 in the texture environment") from exc
    if not hasattr(OpenEXR, "setMaxImageSize"):
        raise ValueError("EXR needs OpenEXR >=3.5 for bounded image loading")
    # The standalone workbench owns its EXR process. Cap individual sides
    # before the native decoder allocates; total pixels checked from header.
    OpenEXR.setMaxImageSize(MAX_DIM, MAX_DIM)
    return OpenEXR


def _load_exr(path):
    exr = _exr_module()
    with path.open("rb") as f:
        prefix = f.read(8)
    if len(prefix) != 8 or prefix[:4] != bytes((118,47,49,1)):
        raise ValueError("Invalid OpenEXR header")
    flags = int.from_bytes(prefix[4:], "little")
    if flags & (0x200 | 0x800 | 0x1000):
        raise ValueError("Only single-part flat scanline EXR is supported")
    try:
        with exr.File(str(path), header_only=True) as f:
            if len(f.parts) != 1:
                raise ValueError("Only a single EXR part is supported")
            h = f.header()
            if h["type"] != exr.scanlineimage:
                raise ValueError("Only flat scanline EXR is supported")
            lo, hi = h["dataWindow"]
            dlo, dhi = h["displayWindow"]
            if np.any(lo != 0) or np.any(dlo != lo) or np.any(dhi != hi):
                raise ValueError("EXR data/display windows must coincide at origin")
            size = check_size(tuple(int(x)+1 for x in hi))
            channels = h["channels"]
            names = {c.name for c in channels}
            if names not in ({"Y"}, {"R","G","B"}, set("RGBA")) or any(c.xSampling != 1 or c.ySampling != 1 for c in channels):
                raise ValueError("EXR requires full-resolution Y, RGB or RGBA channels")
        with exr.File(str(path), separate_channels=True) as f:
            if len(f.parts) != 1 or set(f.channels()) != names:
                raise ValueError("EXR channels changed during read")
            planes = [f.channels()[c].pixels for c in ("Y" if names == {"Y"} else "RGB" + ("A" if "A" in names else ""))]
            if any(a.dtype not in (np.dtype("float16"), np.dtype("float32")) or a.shape != (size[1],size[0]) or not np.isfinite(a).all() for a in planes):
                raise ValueError("EXR requires finite HALF/FLOAT samples")
            result = planes[0] if len(planes)==1 else np.stack(planes,axis=2)
            return _validate_array(result.astype(np.float32))
    except RuntimeError as exc:
        raise ValueError("Unable to decode EXR: " + str(exc)) from exc


def load(path):
    """Read numeric samples without color conversion or alpha premultiplication."""
    path = Path(path)
    if path.suffix.lower() == ".exr":
        return _load_exr(path)
    if path.suffix.lower() == ".npy":
        return _validate_array(np.load(path, mmap_mode="r", allow_pickle=False))
    with path.open("rb") as stream:
        header = stream.read(29)
    if header.startswith(b"\x89PNG\r\n\x1a\n") and len(header) == 29:
        depth, color = header[24:26]
        if depth == 16 and color != 0:
            raise ValueError("16-bit multichannel PNG is not supported by this decoder; use uint16 NPY")
    with Image.open(path) as im:
        check_size(im.size)
        if header.startswith(b"\x89PNG\r\n\x1a\n") and header[24:26] == bytes((16, 0)) and im.info.get("transparency") is not None:
            raise ValueError("16-bit grayscale PNG with transparency requires explicit conversion to NPY")
        if im.mode in ("P", "1") or im.info.get("transparency") is not None:
            im = im.convert("RGBA")
        elif im.mode == "I" and im.format == "PNG" and header[24:26] == bytes((16, 0)):
            return _validate_array(np.asarray(im, dtype=np.uint16))
        elif im.mode not in ("L", "LA", "RGB", "RGBA", "I;16", "I;16L", "I;16B", "F"):
            raise ValueError(f"Unsupported numeric image mode: {im.mode}")
        # Pillow silently truncates high-bit-depth multichannel TIFF.
        if im.format == "TIFF" and im.mode in ("RGB", "RGBA", "LA"):
            if any(n > 8 for n in im.tag_v2.get(258, (8,))):
                raise ValueError("High precision multichannel TIFF requires conversion to NPY")
        return _validate_array(np.asarray(im))


def _extract(a, channel):
    if channel not in CHANNELS or len(channel) != 1:
        raise ValueError("Invalid channel; expected R, G, B or A")
    index = CHANNELS.index(channel)
    if a.ndim == 2 or a.shape[2] == 1:
        return a if a.ndim == 2 else a[..., 0]
    if a.shape[2] == 2:
        return a[..., 1 if channel == "A" else 0]
    if index == 3 and a.shape[2] == 3:
        return np.full(a.shape[:2], np.iinfo(a.dtype).max if a.dtype.kind == "u" else 1, dtype=a.dtype)
    return a[..., index]


def _normalized(a):
    out = a.astype(np.float32)
    if a.dtype.kind == "u":
        out /= np.iinfo(a.dtype).max
    return out


def _quantize(a, dtype):
    if not np.isfinite(a).all():
        raise ValueError("Input contains non-finite values")
    if dtype.kind == "f":
        return a
    if a.min() < 0 or a.max() > 1:
        raise ValueError("Values outside [0,1]; use f32 output or explicit preprocessing")
    return np.rint(a * np.iinfo(dtype).max).astype(dtype)


def target_size(slots):
    """Largest source by area; never retain multiple decoded images."""
    dims = []
    for s in slots:
        if s.path is not None:
            a = load(s.path)
            dims.append((a.shape[1], a.shape[0]))
            del a
    if not dims:
        raise ValueError("Specify dimensions for constant-only jobs")
    return max(dims, key=lambda d: d[0] * d[1])


def pack(slots, size=None, precision="u8"):
    if len(slots) != 4 or precision not in DTYPES:
        raise ValueError("Expected four slots and precision u8, u16 or f32")
    for s in slots:
        if not isinstance(s, Slot) or s.channel not in tuple(CHANNELS) or type(s.invert) is not bool:
            raise ValueError("Invalid slot")
        if s.path is not None and s.value is not None:
            raise ValueError("Slot cannot specify both path and constant")
    if size is None:
        size = target_size(slots)
    w, h = check_size(size)
    dtype = DTYPES[precision]
    result = np.empty((h, w, 4), dtype=dtype)
    # Extract first; resize one scalar plane, never resize alpha-associated RGB.
    for i, s in enumerate(slots):
        if s.path is not None:
            values = _normalized(_extract(load(s.path), s.channel))
            if not np.isfinite(values).all():
                raise ValueError("Input contains non-finite values")
            if values.shape != (h, w):
                values = np.asarray(Image.fromarray(values).resize((w, h), Image.Resampling.BOX))
        else:
            value = s.value if s.value is not None else float(i == 3)
            if not isinstance(value, (int, float)) or isinstance(value, bool):
                raise ValueError("Constant must be numeric")
            values = np.full((h, w), value, dtype=np.float32)
        if s.invert:
            values = 1.0 - values
        result[..., i] = _quantize(values, dtype)
    return result


def save(path, data):
    """Publish a complete file without clobbering any existing name."""
    path = Path(path)
    _validate_array(data)
    if path.suffix.lower() == ".png" and not (data.dtype == np.uint8 or
            (data.dtype == np.uint16 and data.ndim == 2)):
        raise ValueError("PNG supports uint8 or single-channel uint16 here; use .npy for high-precision RGBA")
    if path.suffix.lower() == ".exr":
        if data.dtype != np.float32 or not np.isfinite(data).all() or (data.ndim == 3 and data.shape[2] not in (3,4)):
            raise ValueError("EXR output requires finite float32 Y/RGB/RGBA")
        exr = _exr_module()
        fd, temp = tempfile.mkstemp(prefix=".texture-",suffix=".exr",dir=path.parent)
        os.close(fd)
        try:
            name = "Y" if data.ndim == 2 else "RGB" if data.shape[2] == 3 else "RGBA"
            exr.File({"compression":exr.ZIP_COMPRESSION,"type":exr.scanlineimage},
                     {name:np.ascontiguousarray(data)}).write(temp)
            with open(temp,"rb") as stream:
                os.fsync(stream.fileno())
            os.link(temp,path)
        except RuntimeError as exc:
            raise ValueError("Unable to encode EXR: " + str(exc)) from exc
        finally:
            os.unlink(temp)
        return
    if path.suffix.lower() not in (".png", ".npy"):
        raise ValueError("Output must be .png, .npy or .exr")
    fd, temp = tempfile.mkstemp(prefix=".texture-", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as stream:
            if path.suffix.lower() == ".npy":
                np.save(stream, data, allow_pickle=False)
            else:
                Image.fromarray(data).save(stream, format="PNG")
            stream.flush()
            os.fsync(stream.fileno())
        os.link(temp, path)  # no overwrite, including symlinks; same directory
    finally:
        os.unlink(temp)


def inspect(data):
    _validate_array(data)
    if data.dtype.kind == "f" and not np.isfinite(data).all():
        raise ValueError("Input contains non-finite values")
    planes = [_extract(data, c) for c in CHANNELS]
    return {"size": [data.shape[1], data.shape[0]], "dtype": str(data.dtype),
            "uniform": {c: bool(np.all(a == a[0, 0])) for c, a in zip(CHANNELS, planes)},
            "range": {c: [float(a.min()), float(a.max())] for c, a in zip(CHANNELS, planes)}}


def unpack(data, prefix, channels=None, preset=None):
    """Extract selected channels; by default skip uniform ones. Refuse collisions."""
    _validate_array(data)
    if data.dtype.kind == "f" and not np.isfinite(data).all():
        raise ValueError("Input contains non-finite values")
    prefix = Path(prefix)
    if preset is not None and preset not in PRESETS:
        raise ValueError("Unknown preset")
    if channels is None:
        channels = "".join(c for c, uniform in inspect(data)["uniform"].items() if not uniform)
    if any(c not in CHANNELS for c in channels) or len(set(channels)) != len(channels):
        raise ValueError("Invalid or duplicate output channels")
    suffix = ".npy" if data.dtype.kind == "f" else ".png"
    labels = PRESETS.get(preset, tuple(CHANNELS))
    paths = [prefix.with_name(prefix.name + "_" + labels[CHANNELS.index(c)] + suffix) for c in channels]
    for path in paths:
        if os.path.lexists(path):
            raise FileExistsError(path)
    # Each file is published atomically; a multi-file operation is not transactional.
    for c, path in zip(channels, paths):
        plane = _extract(data, c)
        if plane.dtype != data.dtype:
            plane = _quantize(plane, data.dtype)
        save(path, plane)
    return paths


MATERIAL_PRESETS = ("ORM", "MRA", "Unity-HDRP", "Unity-URP")


def convert_preset(data, source, target):
    """Reorder standard PBR layouts without resampling or quantization."""
    _validate_array(data)
    if source not in MATERIAL_PRESETS or target not in MATERIAL_PRESETS:
        raise ValueError("Expected standard material packing presets")
    required = 4 if source.startswith("Unity-") else 3
    if data.ndim != 3 or data.shape[2] < required:
        raise ValueError(f"{source} requires at least {required} channels")
    if data.dtype.kind == "f" and not np.isfinite(data).all():
        raise ValueError("Input contains non-finite values")
    one = np.iinfo(data.dtype).max if data.dtype.kind == "u" else 1.0
    # Smoothness is complementary to roughness; preserve integer precision.
    fields = {}
    for i, label in enumerate(PRESETS[source]):
        if label == "Smoothness":
            fields["Roughness"] = one - data[..., i]
        elif not label.startswith("Unused"):
            fields[label] = data[..., i]
    out = np.empty((*data.shape[:2], 4), dtype=data.dtype)
    for i, label in enumerate(PRESETS[target]):
        if label == "Smoothness":
            out[..., i] = one - fields["Roughness"]
        elif label in fields:
            out[..., i] = fields[label]
        else:
            out[..., i] = one if label in ("AO", "Detail") or i == 3 else 0
    return out


def job(path):
    path = Path(path)
    config = json.loads(path.read_text())
    if not isinstance(config, dict) or not isinstance(config.get("slots"), dict) or set(config["slots"]) - set(CHANNELS):
        raise ValueError("Job requires a slots object keyed by RGBA")
    slots = []
    for c in CHANNELS:
        spec = dict(config["slots"].get(c, {}))
        if spec.get("path") is not None:
            spec["path"] = path.parent / spec["path"]
        slots.append(Slot(**spec))
    data = pack(slots, size=config.get("size"), precision=config.get("precision", "u8"))
    output = path.parent / config["output"]
    save(output, data)
    return {"output": str(output), **inspect(data)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    subs = parser.add_subparsers(dest="command", required=True)
    subs.add_parser("pack").add_argument("job", type=Path)
    subs.add_parser("inspect").add_argument("input", type=Path)
    split = subs.add_parser("unpack")
    split.add_argument("input", type=Path)
    split.add_argument("prefix", type=Path)
    split.add_argument("--channels")
    split.add_argument("--preset", choices=PRESETS)
    convert = subs.add_parser("convert", help="Convert PBR channel conventions")
    convert.add_argument("input", type=Path)
    convert.add_argument("output", type=Path)
    convert.add_argument("--from", dest="source", required=True, choices=MATERIAL_PRESETS)
    convert.add_argument("--to", dest="target", required=True, choices=MATERIAL_PRESETS)
    args = parser.parse_args()
    try:
        if args.command == "pack":
            result = job(args.job)
        elif args.command == "inspect":
            result = inspect(load(args.input))
        elif args.command == "convert":
            data = convert_preset(load(args.input), args.source, args.target)
            save(args.output, data)
            result = {"output": str(args.output), **inspect(data)}
        else:
            result = {"outputs": [str(p) for p in unpack(load(args.input), args.prefix, args.channels, args.preset)]}
        print(json.dumps({"status": "ok", **result}, allow_nan=False))
        return 0
    except (OSError, ValueError, TypeError, KeyError, OverflowError, EOFError) as error:
        code = "output_exists" if isinstance(error, FileExistsError) else "invalid_job" if isinstance(error, (ValueError, TypeError, KeyError, OverflowError, EOFError)) else "io_error"
        print(json.dumps({"status": "error", "error": code, "message": str(error)}))
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
