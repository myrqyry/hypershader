#!/usr/bin/env python3
"""Stable half-angle reconstruction for sign-invariant sampling axes."""
import math
import random
from pathlib import Path

def axis(a,b):
    r=math.hypot(a,b)
    if r==0:
        return 1.,0.
    major=math.sqrt(.5*(1+abs(a)/r))
    minor=.5*(b/r)/major
    return (major,minor) if a>=0 else (minor,major)

rng=random.Random(81)
worst=0.
for i in range(30000):
    scale=10**rng.uniform(-10,3)
    a,b=rng.uniform(-1,1)*scale,rng.uniform(-1,1)*scale
    x,y=axis(a,b)
    t=.5*math.atan2(b,a)
    # Axes are undirected; compare outer products, not signed components.
    err=max(abs(x*x-math.cos(t)**2),abs(y*y-math.sin(t)**2),abs(x*y-math.cos(t)*math.sin(t)))
    worst=max(worst,err)
    assert err<1e-12 and abs(x*x+y*y-1)<1e-12
for a,b in [(0,0),(1,0),(-1,0),(0,1),(0,-1),(-1,1e-14),(-1,-1e-14)]:
    x,y=axis(a,b)
    assert abs(x*x+y*y-1)<1e-12
    assert all(math.isfinite(v) for v in (x,y))
root=Path(__file__).resolve().parents[1]/"data/shaders/root"
for name in ["cel_tensor_flow","latent_skip_bridge"]:
    shader=(root/f"filter.{name}.effect").read_text()
    assert "atan2(" not in shader, name
    assert "tensorAxis(" in shader, name
flow=(root/"filter.cel_tensor_flow.effect").read_text()
assert "dot(da,da)" in flow and "length(a.rgb-src.rgb)" not in flow
print(f"TENSOR_AXIS cases=30000 max_projector_error={worst:.3g} PASS=1")
