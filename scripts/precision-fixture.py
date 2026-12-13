"""Generate native shader cases from Python's independent exact integers."""
import random
import sys
from pathlib import Path
import subprocess
import json

S = 1 << 70
M = 1 << 80
rng = random.Random(8107)
pairs = [(S-1, 1), (0, 1), (-S, 1), (-1, -1),
         (M//2-1, 1), (-(M//2), -1), (S+1, S-1),
         (-S-1, S-1), (1, S//2), (-1, S//2), (0, 0),
         (1023, 1), (-(1024**5), 1), (S//2, S//2)]
pairs += [(rng.randrange(-4*S, 4*S), rng.randrange(-4*S, 4*S))
          for _ in range(18)]

def fixed(n):
    digits = [(n % M >> (10*i)) & 1023 for i in range(8)]
    return "hs_fixed_make(float4("+",".join(map(str,digits[:4]))+"),float4("+",".join(map(str,digits[4:]))+"))"

def product(a,b):
    return (-1 if (a<0)!=(b<0) else 1)*(abs(a*b)//S)

head = '''#include "../../stdlib/precision.glsl"
uniform float4x4 ViewProj;
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VSDefault(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 PSMain(VertData v):TARGET{
 int k=min(31,int(v.uv.x*32.0));
 hs_fixed a=hs_fixed_zero(),b=a,expectedAdd=a,expectedSub=a,expectedMul=a,words=a;bool gt=false;
'''
lines=[]
for i,(a,b) in enumerate(pairs):
    w = [(a % M >> (20*j)) & ((1<<20)-1) for j in range(4)]
    lines.append(f' if(k=={i}){{a={fixed(a)};b={fixed(b)};expectedAdd={fixed(a+b)};expectedSub={fixed(a-b)};expectedMul={fixed(product(a,b))};words=hs_fixed_words(float4({",".join(map(str,w))}));gt={str(a>b).lower()};}}')
tail = '''
 bool ok=hs_fixed_equal(a,words)&&(hs_fixed_gt(a,b)==gt)&&hs_fixed_equal(hs_fixed_from_float(-0.75),hs_fixed_make(float4(0,0,0,0),float4(0,0,256,1023)))&&hs_fixed_equal(hs_fixed_add(a,b),expectedAdd)&&hs_fixed_equal(hs_fixed_sub(a,b),expectedSub)&&hs_fixed_equal(hs_fixed_mul(a,b),expectedMul);
 return ok?float4(1,1,1,1):float4(1,0,0,1);
}
technique Draw {pass{vertex_shader=VSDefault(v);pixel_shader=PSMain(v);}}
'''
Path(sys.argv[1]).write_text(head+"\n".join(lines)+tail)

# Escape counts at exact rational pixel centers, independently of shader arithmetic.
from fractions import Fraction
xs = [0,30,60,90,119,120,150,180,210,239]
ys = [1,68,134]
def escape(x,y,shift):
    cr = -2*S+shift+int(Fraction(2*x+1-240,2*136)*2**22)
    ci = int(Fraction(2*y+1-136,2*136)*2**22)
    zr=zi=0
    for i in range(64):
        rr,ii=product(zr,zr),product(zi,zi)
        if rr+ii>4*S:
            return i
        zr,zi=rr-ii+cr,2*product(zr,zi)+ci
    return 64
# Center preset and a custom exact center shifted by 2^19 of the 2^-70 unit.
values=[[[escape(x,y,shift) for x in xs] for y in ys] for shift in (0,1<<19)]
def cpp_array(seq):
    return "{"+",".join(cpp_array(x) if isinstance(x,list) else str(x) for x in seq)+"}"
Path(sys.argv[2]).write_text("static constexpr unsigned expected[2][3][10]="+cpp_array(values)+";\n")


center = json.loads(subprocess.check_output([sys.executable, str(Path(__file__).with_name("precision-center.py")), "--", "-2", "0"], text=True))
assert center["param_center_x3"] == 1022*1024
assert all(center["param_center_x"+str(i)] == 0 for i in range(3))
assert all(center["param_center_y"+str(i)] == 0 for i in range(4))
assert center["param_center_preset"] == 3 and center["param_precision_mode"] == 1
