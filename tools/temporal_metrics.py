"""Offline paired-frame temporal diagnostics; translation-only, not optical flow.

Inspired by URTI's separate alignment and temporal stability measurements.
Input RGB values are normalized display-code values, not linear radiance.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def estimate_translation(previous, current):
    """Return (dy, dx) or None for weak/ambiguous translation evidence."""
    a, b = np.asarray(previous, dtype=float), np.asarray(current, dtype=float)
    if a.shape != b.shape or a.ndim not in (2, 3) or min(a.shape[:2]) < 8:
        raise ValueError("matching 2D or RGB frames required")
    if not np.isfinite(a).all() or not np.isfinite(b).all():
        raise ValueError("non-finite frame")
    if a.ndim == 3:
        a, b = a.mean(axis=-1), b.mean(axis=-1)
    if min(a.std(), b.std()) < 1e-6:
        return None
    h, w = a.shape
    window = np.outer(np.hanning(h), np.hanning(w))
    fa = np.fft.fft2((a - a.mean()) * window)
    fb = np.fft.fft2((b - b.mean()) * window)
    cross = fb * fa.conj()
    corr = np.fft.ifft2(cross / np.maximum(abs(cross), 1e-12)).real
    y, x = np.unravel_index(corr.argmax(), corr.shape)
    peak = corr[y, x]
    competing = corr.copy()
    competing[np.ix_((y + np.arange(-2, 3)) % h, (x + np.arange(-2, 3)) % w)] = -np.inf
    # Conservative heuristic: ambiguity is missing evidence, not zero motion.
    if peak < .1 or peak < 1.5 * competing.max():
        return None

    def refine(lo, center, hi):
        denominator = lo - 2 * center + hi
        return np.clip(.5 * (lo - hi) / denominator, -.5, .5) if denominator < -1e-12 else 0.

    dy = y + refine(corr[(y-1)%h, x], peak, corr[(y+1)%h, x])
    dx = x + refine(corr[y, (x-1)%w], peak, corr[y, (x+1)%w])
    return (float((dy + h/2) % h - h/2), float((dx + w/2) % w - w/2))


def aligned_pair(previous, current, dy, dx):
    """Compare current with bilinearly translated previous on valid overlap."""
    h, w = previous.shape[:2]
    yy, xx = np.mgrid[:h, :w].astype(float)
    sy, sx = yy - dy, xx - dx
    valid = (sy >= 0) & (sy <= h-1) & (sx >= 0) & (sx <= w-1)
    if valid.mean() < .5:
        raise ValueError("translation leaves less than 50% valid overlap")
    y0, x0 = np.floor(sy[valid]).astype(int), np.floor(sx[valid]).astype(int)
    y1, x1 = np.minimum(y0+1, h-1), np.minimum(x0+1, w-1)
    fy, fx = (sy[valid]-y0)[:, None], (sx[valid]-x0)[:, None]
    warped = ((1-fy)*((1-fx)*previous[y0,x0]+fx*previous[y0,x1])
              + fy*((1-fx)*previous[y1,x0]+fx*previous[y1,x1]))
    return warped, current[valid]


def measure(before, after, offsets=None):
    """Evaluate signed effect residuals, preserving chromatic and brightening effects."""
    before, after = np.asarray(before, dtype=float), np.asarray(after, dtype=float)
    if (before.shape != after.shape or before.ndim != 4 or before.shape[-1] != 3
            or len(before) < 2 or min(before.shape[1:3]) < 8
            or not np.isfinite(before).all() or not np.isfinite(after).all()
            or before.min() < 0 or after.min() < 0 or before.max() > 1 or after.max() > 1):
        raise ValueError("matching finite normalized RGB sequences required")
    if offsets is not None:
        offsets = np.asarray(offsets, dtype=float)
        if offsets.shape != (len(before), 2) or not np.isfinite(offsets).all():
            raise ValueError("one finite (dy, dx) offset per frame required")
    residual = after - before
    rows, follow = [], []
    for i in range(1, len(before)):
        motion = tuple(offsets[i]-offsets[i-1]) if offsets is not None else estimate_translation(before[i-1], before[i])
        row = {"frame": i, "motion_yx": motion, "aligned_change_mae": None, "follow": None}
        if motion is not None:
            dy, dx = motion
            p, c = aligned_pair(residual[i-1], residual[i], dy, dx)
            row["aligned_change_mae"] = float(np.abs(c-p).mean())
            movement = dy*dy + dx*dx
            if movement >= 1:
                effect_motion = estimate_translation(residual[i-1], residual[i])
                if effect_motion is not None:
                    row["follow"] = float((effect_motion[0]*dy+effect_motion[1]*dx)/movement)
                    follow.append(row["follow"])
        rows.append(row)
    aligned = [r["aligned_change_mae"] for r in rows if r["aligned_change_mae"] is not None]
    return {
        "frames": len(before),
        "motion_source": "known" if offsets is not None else "estimated_translation",
        "effect_mae": float(np.abs(residual).mean()),
        "unaligned_change_mae": float(np.abs(np.diff(residual, axis=0)).mean()),
        "aligned_change_mae": float(np.mean(aligned)) if aligned else None,
        "qualified_pairs": len(aligned),
        "total_pairs": len(rows),
        "median_follow": float(np.median(follow)) if follow else None,
        "follow_pairs": len(follow),
        "pairs": rows,
    }


def load_pairs(folder):
    def collect(prefix):
        files = {}
        for extension in ("png", "ppm"):
            for path in folder.glob(prefix+"_*."+extension):
                key = path.stem[len(prefix)+1:]
                if key in files:
                    raise ValueError("duplicate frame index")
                files[key] = path
        return files
    a, b = collect("before"), collect("after")
    if a.keys() != b.keys() or len(a) < 2 or not all(k.isdigit() for k in a):
        raise ValueError("matching numbered before/after PNG or PPM frames required")
    keys = sorted(a, key=int)
    if len({int(k) for k in keys}) != len(keys):
        raise ValueError("duplicate numeric frame indices")
    if any(int(b) != int(a)+1 for a, b in zip(keys, keys[1:])):
        raise ValueError("frame indices must be consecutive")
    def load(paths):
        result = []
        for k in keys:
            with Image.open(paths[k]) as image:
                result.append(np.asarray(image.convert("RGB"), dtype=float)/255)
        return np.stack(result)
    return load(a), load(b)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--offsets", type=Path, help="JSON array of absolute [dy, dx] fixture translations")
    args = parser.parse_args()
    before, after = load_pairs(args.folder)
    offsets = json.loads(args.offsets.read_text()) if args.offsets else None
    print(json.dumps(measure(before, after, offsets), indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
