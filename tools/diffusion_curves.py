#!/usr/bin/env python3
"""Local, bounded raster-to-editable diffusion curves and native source export."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

import cv2
import numpy as np

MAX_CURVES = 32
STEPS = 8
MAX_PIXELS = 2048 * 2048
MAX_JSON = 128 * 1024
MAX_RENDER_WORK = 128 * 1024 * 1024  # pixel-segment evaluations


def number(value, low, high):
    if type(value) not in (int, float) or not low <= value <= high or not math.isfinite(value):
        raise ValueError(f"expected finite number in [{low}, {high}]")
    return value


def vector(value, size):
    if not isinstance(value, list) or len(value) != size:
        raise ValueError(f"expected {size} components")
    return [number(v, 0, 1) for v in value]


def validate(doc):
    if not isinstance(doc, dict) or set(doc) != {"version", "aspect", "curves"}:
        raise ValueError("expected version, aspect and curves")
    if type(doc["version"]) is not int or doc["version"] != 1:
        raise ValueError("unsupported curve document version")
    aspect = number(doc["aspect"], 1/16, 16)
    if not isinstance(doc["curves"], list) or not 1 <= len(doc["curves"]) <= MAX_CURVES:
        raise ValueError(f"expected 1–{MAX_CURVES} curves")
    curves = []
    for curve in doc["curves"]:
        if not isinstance(curve, dict) or set(curve) != {"points", "left", "right"}:
            raise ValueError("expected points, left and right")
        points = curve["points"]
        if not isinstance(points, list) or len(points) != 4:
            raise ValueError("expected four cubic control points")
        points = [vector(p, 2) for p in points]
        if max(math.dist(points[0], p) for p in points[1:]) < 1e-5:
            raise ValueError("degenerate curve")
        colors = {}
        for side in ("left", "right"):
            ramp = curve[side]
            if not isinstance(ramp, list) or len(ramp) != 2:
                raise ValueError("expected two RGB colors per side")
            colors[side] = [vector(c, 3) for c in ramp]
        curves.append({"points": points, **colors})
    return {"version": 1, "aspect": aspect, "curves": curves}


def check_size(w, h):
    if type(w) is not int or type(h) is not int or not (1 <= w <= 4096 and 1 <= h <= 4096 and w*h <= MAX_PIXELS):
        raise ValueError("image exceeds bounded pixel budget")


def vectorize(rgb, threshold=55, tolerance=1.6, sample_offset=3, limit=MAX_CURVES):
    """Trace color-channel edges and simplify into straight cubic spans."""
    if rgb.dtype != np.uint8 or rgb.ndim != 3 or rgb.shape[2] != 3:
        raise ValueError("expected opaque 8-bit RGB")
    h, w = rgb.shape[:2]
    check_size(w, h)
    number(w/h, 1/16, 16)
    if min(w, h) < 8:
        raise ValueError("image too small for tracing")
    number(threshold, 5, 200)
    number(tolerance, .5, 10)
    number(sample_offset, 1, 12)
    if type(limit) is not int or not 1 <= limit <= MAX_CURVES:
        raise ValueError("invalid curve limit")
    smooth = cv2.GaussianBlur(rgb, (3, 3), 0)
    edges = np.zeros((h,w), np.uint8)
    for ch in cv2.split(smooth):
        edges |= cv2.Canny(ch, threshold, min(255, 2*threshold), L2gradient=True)
    contours, _ = cv2.findContours(edges, cv2.RETR_LIST, cv2.CHAIN_APPROX_SIMPLE)
    # Keep candidate count bounded even on dense noise. Largest traces first.
    candidates = []
    for contour in sorted(contours, key=lambda c: cv2.arcLength(c, False), reverse=True)[:256]:
        poly = cv2.approxPolyDP(contour, tolerance, True).reshape(-1,2)
        for p, q in zip(poly, np.roll(poly,-1,axis=0)):
            length = math.dist(p, q)
            if length >= max(5, 2*sample_offset):
                # Canonical order removes duplicated reverse traversals.
                a,b = sorted((tuple(map(int,p)), tuple(map(int,q))))
                candidates.append((-length,a,b))
    curves = []
    accepted = []
    scale = np.array([w,h])
    def sample(p):
        x,y = np.clip(p, [0,0], [w-1,h-1])
        ix,iy = int(x),int(y)
        fx,fy=x-ix,y-iy
        c = (rgb[iy,ix]*(1-fx)+rgb[iy,min(ix+1,w-1)]*fx)*(1-fy)
        c += (rgb[min(iy+1,h-1),ix]*(1-fx)+rgb[min(iy+1,h-1),min(ix+1,w-1)]*fx)*fy
        return np.round(c/255,6).tolist()
    for neg,a,b in sorted(set(candidates)):
        a,b=np.array(a,dtype=float),np.array(b,dtype=float)
        if any(math.dist(a,p)<2 and math.dist(b,q)<2 for p,q in accepted):
            continue
        normal=np.array([-(b-a)[1],(b-a)[0]])/-neg
        left,right=[],[]
        for t in (.25,.75):
            mid=a+(b-a)*t
            left.append(sample(mid+normal*sample_offset))
            right.append(sample(mid-normal*sample_offset))
        if max(math.dist(l,r) for l,r in zip(left,right)) < .06:
            continue
        # Canny contours trace polyline geometry. Represent each span as
        # a cubic so its handles can be edited without changing format.
        points=[np.round((a+(b-a)*t+.5)/scale,8).tolist() for t in (0,1/3,2/3,1)]
        curves.append({"points":points,"left":left,"right":right})
        accepted.append((a,b))
        if len(curves)==limit:
            break
    if not curves:
        raise ValueError("no sufficiently distinct curve constraints found")
    return validate({"version":1,"aspect":w/h,"curves":curves})


def render(doc, w, h, softness=.012, spread=.1, ink=0):
    """Reference analytic renderer; same cubic subdivision and weights as native Draw."""
    doc=validate(doc)
    check_size(w,h)
    if w*h*len(doc["curves"])*STEPS > MAX_RENDER_WORK:
        raise ValueError("render exceeds work budget; reduce image dimensions or curve count")
    number(softness,.001,.08);number(spread,.005,.5);number(ink,0,1)
    aspect=doc["aspect"]
    fit=np.array([min(1,aspect/(w/h)),min(1,(w/h)/aspect)])
    result=np.zeros((h,w,3), np.uint8)
    for y in range(0,h,32):
        stop=min(h,y+32)
        xx,yy=np.meshgrid((np.arange(w)+.5)/w,(np.arange(y,stop)+.5)/h)
        uv=(np.stack((xx,yy),axis=-1)-.5)/fit+.5
        valid=np.all((uv>=0)&(uv<=1),axis=-1)
        p=uv*np.array([aspect,1])
        total=np.zeros(p.shape[:-1]);summed=np.zeros((*p.shape[:-1],3));nearest=np.full(p.shape[:-1],np.inf)
        for c in doc["curves"]:
            a,b,cc,d=np.array(c["points"])*[aspect,1]
            previous=a;best=np.full(p.shape[:-1],np.inf)
            side=np.zeros_like(best);along=np.zeros_like(best)
            for i in range(1,STEPS+1):
                t=i/STEPS;u=1-t
                nxt=u**3*a+3*u*u*t*b+3*u*t*t*cc+t**3*d
                dr=nxt-previous
                amount=np.clip(np.sum((p-previous)*dr,axis=-1)/max(np.dot(dr,dr),1e-12),0,1)
                delta=p-previous-amount[...,None]*dr
                dis=np.sum(delta*delta,axis=-1)
                better=dis<best
                side=np.where(better,dr[0]*delta[...,1]-dr[1]*delta[...,0],side)
                along=np.where(better,(i-1+amount)/STEPS,along)
                best=np.minimum(best,dis);previous=nxt
            distance=np.sqrt(best);nearest=np.minimum(nearest,distance)
            signed=np.where(side<0,-distance,distance)
            mix=np.clip((signed+softness)/(2*softness),0,1);mix=mix*mix*(3-2*mix)
            # Positive cross product selects the left color (image-space y-down).
            left,right=np.array(c["left"]),np.array(c["right"])
            l=left[0]+along[...,None]*(left[1]-left[0]);r=right[0]+along[...,None]*(right[1]-right[0])
            color=r+(l-r)*mix[...,None]
            weight=1/(best+spread*spread+.000001)
            summed+=color*weight[...,None];total+=weight
        col=summed/total[...,None]
        col*=1-ink*np.exp(-nearest[...,None]/max(softness*.45,.001))
        result[y:stop]=np.rint(np.clip(col,0,1)*255).astype(np.uint8)*valid[...,None]
    return result


def effect(doc):
    doc=validate(doc)
    def f(x):return f"{x:.9f}"
    def vec(v):return f"float{len(v)}("+",".join(map(f,v))+")"
    header="""// @label "Imported Diffusion Curves"
// @description "Editable local curve document compiled into a static native source."
uniform float4x4 ViewProj;
uniform float3 hs_resolution;
uniform float boundary_softness; // @min 0.001 @max 0.08 @step 0.001 @default 0.012 @label "Boundary Softness" @group "Curves"
uniform float spread; // @min 0.005 @max 0.5 @step 0.005 @default 0.1 @label "Color Spread" @group "Curves"
uniform float ink; // @min 0 @max 1 @step 0.01 @default 0 @label "Curve Ink" @group "Curves"
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VSDefault(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float2 curvePoint(float2 a,float2 b,float2 c,float2 d,float t){
 float u=1-t;return u*u*u*a+3*u*u*t*b+3*u*t*t*c+t*t*t*d;
}
void accumulate(float2 p,float2 a,float2 b,float2 c,float2 d,
 float3 l0,float3 l1,float3 r0,float3 r1,inout float3 sum,inout float total,inout float nearD){
 float best=1e9,side=0,along=0;float2 prev=a;
 for(int i=1;i<=8;i++){
  float t=float(i)/8;float2 next=curvePoint(a,b,c,d,t),dir=next-prev;
  float u=saturate(dot(p-prev,dir)/max(dot(dir,dir),1e-12));
  float2 delta=p-prev-dir*u;float q=dot(delta,delta);
  if(q<best){best=q;side=dir.x*delta.y-dir.y*delta.x;along=(float(i-1)+u)/8;}
  prev=next;
 }
 float dist=sqrt(best);nearD=min(nearD,dist);
 float s=side<0?-dist:dist;
 float3 color=lerp(lerp(r0,r1,along),lerp(l0,l1,along),smoothstep(-boundary_softness,boundary_softness,s));
 float w=1/(best+spread*spread+.000001);
 sum+=color*w;total+=w;
}
float4 PSMain(VertData v):TARGET{
"""
    # Fitted canvas uses the document's native aspect, not distorted curves.
    header+=f" float aspect={f(doc['aspect'])};\n"
    header+=" float outAspect=max(hs_resolution.z,.000001);float2 fit=float2(min(1,aspect/outAspect),min(1,outAspect/aspect));\n"
    header+=" float2 uv=(v.uv-.5)/fit+.5;if(uv.x<0||uv.x>1||uv.y<0||uv.y>1)return float4(0,0,0,1);\n float2 p=uv*float2(aspect,1);float3 sum=float3(0,0,0);float total=0,nearD=1e9;\n"
    for c in doc["curves"]:
        args=[vec([p[0]*doc["aspect"],p[1]]) for p in c["points"]]+[vec(k) for k in c["left"]+c["right"]]
        header+=" accumulate(p,"+",".join(args)+",sum,total,nearD);\n"
    return header+""" float3 col=sum/max(total,.000001);
 col*=1-ink*exp(-nearD/max(boundary_softness*.45,.001));
 return float4(saturate(col),1);
}
technique Draw {pass{vertex_shader=VSDefault(v);pixel_shader=PSMain(v);}}
"""


def read_document(path):
    with path.open("rb") as fp:
        raw=fp.read(MAX_JSON+1)
    if len(raw)>MAX_JSON:
        raise ValueError("curve document exceeds byte budget")
    return validate(json.loads(raw))


def write_new(path, data):
    with path.open("xb") as fp:
        fp.write(data)


def read_image(path):
    # Pillow reads dimensions before decoding; do not decompress an
    # unbounded image just to check its shape afterward.
    from PIL import Image
    if path.stat().st_size > 32*1024*1024:
        raise ValueError("image exceeds byte budget")
    try:
        with Image.open(path) as im:
            check_size(*im.size)
            if "A" in im.getbands() or "transparency" in im.info:
                if im.convert("RGBA").getchannel("A").getextrema() != (255,255):
                    raise ValueError("transparent artwork is not supported")
            return np.array(im.convert("RGB"))
    except Image.DecompressionBombError as exc:
        raise ValueError("image exceeds decoder budget") from exc


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    sub=ap.add_subparsers(dest="command",required=True)
    v=sub.add_parser("vectorize");v.add_argument("image",type=Path);v.add_argument("output",type=Path)
    v.add_argument("--threshold",type=float,default=55);v.add_argument("--tolerance",type=float,default=1.6)
    v.add_argument("--sample-offset",type=float,default=3);v.add_argument("--limit",type=int,default=MAX_CURVES)
    r=sub.add_parser("render");r.add_argument("document",type=Path);r.add_argument("output",type=Path)
    r.add_argument("--width",type=int,default=640);r.add_argument("--height",type=int,default=360)
    r.add_argument("--method",choices=("analytic","harmonic"),default="analytic")
    r.add_argument("--tolerance",type=float,default=1e-7)
    r.add_argument("--max-iterations",type=int,default=2500)
    e=sub.add_parser("export");e.add_argument("document",type=Path);e.add_argument("output",type=Path)
    g=sub.add_parser("export-gpu");g.add_argument("document",type=Path);g.add_argument("output",type=Path);g.add_argument("--grid",type=int,default=48)
    t=sub.add_parser("export-gpu-texture");t.add_argument("document",type=Path);t.add_argument("output",type=Path);t.add_argument("--grid",type=int,default=48)
    args=ap.parse_args()
    try:
        if args.command=="vectorize":
            doc=vectorize(read_image(args.image),args.threshold,args.tolerance,args.sample_offset,args.limit)
            data=(json.dumps(doc,indent=2,allow_nan=False)+"\n").encode()
        elif args.command=="render":
            doc=read_document(args.document)
            if args.method=="harmonic":
                import diffusion_harmonic as dh
                import sys
                img,stats=dh.render(doc,args.width,args.height,args.tolerance,args.max_iterations)
                print(json.dumps(stats),file=sys.stderr)
            else:
                img=render(doc,args.width,args.height)
            ok,encoded=cv2.imencode(".png",img[:,:,::-1])
            if not ok:raise ValueError("PNG encoding failed")
            data=encoded.tobytes()
        elif args.command=="export-gpu-texture":
            import diffusion_gpu as dg
            dg.export_texture(read_document(args.document),args.output,args.grid)
            return
        elif args.command=="export-gpu":
            import diffusion_gpu as dg
            data=dg.effect(read_document(args.document),args.grid).encode()
        else:
            data=effect(read_document(args.document)).encode()
        write_new(args.output,data)
    except (OSError,ValueError,cv2.error,ImportError) as exc:
        ap.exit(1,f"diffusion_curves: {exc}\n")


if __name__=="__main__":
    main()
