#!/usr/bin/env python3
"""Generate original finite radial Voronoi geometry for the native effect.
No external shader or data is read. Geometry is a bounded Euclidean diagram.
"""
import argparse
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TEMPLATE = ROOT / 'scripts/voronoi-assembly.effect.in'
OUTPUT = ROOT / 'data/shaders/root/filter.voronoi_assembly.effect'
TRANSITION_TEMPLATE = ROOT / 'scripts/voronoi-transition.effect.in'
TRANSITION_OUTPUT = ROOT / 'data/shaders/root/vfx-lab/transition.vfx_voronoi_assembly.effect'
N = 48
WIDTH = 12

def dot(a,b): return a[0]*b[0]+a[1]*b[1]
def sub(a,b): return a[0]-b[0],a[1]-b[1]
def norm(a): return math.hypot(*a)

def sites():
    points=[]
    for ring,r in enumerate((.19,.36,.57,.79)):
        for slot in range(12):
            a=math.tau*(slot+ring*.37)/12+.048*math.sin(3*slot+ring)
            rr=r+.018*math.sin(1.73*slot+ring*2.1)
            points.append((rr*math.cos(a),rr*math.sin(a)))
    return points+[(0.,0.)]+[(1.08*math.cos(math.tau*i/24),1.08*math.sin(math.tau*i/24)) for i in range(24)]

def clip(poly,normal,limit):
    out=[]
    for a,b in zip(poly,poly[1:]+poly[:1]):
        da,db=dot(a,normal)-limit,dot(b,normal)-limit
        if da<=0: out.append(a)
        if (da<=0)!=(db<=0):
            t=da/(da-db)
            out.append((a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t))
    return out

def cells():
    pts=sites()
    for i,p in enumerate(pts[:N]):
        poly=[(-1.2,-1.2),(1.2,-1.2),(1.2,1.2),(-1.2,1.2)]
        for j,q in enumerate(pts):
            if i==j: continue
            n=sub(q,p)
            poly=clip(poly,n,(dot(q,q)-dot(p,p))/2)
        assert 3<=len(poly)<WIDTH
        center=tuple(sum(v[k] for v in poly)/len(poly) for k in range(2))
        radius=max(norm(sub(v,center)) for v in poly)
        planes=[]
        for a,b in zip(poly,poly[1:]+poly[:1]):
            e=sub(b,a); l=norm(e); assert l>1e-8
            n=(e[1]/l,-e[0]/l); h=dot(sub(a,center),n)
            assert h>0 and all(dot(sub(v,center),n)<=h+1e-10 for v in poly)
            planes.append((*n,h,0.))
        # Independent inequalities: all vertices belong to the site's cell.
        assert all(dot(sub(v,p),sub(v,p))<=dot(sub(v,q),sub(v,q))+1e-10 for v in poly for q in pts)
        yield [(*center,radius,float(len(planes)))]+planes

def vec(v): return 'float4('+','.join(f'{a:.9f}' for a in v)+')'
def generate(template_path=TEMPLATE):
    rows=list(cells()); assert len(rows)==N
    def tree(lo,hi,indent='    '):
        if hi-lo==1:
            return '\n'.join(indent+f'if (column == {i}) return {vec(v)};' for i,v in enumerate(rows[lo]))+'\n'+indent+'return float4(0,0,0,0);'
        mid=(lo+hi)//2
        return indent+f'if (row < {mid}) {{\n'+tree(lo,mid,indent+'    ')+'\n'+indent+'} else {\n'+tree(mid,hi,indent+'    ')+'\n'+indent+'}'
    template=template_path.read_text()
    assert template.count('// GENERATED_GEOMETRY')==1
    return template.replace('// GENERATED_GEOMETRY',tree(0,N))

if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('--check',action='store_true');args=ap.parse_args()
    for template,output in ((TEMPLATE,OUTPUT),(TRANSITION_TEMPLATE,TRANSITION_OUTPUT)):
        content=generate(template)
        if args.check:
            assert output.read_text()==content,f'generated effect is stale: {output}'
        else: output.write_text(content)
    rows=list(cells())
    print('VORONOI_GEOMETRY_PASS',len(rows),'cells, max edges',max(len(r)-1 for r in rows))
