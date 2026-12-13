#!/usr/bin/env python3
"""Bounded discrete harmonic reconstruction of two-sided cubic curves.

Offline CPU solver. Fixed raster color constraints, Neumann outer walls,
matrix-free diagonally preconditioned conjugate gradients.
"""
from __future__ import annotations

import math
import numpy as np
import diffusion_curves as dc

MAX_PIXELS = 512 * 512
MAX_AXIS = 1024
MAX_WORK = 384 * 1024 * 1024  # pixel-iterations
DEFAULT_TOLERANCE = 1e-7
DEFAULT_ITERATIONS = 2500


def check_size(w, h):
    if type(w) is not int or type(h) is not int or not (
        2 <= w <= MAX_AXIS and 2 <= h <= MAX_AXIS and w*h <= MAX_PIXELS
    ):
        raise ValueError("harmonic canvas exceeds solver budget (262144 pixels, axis <=1024)")


def rasterize(doc, w, h, cancel=None):
    """Rasterize opposite-side Dirichlet samples; closest sample wins ties by input order."""
    doc = dc.validate(doc)
    check_size(w, h)
    fixed = np.zeros((h, w), bool)
    colors = np.zeros((h, w, 3), np.float64)
    best = np.full((h, w), np.inf)
    for curve in doc["curves"]:
        if cancel and cancel():
            raise ValueError("harmonic solve cancelled")
        points = np.asarray(curve["points"], dtype=float)*[w,h]
        a,b,c,d = points
        length = np.linalg.norm(np.diff(points,axis=0),axis=1).sum()
        # At most a quarter pixel per sample in control-polygon arc length.
        count = max(8, math.ceil(12*length))
        t = np.linspace(0,1,count+1)
        u = 1-t
        pos = u[:,None]**3*a+3*(u*u*t)[:,None]*b+3*(u*t*t)[:,None]*c+t[:,None]**3*d
        tangent = 3*(u*u)[:,None]*(b-a)+6*(u*t)[:,None]*(c-b)+3*(t*t)[:,None]*(d-c)
        norm = np.linalg.norm(tangent,axis=1)
        # Degenerate endpoint derivatives: use a sampled secant.
        secant = np.gradient(pos,axis=0)
        tangent[norm<1e-10] = secant[norm<1e-10]
        norm = np.linalg.norm(tangent,axis=1)
        normal = np.stack((-tangent[:,1],tangent[:,0]),axis=1)/np.maximum(norm[:,None],1e-10)
        for side,sign in (("left",1),("right",-1)):
            # Pixel-center positions are x+.5,y+.5. Offset both colors
            # to opposite sides, never clamp a sample across an outer wall.
            q = pos+sign*.8*normal
            ix = np.floor(q[:,0]).astype(int)
            iy = np.floor(q[:,1]).astype(int)
            valid = (ix>=0)&(ix<w)&(iy>=0)&(iy<h)&(norm>=1e-10)
            ramp = np.asarray(curve[side])
            rgb = (1-t[:,None])*ramp[0]+t[:,None]*ramp[1]
            dist = (q[:,0]-ix-.5)**2+(q[:,1]-iy-.5)**2
            for i in np.flatnonzero(valid):
                x,y = ix[i],iy[i]
                if dist[i]<best[y,x]:
                    best[y,x]=dist[i]
                    fixed[y,x]=True
                    colors[y,x]=rgb[i]
    if not fixed.any():
        raise ValueError("no rasterizable curve constraints at this resolution")
    return fixed,colors


def laplace(x, degree):
    result = degree*x
    result[1:] -= x[:-1]
    result[:-1] -= x[1:]
    result[:,1:] -= x[:,:-1]
    result[:,:-1] -= x[:,1:]
    return result


def solve(fixed, colors, tolerance=DEFAULT_TOLERANCE, max_iterations=DEFAULT_ITERATIONS, cancel=None):
    """Solve Lx=0 at free cells with exact fixed values; reject nonconvergence."""
    fixed=np.asarray(fixed)
    colors=np.asarray(colors,dtype=np.float64)
    if fixed.ndim!=2 or fixed.dtype!=np.bool_ or colors.shape!=(*fixed.shape,3):
        raise ValueError("expected Boolean constraint mask and RGB color field")
    h,w=fixed.shape
    check_size(w,h)
    dc.number(tolerance,1e-12,1e-3)
    if type(max_iterations) is not int or not 1<=max_iterations<=10000:
        raise ValueError("invalid iteration limit")
    if not fixed.any() or not np.isfinite(colors[fixed]).all() or np.any(colors[fixed]<0) or np.any(colors[fixed]>1):
        raise ValueError("expected finite fixed colors in [0,1]")
    limit=min(max_iterations,MAX_WORK//(w*h))
    degree=np.full((h,w,1),4.,dtype=np.float64)
    degree[0]-=1;degree[-1]-=1;degree[:,0]-=1;degree[:,-1]-=1
    x=np.empty_like(colors)
    x[:]=np.mean(colors[fixed],axis=0)
    x[fixed]=colors[fixed]
    def residual():
        r=-laplace(x,degree)
        r[fixed]=0
        return r
    def norm(r):
        return np.max(np.abs(r),axis=(0,1))
    def dot(a,b):
        return np.einsum("ijk,ijk->k",a,b)
    r=residual()
    error=norm(r)
    iteration=0
    p=r/degree
    rz=dot(r,p)
    while error.max()>tolerance and iteration<limit:
        if cancel and cancel():
            raise ValueError("harmonic solve cancelled")
        active=error>tolerance
        p[:,:,~active]=0
        ap=laplace(p,degree)
        ap[fixed]=0
        denom=dot(p,ap)
        if np.any(active&((denom<=0)|~np.isfinite(denom))):
            raise ValueError("harmonic solve failed to converge (nonpositive search curvature)")
        alpha=np.divide(rz,denom,out=np.zeros(3),where=active)
        x+=p*alpha
        r-=ap*alpha
        iteration+=1
        error=norm(r)
        if error.max()<=tolerance:
            # Certify using the original stencil rather than recursive residual.
            r=residual();error=norm(r)
            p=r/degree;rz=dot(r,p)
            continue
        z=r/degree
        new=dot(r,z)
        beta=np.divide(new,rz,out=np.zeros(3),where=active&(rz>0))
        p=z+p*beta
        rz=new
    error=float(norm(residual()).max())
    if not math.isfinite(error) or error>tolerance:
        raise ValueError(f"harmonic solve did not converge: residual {error:.3g}, iterations {iteration}/{limit}")
    if not np.isfinite(x).all():
        raise ValueError("nonfinite harmonic solution")
    return x,{"iterations":iteration,"residual":error,"fixed":int(fixed.sum()),"pixels":w*h}


def render(doc,w,h,tolerance=DEFAULT_TOLERANCE,max_iterations=DEFAULT_ITERATIONS,cancel=None):
    doc=dc.validate(doc)
    check_size(w,h)
    aspect=doc["aspect"]
    fw=max(2,min(w,round(h*aspect)))
    fh=max(2,min(h,round(w/aspect)))
    fixed,colors=rasterize(doc,fw,fh,cancel)
    field,stats=solve(fixed,colors,tolerance,max_iterations,cancel)
    out=np.zeros((h,w,3),np.uint8)
    y,x=(h-fh)//2,(w-fw)//2
    out[y:y+fh,x:x+fw]=np.rint(np.clip(field,0,1)*255).astype(np.uint8)
    return out,stats
