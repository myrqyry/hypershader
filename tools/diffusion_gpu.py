"""Export a self-contained native filter with a persistent harmonic GPU graph."""
import numpy as np
import diffusion_curves as dc
import diffusion_harmonic as dh

def grid_size(doc, extent=48):
    doc=dc.validate(doc)
    if type(extent) is not int or not 16<=extent<=64:
        raise ValueError("GPU grid extent must be 16–64")
    a=doc["aspect"]
    return max(2,min(extent,round(extent*a))),max(2,min(extent,round(extent/a)))

def effect(doc, extent=48):
    doc=dc.validate(doc)
    w,h=grid_size(doc,extent)
    fixed,colors=dh.rasterize(doc,w,h)
    # Bake immutable constraints in the generated effect. No texture file,
    # runtime file access, or CPU solve is required by the OBS graph.
    def f(v):return f"{v:.9f}"
    def rgb(c):return "float3("+",".join(map(f,c))+")"
    mean=rgb(np.mean(colors[fixed],axis=0))
    s="""// @label "Imported Harmonic Curves"
// @description "Persistent floating-point GPU harmonic reconstruction on a fixed grid."
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float3 hs_graph_output_resolution;
uniform int hs_graph_frame;
uniform float effect_mix; // @min 0 @max 1 @step 0.01 @default 1 @label "Effect Mix" @group "Output"
uniform float reset_field; // @min 0 @max 1 @step 1 @default 0 @label "Reset Field" @group "Solver"
uniform float diagnostics; // @min 0 @max 3 @step 1 @default 0 @label "Diagnostic (1 Mask, 2 Field, 3 Residual)" @group "Solver"
"""
    names=["seed","r1","b1","r2","b2","r3","state"]
    for i,name in enumerate(names):
        prefix=f"hs_pass_{name}"
        s+=f"uniform int {prefix}_order = {i};\nuniform int {prefix}_width = {w};\nuniform int {prefix}_height = {h};\nuniform int {prefix}_format = 2;\nuniform texture2d {prefix};\n"
        if i==0:
            s+=f"uniform int {prefix}_bake = 1;\nuniform texture2d {prefix}_previous;\n"
        elif name=="state":
            s+=f"uniform texture2d {prefix}_previous;\n"
        else:
            s+=f"uniform int {prefix}_transient = 1;\nuniform int {prefix}_last_use = {i+1};\n"
    s+=f"""sampler_state pointS {{Filter=Point;AddressU=Clamp;AddressV=Clamp;}};
sampler_state linearS {{Filter=Linear;AddressU=Clamp;AddressV=Clamp;}};
struct VertData {{float4 pos:POSITION;float2 uv:TEXCOORD0;}};
VertData VSDefault(VertData v){{v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}}
int2 cell(float2 uv){{return min(int2(uv*float2({w},{h})),int2({w-1},{h-1}));}}
float4 PSSeed(VertData v):TARGET{{
 int2 p=cell(v.uv);
"""
    # Encode equal neighboring constraint runs without changing the
    # nine-decimal RGB values emitted by the original per-cell encoder.
    # Choose the smaller of row-major and column-major encodings.
    def encode(transposed):
        mask=fixed.T if transposed else fixed
        field=colors.transpose(1,0,2) if transposed else colors
        outer,inner=("x","y") if transposed else ("y","x")
        def condition(axis,start,end):
            return f"p.{axis}=={start}" if start==end else f"p.{axis}>={start}&&p.{axis}<={end}"
        rows=[]
        for mask_row,color_row in zip(mask,field):
            runs=[]
            for index in np.flatnonzero(mask_row):
                index=int(index)
                value=rgb(color_row[index])
                if runs and runs[-1][1]+1==index and runs[-1][2]==value:
                    runs[-1]=(runs[-1][0],index,value)
                else:
                    runs.append((index,index,value))
            rows.append(tuple(runs))
        out=[]
        start=0
        while start<len(rows):
            end=start
            while end+1<len(rows) and rows[end+1]==rows[start]:
                end+=1
            if rows[start]:
                out.append(f" if({condition(outer,start,end)}){{\n")
                for lo,hi,value in rows[start]:
                    out.append(f"  if({condition(inner,lo,hi)})return float4({value},1);\n")
                out.append(" }\n")
            start=end+1
        return "".join(out)
    s+=min((encode(False),encode(True)),key=len)
    s+=f" return float4({mean},0);\n}}\n"
    for i,name in enumerate(names[1:],1):
        prev="state_previous" if i==1 else names[i-1]
        t=f"hs_pass_{prev}"
        s+=f"""float4 PS_{name}(VertData v):TARGET{{
 int2 p=cell(v.uv);
 float4 seed=hs_pass_seed.Load(int3(p,0));
 if(seed.a>.5)return float4(seed.rgb,1);
"""
        if i==1:s+=" if(hs_graph_frame==0||reset_field>.5)return float4(seed.rgb,1);\n"
        s+=f""" float3 old={t}.Load(int3(p,0)).rgb;
 if((p.x+p.y)%2!={0 if i%2 else 1})return float4(old,1);
 float3 sum=float3(0,0,0);float n=0;
 if(p.x>0){{sum+={t}.Load(int3(p+int2(-1,0),0)).rgb;n+=1;}}
 if(p.x<{w-1}){{sum+={t}.Load(int3(p+int2(1,0),0)).rgb;n+=1;}}
 if(p.y>0){{sum+={t}.Load(int3(p+int2(0,-1),0)).rgb;n+=1;}}
 if(p.y<{h-1}){{sum+={t}.Load(int3(p+int2(0,1),0)).rgb;n+=1;}}
 // Red-black SOR: preserve the opposite parity and all fixed samples.
 return float4(old+1.6*(sum/n-old),1);
}}
"""
    s+=f"""float4 PSFinal(VertData v):TARGET{{
 float4 src=image.Sample(pointS,v.uv);
 float3 base=src.a>.00001?src.rgb/src.a:float3(0,0,0);
 if(effect_mix<=0)return float4(base,src.a);
 float aspect={f(doc["aspect"])},outAspect=max(hs_graph_output_resolution.z,.000001);
 float2 fit=float2(min(1,aspect/outAspect),min(1,outAspect/aspect));
 float2 uv=(v.uv-.5)/fit+.5;
 float3 art=float3(0,0,0);
 if(uv.x>=0&&uv.x<=1&&uv.y>=0&&uv.y<=1){{
  int2 p=cell(uv);
  float4 seed=hs_pass_seed.Load(int3(p,0));
  float3 value=hs_pass_state.Load(int3(p,0)).rgb;
  if(diagnostics>.5&&diagnostics<1.5)art=seed.aaa;
  else if(diagnostics>=1.5&&diagnostics<2.5)art=value;
  else if(diagnostics>=2.5){{
   float3 sum=float3(0,0,0);float n=0;
   if(p.x>0){{sum+=hs_pass_state.Load(int3(p+int2(-1,0),0)).rgb;n+=1;}}
   if(p.x<{w-1}){{sum+=hs_pass_state.Load(int3(p+int2(1,0),0)).rgb;n+=1;}}
   if(p.y>0){{sum+=hs_pass_state.Load(int3(p+int2(0,-1),0)).rgb;n+=1;}}
   if(p.y<{h-1}){{sum+=hs_pass_state.Load(int3(p+int2(0,1),0)).rgb;n+=1;}}
   art=seed.a>.5?float3(0,0,0):abs(value*n-sum)*16;
  }}else art=hs_pass_state.Sample(linearS,uv).rgb;
 }}
 return float4(lerp(base,saturate(art),effect_mix),src.a);
}}
"""
    for name in names:
        fn="PSSeed" if name=="seed" else "PS_"+name
        s+=f"technique Pass_{name} {{pass{{vertex_shader=VSDefault(v);pixel_shader={fn}(v);}}}}\n"
    return s+"technique Draw {pass{vertex_shader=VSDefault(v);pixel_shader=PSFinal(v);}}\n"
