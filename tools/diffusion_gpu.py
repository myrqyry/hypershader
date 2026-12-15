"""Export a self-contained native filter with a persistent harmonic GPU graph."""
import numpy as np
import io
import os
import tempfile
from pathlib import Path
import diffusion_curves as dc
import diffusion_harmonic as dh

# Conservative authoring budget, not a claimed driver/compiler limit.
MAX_EFFECT_BYTES = 48 * 1024

def grid_size(doc, extent=48):
    doc=dc.validate(doc)
    if type(extent) is not int or not 16<=extent<=64:
        raise ValueError("GPU grid extent must be 16–64")
    a=doc["aspect"]
    return max(2,min(extent,round(extent*a))),max(2,min(extent,round(extent/a)))

def _effect(doc, extent=48, texture=False):
    doc=dc.validate(doc)
    w,h=grid_size(doc,extent)
    def f(v):return f"{v:.9f}"
    def rgb(c):return "float3("+",".join(map(f,c))+")"
    if not texture:
        # Compact exports bake immutable constraints into shader code.
        fixed,colors=dh.rasterize(doc,w,h)
        mean=rgb(np.mean(colors[fixed],axis=0))
    s="""// @label "Imported Harmonic Curves"
// @description "Persistent floating-point GPU harmonic reconstruction on a fixed grid."
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float3 hs_graph_output_resolution;
uniform int hs_graph_frame;
uniform float effect_mix; // @min 0 @max 1 @step 0.01 @default 1 @label "Effect Mix" @group "Output"
uniform float reset_field; // @min 0 @max 1 @step 1 @default 0 @label "Reset Field" @group "Solver"
uniform float auto_stop; // @min 0 @max 1 @step 1 @default 1 @label "Auto-stop Relaxation" @group "Solver"
uniform float convergence_tolerance; // @min 0.000001 @max 0.0001 @step 0.000001 @default 0.000002 @label "Max Residual Tolerance" @group "Solver"
uniform float diagnostics; // @min 0 @max 4 @step 1 @default 0 @label "Diagnostic (1 Mask, 2 Field, 3 Residual, 4 Status)" @group "Solver"
"""
    if texture:
        s+='uniform texture2d constraint_atlas; // @input 0 @label "Harmonic Constraint Atlas"\nuniform float4 constraint_atlas_resolution;\n'
    tw,th=(w+7)//8,(h+7)//8
    names=["seed","r1","b1","r2","state","residual","convergence"]
    for i,name in enumerate(names):
        prefix=f"hs_pass_{name}"
        pw,ph=(1,1) if name=="convergence" else (tw,th) if name=="residual" else (w,h)
        s+=f"uniform int {prefix}_order = {i};\nuniform int {prefix}_width = {pw};\nuniform int {prefix}_height = {ph};\nuniform int {prefix}_format = 2;\nuniform texture2d {prefix};\n"
        if i==0 and texture:
            s+=f"uniform int {prefix}_transient = 1;\nuniform int {prefix}_last_use = {len(names)};\n"
        elif i==0:
            s+=f"uniform int {prefix}_bake = 1;\nuniform texture2d {prefix}_previous;\n"
        elif name in ("state","convergence"):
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
    if texture:
        # Avoid alpha premultiplication and sRGB metadata: three opaque
        # byte planes store RGB high/low bytes and a binary constraint mask.
        s+=f""" if(constraint_atlas_resolution.x!={3*w}||constraint_atlas_resolution.y!={h+1})return float4(0,0,0,0);
 float3 hi=round(constraint_atlas.Load(int3(p,0)).rgb*255);
 float3 lo=round(constraint_atlas.Load(int3(p+int2({w},0),0)).rgb*255);
 float mask=step(.5,constraint_atlas.Load(int3(p+int2({2*w},0),0)).r);
 return float4((hi*256+lo)/65535,mask);
}}
bool atlasValid(){{
 if(constraint_atlas_resolution.x!={3*w}||constraint_atlas_resolution.y!={h+1})return false;
 float3 marker=round(constraint_atlas.Load(int3(0,{h},0)).rgb*255);
 return marker.r==68&&marker.g==67&&marker.b==1;
}}
"""
    else:
        # Encode constant or affine neighboring runs. Interpolation must
        # match every rasterized sample within 2e-9 before GPU rounding.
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
                indices=np.flatnonzero(mask_row)
                cursor=0
                while cursor<len(indices):
                    lo=int(indices[cursor]);end=cursor
                    # A gap in the mask is never filled by a color run.
                    while end+1<len(indices) and indices[end+1]==indices[end]+1:
                        end+=1
                    hi=int(indices[end])
                    while lo<=hi:
                        last=lo
                        # Merge only when EVERY interior sample agrees with
                        # interpolation of the emitted endpoint literals.
                        first=np.round(color_row[lo],9)
                        for candidate in range(lo+1,hi+1):
                            final=np.round(color_row[candidate],9)
                            t=np.arange(candidate-lo+1,dtype=float)[:,None]/(candidate-lo)
                            expected=first+(final-first)*t
                            if np.max(np.abs(expected-color_row[lo:candidate+1]))>2e-9:
                                break
                            last=candidate
                        start_rgb=rgb(color_row[lo]);end_rgb=rgb(color_row[last])
                        runs.append((lo,last,start_rgb,end_rgb))
                        lo=last+1
                    cursor=end+1
                rows.append(tuple(runs))
            out=[]
            start=0
            while start<len(rows):
                end=start
                while end+1<len(rows) and rows[end+1]==rows[start]:
                    end+=1
                if rows[start]:
                    out.append(f" if({condition(outer,start,end)}){{\n")
                    for lo,hi,first,last in rows[start]:
                        value=first if first==last else f"lerp({first},{last},float(p.{inner}-{lo})/{hi-lo}.0)"
                        out.append(f"  if({condition(inner,lo,hi)})return float4({value},1);\n")
                    out.append(" }\n")
                start=end+1
            return "".join(out)
        s+=min((encode(False),encode(True)),key=len)
        s+=f" return float4({mean},0);\n}}\n"
    s+="""bool settledPreviously(){
 float4 c=hs_pass_convergence_previous.Load(int3(0,0,0));
 return hs_graph_frame>0&&auto_stop>.5&&reset_field<.5&&c.g>.5&&c.r<=convergence_tolerance;
}
"""
    for i,name in enumerate(names[1:5],1):
        prev="state_previous" if i==1 else names[i-1]
        t=f"hs_pass_{prev}"
        s+=f"""float4 PS_{name}(VertData v):TARGET{{
 int2 p=cell(v.uv);
 float4 seed=hs_pass_seed.Load(int3(p,0));
 if(seed.a>.5)return float4(seed.rgb,1);
"""
        if i==1:s+=" if(hs_graph_frame==0||reset_field>.5)return float4(seed.rgb,1);\n"
        s+=f""" float3 old={t}.Load(int3(p,0)).rgb;
 if(settledPreviously())return float4(old,1);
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
    s+=f"""float4 PS_residual(VertData v):TARGET{{
 // Each fragment reduces one 8x8 block; edge tiles clip to valid cells.
 { "if(settledPreviously())return float4(0,0,0,1);" if not texture else "" }
 { "if(!atlasValid())return float4(1,0,0,1);" if texture else "" }
 int2 tile=min(int2(v.uv*float2({tw},{th})),int2({tw-1},{th-1}));
 int2 origin=tile*8;
 float err=0;
 float count=0;
 for(int j=0;j<8;j++){{
  for(int i=0;i<8;i++){{
   int2 p=origin+int2(i,j);
   int x=p.x,y=p.y;
   if(x>={w}||y>={h})continue;
   float4 seed=hs_pass_seed.Load(int3(p,0));
   if(seed.a>.5){{count+=1;continue;}}
   float3 value=hs_pass_state.Load(int3(p,0)).rgb,sum=float3(0,0,0);
   float n=0;
   if(x>0){{sum+=hs_pass_state.Load(int3(p+int2(-1,0),0)).rgb;n+=1;}}
   if(x<{w-1}){{sum+=hs_pass_state.Load(int3(p+int2(1,0),0)).rgb;n+=1;}}
   if(y>0){{sum+=hs_pass_state.Load(int3(p+int2(0,-1),0)).rgb;n+=1;}}
   if(y<{h-1}){{sum+=hs_pass_state.Load(int3(p+int2(0,1),0)).rgb;n+=1;}}
   float3 r=abs(value*n-sum);
   err=max(err,max(r.r,max(r.g,r.b)));
  }}
 }}
 return float4(err,count,0,1);
}}
float4 PS_convergence(VertData v):TARGET{{
 if(v.uv.x<0||v.uv.y<0)return float4(1,0,0,1);
 { "if(settledPreviously())return hs_pass_convergence_previous.Load(int3(0,0,0));" if not texture else "" }
 { "if(!atlasValid())return float4(1,0,0,1);" if texture else "" }
 float err=0;
 float count=0;
 for(int y=0;y<{th};y++){{
  for(int x=0;x<{tw};x++){{
   float4 tile=hs_pass_residual.Load(int3(x,y,0));
   err=max(err,tile.r);
   count+=tile.g;
  }}
 }}
 float stopped=(count>0&&err<=convergence_tolerance&&reset_field<.5&&auto_stop>.5)?1:0;
 return float4(err,stopped,count,1);
}}
"""
    s+=f"""float4 PSFinal(VertData v):TARGET{{
 float4 src=image.Sample(pointS,v.uv);
 float3 base=src.a>.00001?src.rgb/src.a:float3(0,0,0);
 if(effect_mix<=0)return float4(base,src.a);
 { "if(!atlasValid())return float4(base,src.a);" if texture else "" }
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
  else if(diagnostics>=3.5){{
   float4 status=hs_pass_convergence.Load(int3(0,0,0));
   art=float3(1-status.g,status.g,saturate(status.r*10000));
  }}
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
    s+="technique Draw {pass{vertex_shader=VSDefault(v);pixel_shader=PSFinal(v);}}\n"
    if len(s.encode("utf-8"))>MAX_EFFECT_BYTES:
        raise ValueError("GPU constraint shader exceeds the conservative authoring budget; reduce the grid size or curve complexity")
    return s


def effect(doc, extent=48):
    """Compact, self-contained legacy export."""
    return _effect(doc,extent)


def texture_effect(doc, extent=48):
    """Fixed-size shader plus an opaque, 16-bit RGB constraint atlas."""
    doc=dc.validate(doc)
    w,h=grid_size(doc,extent)
    fixed,colors=dh.rasterize(doc,w,h)
    field=np.broadcast_to(colors[fixed].mean(axis=0),colors.shape).copy()
    field[fixed]=colors[fixed]
    codes=np.rint(np.clip(field,0,1)*65535).astype(np.uint16)
    atlas=np.zeros((h+1,3*w,3),np.uint8)
    atlas[:h,:w]=codes>>8
    atlas[:h,w:2*w]=codes&255
    atlas[:h,2*w:]=np.repeat(fixed[:,:,None],3,axis=2)*255
    atlas[h,0]=[68,67,1]
    return _effect(doc,extent,texture=True),atlas


def export_texture(doc, destination, extent=48):
    """Create a new bundle directory. Never overwrite existing artwork."""
    from PIL import Image
    destination=Path(destination)
    shader,atlas=texture_effect(doc,extent)
    buffer=io.BytesIO()
    Image.fromarray(atlas).save(buffer,format="PNG")
    entries={"filter.harmonic.effect":shader.encode(),
             "constraints.png":buffer.getvalue(),
             "README.txt":b"Apply filter.harmonic.effect to a hypershader filter.\nIn Inputs, choose Image for Harmonic Constraint Atlas and select constraints.png.\nKeep both files; toggle Reset Field on and off after changing an atlas.\n"}
    destination.mkdir()
    created=[]
    try:
        for name,data in entries.items():
            path=destination/name
            with path.open("xb") as fp:
                created.append(path)
                fp.write(data)
    except Exception:
        for path in created:
            path.unlink(missing_ok=True)
        try:destination.rmdir()
        except OSError:pass
        raise

def update_texture(doc, destination, extent=48):
    """Atomically publish edited constraints into an explicitly selected bundle."""
    from PIL import Image
    destination=Path(destination)
    effect=destination/"filter.harmonic.effect"
    png=destination/"constraints.png"
    shader,atlas=texture_effect(doc,extent)
    if effect.is_symlink() or png.is_symlink() or not effect.is_file() or not png.is_file():
        raise ValueError("select an existing exported texture bundle (regular files only)")
    with effect.open("rb") as fp:
        previous=fp.read(MAX_EFFECT_BYTES+1)
    if previous!=shader.encode():
        raise ValueError("bundle shader does not match this grid or aspect/exporter version; export a new bundle")
    # Write in the same directory so the completed PNG replaces the old
    # one atomically. Never touch the shader or original document.
    name=None
    try:
        with tempfile.NamedTemporaryFile(dir=destination,prefix=".constraints-",suffix=".png",delete=False) as fp:
            name=fp.name
            Image.fromarray(atlas).save(fp,format="PNG")
            fp.flush()
            os.fsync(fp.fileno())
        os.replace(name,png)
    finally:
        if name is not None:
            Path(name).unlink(missing_ok=True)
