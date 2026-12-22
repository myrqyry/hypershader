// Shared original procedural atmosphere helpers.
uniform float4x4 ViewProj;
uniform float3 hs_resolution;
uniform float hs_time;
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VSDefault(VertData v){v.pos=mul(float4(v.pos.xyz,1.0),ViewProj);return v;}
float hash21(float2 p){
 float3 p3=frac(float3(p.xyx)*0.1031);
 p3+=dot(p3,p3.yzx+33.33);
 return frac((p3.x+p3.y)*p3.z);
}
float noise21(float2 p){
 float2 i=floor(p),f=frac(p);f=f*f*(3.0-2.0*f);
 return lerp(lerp(hash21(i),hash21(i+float2(1,0)),f.x),lerp(hash21(i+float2(0,1)),hash21(i+float2(1,1)),f.x),f.y);
}
float fbm(float2 p){
 float sum=0.0,amp=0.5;
 for(int i=0;i<5;i++){sum+=amp*noise21(p);p=float2(0.8*p.x-0.6*p.y,0.6*p.x+0.8*p.y)*2.03+float2(17.1,9.2);amp*=0.5;}
 return sum;
}
float2 centered(float2 uv){return (uv-0.5)*float2(hs_resolution.x/max(hs_resolution.y,1.0),1.0);}
float3 displayMap(float3 light,float exposure){float3 c=max(light,0.0)*exp2(exposure);return pow(c/(1.0+c),float3(1.0/2.2,1.0/2.2,1.0/2.2));}
float stars(float2 uv,float density,float size,float seed){
 float2 q=uv*max(density,1.0)+float2(seed,seed*0.731),cell=floor(q),f=frac(q);
 float chance=hash21(cell);float2 offset=float2(hash21(cell+float2(11,7)),hash21(cell+float2(5,19)))*0.64+0.18;
 float d=length(f-offset);return (1.0-smoothstep(size*0.35,max(size,0.005),d))*smoothstep(0.78,0.98,chance);
}
