#!/usr/bin/env python3
"""Check the angle-free, coherence-weighted Hessian projection."""
import math
import random
from pathlib import Path

def project(xx, xy, yy, a, b, c):
    trace = max(xx + yy, 1e-5)
    return .5*(a+c) + (.5*(xx-yy)*(a-c) + 2*xy*b)/trace

def reference(xx, xy, yy, a, b, c):
    r = math.hypot(xx-yy, 2*xy)
    theta = .5*math.atan2(2*xy, xx-yy)
    x, y = math.cos(theta), math.sin(theta)
    lap = x*x*a + 2*x*y*b + y*y*c
    iso = .5*(a+c)
    return iso + r/max(xx+yy, 1e-5)*(lap-iso)

rng = random.Random(7)
max_error = 0.
for i in range(20000):
    scale = 10**rng.uniform(-8, 1)
    g = [(rng.uniform(-1,1)*scale, rng.uniform(-1,1)*scale) for _ in range(4)]
    xx = sum(x*x for x,y in g)/4
    yy = sum(y*y for x,y in g)/4
    xy = sum(x*y for x,y in g)/4
    a,b,c = (rng.uniform(-2,2) for _ in range(3))
    actual = project(xx,xy,yy,a,b,c)
    expected = reference(xx,xy,yy,a,b,c)
    max_error = max(max_error, abs(actual-expected))
    assert abs(actual-expected) < 1e-12
for scale in (0.,1e-9,.1,1.):
    assert project(scale,0,scale,3,7,1)==2
assert project(1,0,0,3,7,1)==3
assert project(0,0,1,3,7,1)==1
assert project(1,1,1,3,7,1)==9
assert project(1,-1,1,3,7,1)==-5
# Guard against accidentally reintroducing the eigendirection reconstruction.
shader=(Path(__file__).resolve().parents[1]/"data/shaders/root/filter.cel_residual.effect").read_text()
assert "atan2(" not in shader, "residual shader still computes an angle"
assert "float lap=iso+" in shader, "missing direct projection"
print(f"CEL_TENSOR_PROJECTION cases=20000 max_error={max_error:.3g} PASS=1")
