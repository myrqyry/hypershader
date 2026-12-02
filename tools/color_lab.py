#!/usr/bin/env python3
"""Explicit offline HDR color, image quality, gradients and aligned residuals.

Numeric RGB is straight/unassociated; reference white is explicit. No ICC
profile inference, tone mapping, temporal alignment or OBS-thread readback.
"""
from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import numpy as np
from PIL import Image
import texture_packing as tp

SPACES = ("srgb", "linear709", "scrgb", "pq2020", "linear2020")
LUMA709 = np.array([.2126, .7152, .0722], dtype=np.float64)
# D65 linear BT.2020 RGB -> linear BT.709 RGB, via XYZ.
REC2020_TO_709 = np.array([
    [1.660491002, -.587641139, -.072849863],
    [-.124550475, 1.132899897, -.008349422],
    [-.018150763, -.100578898, 1.118729661],
], dtype=np.float64)
# SMPTE ST 2084 constants. Input/output luminance in cd/m^2.
_M1, _M2 = 2610/16384, 2523/32
_C1, _C2, _C3 = 3424/4096, 2413/128, 2392/128


def _finite(x):
    x = np.asarray(x, dtype=np.float64)
    if not np.isfinite(x).all():
        raise ValueError("Non-finite color values")
    return x


def _bounded(x, low, high):
    x = _finite(x)
    if np.any(x < low) or np.any(x > high):
        raise ValueError(f"Expected samples in [{low}, {high}]")
    return x


def _positive(value, label):
    value = float(value)
    if not math.isfinite(value) or value <= 0:
        raise ValueError(f"{label} must be finite and positive")
    return value


def srgb_to_linear(x):
    x = _bounded(x, 0., 1.)
    return np.where(x <= .04045, x/12.92, ((x+.055)/1.055)**2.4)


def linear_to_srgb(x):
    x = _bounded(x, 0., 1.)
    return np.where(x <= .0031308, 12.92*x, 1.055*x**(1/2.4)-.055)


def nits_to_pq(nits):
    x = (_bounded(nits, 0., 10000.)/10000.)**_M1
    return ((_C1+_C2*x)/(1+_C3*x))**_M2


def pq_to_nits(pq):
    x = _bounded(pq, 0., 1.)**(1/_M2)
    return 10000.*(np.maximum(x-_C1, 0)/(_C2-_C3*x))**(1/_M1)


def _rgb(data):
    a = tp._validate_array(np.asarray(data))
    if a.ndim != 3 or a.shape[2] not in (3,4):
        raise ValueError("Expected HxWxRGB/RGBA")
    out = a.astype(np.float64)
    if a.dtype.kind == "u":
        out /= np.iinfo(a.dtype).max
    if not np.isfinite(out).all():
        raise ValueError("Non-finite color values")
    if out.shape[2] == 4:
        _bounded(out[...,3],0,1)
    return out


def to_nits709(data, space, white_nits=203.):
    """Straight RGB in a declared encoding -> absolute linear Rec.709 RGB.

    Out-of-gamut/signed values are retained. scRGB uses 80 nits per unit;
    linear709/2020 and sRGB use the caller's reference white. PQ uses
    absolute ST 2084, not relative white. Alpha is not converted.
    """
    white = _positive(white_nits,"Reference white")
    rgb = _rgb(data)[...,:3]
    if space == "srgb":
        return srgb_to_linear(rgb)*white
    if space == "linear709":
        return rgb*white
    if space == "scrgb":
        return rgb*80.
    if space == "pq2020":
        return pq_to_nits(rgb) @ REC2020_TO_709.T
    if space == "linear2020":
        return (rgb @ REC2020_TO_709.T)*white
    raise ValueError("Unknown input color space")


def _ssim(a,b):
    # Separable 11-tap Gaussian (sigma 1.5), symmetric edge extension.
    # Pure NumPy keeps the offline gate independent of optional native
    # SciPy builds and their NumPy ABI.
    weights=np.exp(-.5*(np.arange(-5,6,dtype=np.float64)/1.5)**2)
    weights/=weights.sum()
    def g(x):
        for axis in (0,1):
            pads=[(0,0),(0,0)];pads[axis]=(5,5)
            padded=np.pad(x,pads,mode="symmetric")
            result=np.zeros_like(x)
            for i,w in enumerate(weights):
                sample=[slice(None),slice(None)]
                sample[axis]=slice(i,i+x.shape[axis])
                result+=padded[tuple(sample)]*w
            x=result
        return x
    ma,mb=g(a),g(b)
    va,vb=np.maximum(g(a*a)-ma*ma,0),np.maximum(g(b*b)-mb*mb,0)
    cov=g(a*b)-ma*mb
    value=((2*ma*mb+.01**2)*(2*cov+.03**2))/((ma*ma+mb*mb+.01**2)*(va+vb+.03**2))
    return float(np.clip(value,-1,1).mean())


def compare(reference, candidate, space, white_nits=203., peak_nits=1000.):
    """Numeric RGB error in nits and PQ-domain local luminance SSIM.

    SSIM is a supplementary metric, not HDR VMAF or a guarantee of
    perceptual equivalence. Explicit peak applies only to RGB PSNR.
    """
    peak = _positive(peak_nits,"PSNR peak")
    a,b = _rgb(reference),_rgb(candidate)
    if a.shape != b.shape:
        raise ValueError("Compare requires aligned equal-sized arrays with matching channel counts")
    an,bn = to_nits709(reference,space,white_nits),to_nits709(candidate,space,white_nits)
    d = an-bn
    mse=float(np.mean(d*d))
    al,bl = an@LUMA709,bn@LUMA709
    clipped = int(np.count_nonzero((al<0)|(al>10000)|(bl<0)|(bl>10000)))
    result = dict(exact_numeric=bool(np.array_equal(a,b)),
                  max_rgb_error_nits=float(np.max(np.abs(d))),
                  mean_rgb_error_nits=float(np.mean(np.abs(d))),
                  rmse_rgb_nits=math.sqrt(mse),
                  psnr_db=None if mse==0 else 20*math.log10(peak/math.sqrt(mse)),
                  psnr_peak_nits=peak,
                  pq_luma_ssim=_ssim(nits_to_pq(np.clip(al,0,10000)),nits_to_pq(np.clip(bl,0,10000))),
                  pq_luma_clipped_pixels=clipped,
                  max_alpha_error=None if a.shape[2]==3 else float(np.max(np.abs(a[...,3]-b[...,3]))))
    return result


_HIST_EDGES = np.array([-np.inf,0.,1.,10.,80.,203.,400.,1000.,4000.,10000.,np.inf])


def diagnostics(data, space, white_nits=203.):
    white=_positive(white_nits,"Reference white")
    rgb=to_nits709(data,space,white)
    luma=rgb@LUMA709
    counts,_=np.histogram(luma,_HIST_EDGES)
    return dict(space=space,reference_white_nits=white,
                peak_luminance_nits=float(luma.max()), mean_luminance_nits=float(luma.mean()),
                above_reference_white_pixels=int(np.count_nonzero(luma>white+1e-8)),
                negative_rgb_pixels=int(np.count_nonzero(np.any(rgb < -1e-8,axis=2))),
                above_reference_rgb_pixels=int(np.count_nonzero(np.any(rgb > white+1e-8,axis=2))),
                histogram_edges_nits=[None if not np.isfinite(x) else float(x) for x in _HIST_EDGES],
                histogram_counts=counts.tolist())


def false_color(data, space, white_nits=203.):
    """Opaque SDR diagnostic preview, not tone-mapped HDR source pixels.

    Magenta marks negative Rec.709 components. Other colors indicate
    relative luminance bands: <1%, <18%, <100%, <2x, <5x, >=5x white.
    """
    white=_positive(white_nits,"Reference white")
    rgb=to_nits709(data,space,white)
    luma=rgb@LUMA709/white
    idx=np.searchsorted([.01,.18,1.,2.,5.],luma,side="right")
    palette=np.array([[20,20,28,255],[36,90,220,255],[40,190,116,255],
                      [247,218,60,255],[247,111,42,255],[225,34,40,255]],np.uint8)
    out=palette[idx]
    out[np.any(rgb< -1e-8,axis=2)]=[255,0,255,255]
    return out


def matched_residual(base, guide, processed, strength=1., max_delta=None):
    """Reconstruct an aligned low-res RGB correction over native detail.

    All arrays must be straight, linear float32 in the same units/primaries.
    Guide/processed are the corresponding low-res input/output. Caller
    supplies alignment and same-frame identity; this is NOT a temporal or
    depth-aware model and never silently aligns or clamps HDR RGB.
    """
    arrays=[np.asarray(x) for x in (base,guide,processed)]
    if any(x.dtype != np.float32 for x in arrays):
        raise ValueError("Residual requires linear float32 inputs")
    a,g,p=map(_rgb,arrays)
    if g.shape!=p.shape or g.shape[2]!=3 or g.shape[0]>a.shape[0] or g.shape[1]>a.shape[1]:
        raise ValueError("Guide/output must be aligned RGB at equal, no larger dimensions")
    strength=float(_bounded(strength,0,1))
    delta=(p-g).astype(np.float32)
    if not np.isfinite(delta).all():
        raise ValueError("Non-finite correction")
    if max_delta is not None:
        cap=_positive(max_delta,"Correction limit")
        delta=np.clip(delta,-cap,cap)
    out=arrays[0].copy()
    for i in range(3):
        correction=np.asarray(Image.fromarray(delta[...,i]).resize(
            (a.shape[1],a.shape[0]),Image.Resampling.BILINEAR),dtype=np.float32)
        out[...,i]+=correction*strength
    if not np.isfinite(out).all():
        raise ValueError("Non-finite residual output")
    return out


def gradient(stops, size):
    """Horizontal HDR RGBA texture: independently interpolate linear RGB,
    intensity and alpha, multiply RGB by intensity; alpha unassociated."""
    w,h=tp.check_size(size)
    if not isinstance(stops,list) or not 2<=len(stops)<=256:
        raise ValueError("Expected 2–256 gradient stops")
    pos=[]; colors=[]; gain=[]; alpha=[]
    for stop in stops:
        if set(stop)!={"position","rgb","intensity","alpha"}:
            raise ValueError("Stop requires position, rgb, intensity, alpha")
        pos.append(float(_bounded(stop["position"],0,1)))
        color=_bounded(stop["rgb"],0,1)
        if color.shape!=(3,):
            raise ValueError("Expected three linear RGB components")
        colors.append(color)
        gain.append(float(_bounded(stop["intensity"],0,65504)))
        alpha.append(float(_bounded(stop["alpha"],0,1)))
    if pos[0]!=0 or pos[-1]!=1 or np.any(np.diff(pos)<=0):
        raise ValueError("Strictly increasing stops must span positions 0 and 1")
    x=np.linspace(0,1,w)
    out=np.empty((h,w,4),np.float32)
    scale=np.interp(x,pos,gain)
    for i in range(3):
        out[...,i]=np.interp(x,pos,np.asarray(colors)[:,i])*scale
    out[...,3]=np.interp(x,pos,alpha)
    return out


FACE_AXES={"px":(1,0,0),"nx":(-1,0,0),"py":(0,1,0),"ny":(0,-1,0),"pz":(0,0,1),"nz":(0,0,-1)}


def cubemap_face(data, face, size):
    """Direction-sampled equirectangular map; +Y up, longitude 0 = +X,
    increasing longitude toward +Z. Top-origin cube faces in documented
    convention. Bilinear longitude wrap, clamped latitude, no color conversion."""
    a=tp._validate_array(np.asarray(data))
    if a.dtype!=np.float32 or a.ndim!=3 or a.shape[2] not in (3,4) or a.shape[1]!=2*a.shape[0] or not np.isfinite(a).all():
        raise ValueError("Expected finite 2:1 float32 RGB/RGBA equirectangular map")
    if face not in FACE_AXES or type(size) is not int or not 1<=size<=2048:
        raise ValueError("Invalid face or face size (1–2048)")
    out=np.empty((size,size,a.shape[2]),np.float32)
    q=(np.arange(size,dtype=np.float64)+.5)*2/size-1
    h,w=a.shape[:2]
    north,south=a[0].mean(axis=0,dtype=np.float64),a[-1].mean(axis=0,dtype=np.float64)
    # Limit transient allocation to 32 scanlines, independently of face size.
    for start in range(0,size,32):
        u,v=np.broadcast_arrays(q[None,:],q[start:start+32,None])
        one=np.ones_like(u)
        dirs={"px":(one,-v,-u),"nx":(-one,-v,u),
              "py":(u,one,v),"ny":(u,-one,-v),
              "pz":(u,-v,one),"nz":(-u,-v,-one)}
        x,y,z=dirs[face]
        norm=np.sqrt(x*x+y*y+z*z)
        sx=(np.arctan2(z,x)/(2*np.pi)+.5)*w-.5
        sy_raw=(.5-np.arcsin(np.clip(y/norm,-1,1))/np.pi)*h-.5
        sy=np.clip(sy_raw,0,h-1)
        ix=np.floor(sx).astype(np.int32); iy=np.floor(sy).astype(np.int32)
        fx=(sx-ix)[...,None]; fy=(sy-iy)[...,None]
        top=a[iy,ix%w]*(1-fx)+a[iy,(ix+1)%w]*fx
        bot=a[np.minimum(iy+1,h-1),ix%w]*(1-fx)+a[np.minimum(iy+1,h-1),(ix+1)%w]*fx
        result=top*(1-fy)+bot*fy
        # Longitude is undefined at either pole. Blend the boundary row
        # toward its longitude average over the unsampled half-pixel cap.
        n=np.clip(-2*sy_raw,0,1)[...,None]
        s=np.clip(2*(sy_raw-h+1),0,1)[...,None]
        out[start:start+len(u)]=result*(1-n-s)+north*n+south*s
    return out


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    cmds=parser.add_subparsers(dest="command",required=True)
    def color_options(p):
        p.add_argument("--space",choices=SPACES,required=True)
        p.add_argument("--white-nits",type=float,default=203.)
    p=cmds.add_parser("compare");p.add_argument("reference",type=Path);p.add_argument("candidate",type=Path)
    color_options(p);p.add_argument("--peak-nits",type=float,default=1000.)
    p.add_argument("--max-error-nits",type=float);p.add_argument("--min-ssim",type=float)
    p=cmds.add_parser("inspect");p.add_argument("input",type=Path);color_options(p)
    p.add_argument("--false-color",type=Path)
    p=cmds.add_parser("gradient");p.add_argument("stops",type=Path);p.add_argument("output",type=Path)
    p.add_argument("--size",nargs=2,type=int,required=True)
    p=cmds.add_parser("residual");p.add_argument("base",type=Path);p.add_argument("guide",type=Path)
    p.add_argument("processed",type=Path);p.add_argument("output",type=Path)
    p.add_argument("--strength",type=float,default=1.);p.add_argument("--max-delta",type=float)
    p=cmds.add_parser("cubemap");p.add_argument("input",type=Path);p.add_argument("prefix",type=Path)
    p.add_argument("--size",type=int,required=True);p.add_argument("--format",choices=["npy","exr"],default="npy")
    args=parser.parse_args()
    try:
        result={}
        status=0
        if args.command=="compare":
            result=compare(tp.load(args.reference),tp.load(args.candidate),args.space,args.white_nits,args.peak_nits)
            if args.max_error_nits is not None:
                cap=float(_bounded(args.max_error_nits,0,np.finfo(float).max))
                status |= int(result["max_rgb_error_nits"]>cap)
            if args.min_ssim is not None:
                limit=float(_bounded(args.min_ssim,-1,1))
                status |= int(result["pq_luma_ssim"]<limit)
            result["pass"]=not status
        elif args.command=="inspect":
            a=tp.load(args.input);result=diagnostics(a,args.space,args.white_nits)
            if args.false_color:
                tp.save(args.false_color,false_color(a,args.space,args.white_nits))
                result["false_color"]=str(args.false_color)
        elif args.command=="gradient":
            a=gradient(json.loads(args.stops.read_text()),args.size)
            tp.save(args.output,a);result={"output":str(args.output),**tp.inspect(a)}
        elif args.command=="residual":
            a=matched_residual(tp.load(args.base),tp.load(args.guide),tp.load(args.processed),
                               args.strength,args.max_delta)
            tp.save(args.output,a);result={"output":str(args.output),**tp.inspect(a)}
        else:
            a=tp.load(args.input)
            paths={f:args.prefix.with_name(args.prefix.name+"_"+f+"."+args.format) for f in FACE_AXES}
            if any(os.path.lexists(p) for p in paths.values()):
                raise FileExistsError("A cubemap face already exists")
            for f,path in paths.items():
                tp.save(path,cubemap_face(a,f,args.size))
            result={"outputs":{k:str(v) for k,v in paths.items()}}
        print(json.dumps({"status":"ok",**result},allow_nan=False))
        return status
    except (OSError,ValueError,TypeError,KeyError,RuntimeError,OverflowError) as exc:
        print(json.dumps({"status":"error","message":str(exc)}))
        return 2


if __name__=="__main__":
    raise SystemExit(main())
