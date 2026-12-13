#!/usr/bin/env python3
"""Local-only converter for one pinned upstream RAVU-Zoom-AR RGB shader.

No download or redistribution. Preserve the supplied source and license header.
Reject other inputs rather than treating this as a general GLSL compiler.
"""
import hashlib
import pathlib
import re
import sys
import struct
import math

DIGEST = "3262afa5a27ff7ee7c95c34f86ffeea69de8526c70de593bcb8d4bb09e0e919f"

def convert(raw):
    if hashlib.sha256(raw).hexdigest() != DIGEST:
        raise ValueError("unsupported source digest")
    text = raw.decode("ascii")
    header, rest = text.split("//!DESC", 1)
    shader, textures = rest.split("//!TEXTURE", 1)
    body = shader.split("vec4 hook() {", 1)[1].rsplit("}", 1)[0]
    assets = {}
    for block in ("//!TEXTURE"+textures).split("//!TEXTURE")[1:]:
        lines = block.strip().splitlines()
        name = lines[0].strip()
        sizes = {"ravu_zoom_lut3": (45,2592,"weights.rgba16f"),
                 "ravu_zoom_lut3_ar": (18,2592,"antiring.rgba16f")}
        w,h,out = sizes[name]
        if lines[1:4] != [f"//!SIZE {w} {h}", "//!FORMAT rgba16f", "//!FILTER LINEAR"]:
            raise ValueError("unexpected lookup metadata")
        blob = bytes.fromhex("".join(lines[4:]))
        if len(blob) != w*h*16:
            raise ValueError("unexpected lookup length")
        # mpv supplies 32-bit float upload values for rgba16f storage.
        floats = struct.iter_unpack("<f", blob)
        packed = bytearray()
        for (value,) in floats:
            if not math.isfinite(value):
                raise ValueError("nonfinite lookup value")
            packed.extend(struct.pack("<e",value))
        assets[out] = bytes(packed)
    if len(assets)!=2:
        raise ValueError("missing lookup")
    body = body.replace("HOOKED_pos","v.uv").replace("HOOKED_size","input_size").replace("HOOKED_pt","(1.0/input_size)")
    body = re.sub(r"\bvec([234])\b",r"float\1",body)
    body = re.sub(r"float([234])\(([0-9.]+)\)",lambda m:"float"+m[1]+"("+",".join([m[2]]*int(m[1]))+")",body)
    body = body.replace("LUTPOS(subpix, float2(9.0,9.0))","0.5/9.0+subpix*(1.0-1.0/9.0)")
    body = body.replace("mix(", "lerp(").replace("fract(", "frac(")
    # GLSL boolean mix and atan(y,x) need explicit HLSL equivalents.
    body = re.sub(r"float theta = .*?;", "float theta = abs(b)<1.192092896e-7 ? 0.0 : fmod(atan2(L1-a,b)+3.141592653589793,3.141592653589793);",body)
    body = re.sub(r"float mu = .*?;", "float mu = sqrtL1+sqrtL2<1.192092896e-7 ? 0.0 : (sqrtL1-sqrtL2)/(sqrtL1+sqrtL2);",body)
    body = re.sub(r"float strength = .*?;", "float strength = lambda>=0.05?3.0:lambda>=0.016?2.0:lambda>=0.004?1.0:0.0;",body)
    body = re.sub(r"float coherence = .*?;", "float coherence = mu>=0.5?2.0:mu>=0.25?1.0:0.0;",body)
    body = body.replace("sqrt(L2)", "sqrt(max(L2,0.0))")
    body = re.sub(r"float3 (sample\d+) = HOOKED_tex\((.*?)\)\.xyz;",
        lambda m:f"float4 p_{m[1]}=image.Sample(pointSampler,{m[2]});\nif(p_{m[1]}.a<0.99999)return dry;\nfloat3 {m[1]}=p_{m[1]}.rgb;",body)
    body = re.sub(r"texture\((ravu_zoom_lut3(?:_ar)?),",r"\1.Sample(linearSampler,",body)
    body = body.replace("mat4x3 cg, cg1;","float3 cg0,cg1,cg2,cg3,original0,original1,original2,original3;")
    body = re.sub(r"cg = mat4x3\(([^,]+),([^,]+),([^,]+),([^,]+)\);",
        lambda m:";".join(f"cg{i}={m[i+1]}" for i in range(4))+";",body)
    body = body.replace("cg1 = cg;", ";".join(f"original{i}=cg{i}" for i in range(4))+";")
    for rhs in ("cg","cg1"):
        body=body.replace(f"cg = matrixCompMult(cg, {rhs});",";".join(f"cg{i}*= "+(f"cg{i}" if rhs=="cg" else f"original{i}") for i in range(4))+";")
    body = re.sub(r"cg\[(\d)\]",r"cg\1",body)
    body = body.replace("return float4(res, 1.0);","return float4(lerp(dry.rgb,saturate(res),saturate(effect_mix)),dry.a);")
    if any(x in body for x in ("HOOKED_", "matrixCompMult", "LUTPOS", "mat4x3", "texture(")):
        raise ValueError("untranslated construct")
    prelude = """
// Locally adapted for OBS; see original.hook for the unmodified source.
// Input is associated SDR. Preserve partial coverage with the dry scaler.
uniform float4x4 ViewProj;
uniform texture2d image;
uniform texture2d ravu_zoom_lut3;
uniform texture2d ravu_zoom_lut3_ar;
uniform float2 input_size;
uniform float effect_mix;
sampler_state pointSampler {Filter=Point;AddressU=Clamp;AddressV=Clamp;};
sampler_state linearSampler {Filter=Linear;AddressU=Clamp;AddressV=Clamp;};
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VSDefault(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float4 PSMain(VertData v):TARGET {
// Explicit bilinear reconstruction avoids a backend-dependent second
// sampler binding on the same OBS effect texture.
float2 pixel=v.uv*input_size-0.5;
float2 base=floor(pixel);
float2 f=frac(pixel);
float2 dryUV=(base+0.5)/input_size;
float2 stepUV=1.0/input_size;
float4 top=lerp(image.Sample(pointSampler,dryUV),image.Sample(pointSampler,dryUV+float2(stepUV.x,0)),f.x);
float4 bottom=lerp(image.Sample(pointSampler,dryUV+float2(0,stepUV.y)),image.Sample(pointSampler,dryUV+stepUV),f.x);
float4 dry=lerp(top,bottom,f.y);
if(effect_mix<=0||dry.a<0.99999)return dry;
const float3 color_primary=float3(0.2126,0.7152,0.0722);
"""
    effect = header+prelude+body+"\n}\ntechnique Draw {pass{vertex_shader=VSDefault(v);pixel_shader=PSMain(v);}}\n"
    return effect, assets

def main():
    if len(sys.argv)!=3:
        raise ValueError("usage: import-ravu-local.py SOURCE.hook NEW_DIRECTORY")
    source,dest=map(pathlib.Path,sys.argv[1:])
    if source.stat().st_size!=5238929:
        raise ValueError("unsupported source digest")
    raw=source.read_bytes()
    effect,assets=convert(raw)
    dest.mkdir(parents=False,exist_ok=False)
    (dest/"original.hook").write_bytes(raw)
    (dest/"ravu.effect").write_text(effect)
    for name,blob in assets.items():
        (dest/name).write_bytes(blob)
    print("Local RAVU RGB r3 assets generated; do not add these to release assets.")
if __name__=="__main__":
    try: main()
    except (OSError,ValueError,KeyError) as exc:
        sys.exit(str(exc))
