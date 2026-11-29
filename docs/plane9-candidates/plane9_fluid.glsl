// Original discrete pressure projection in cell units. No external code.
// Forward pressure gradient / backward face divergence; closed normal boundaries.
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float3 hs_resolution;
uniform float hs_time;
uniform int hs_graph_frame;
uniform int hs_pass_predict_order=0;
uniform int hs_pass_predict_divisor=4;
uniform int hs_pass_predict_format=1;
uniform int hs_pass_predict_transient=1;
uniform int hs_pass_predict_last_use=8;
uniform texture2d hs_pass_predict;
uniform float3 hs_pass_predict_resolution;
uniform int hs_pass_p0_order=1;
uniform int hs_pass_p0_divisor=4;
uniform int hs_pass_p0_format=1;
uniform int hs_pass_p0_transient=1;
uniform int hs_pass_p0_last_use=2;
uniform texture2d hs_pass_p0;
uniform float3 hs_pass_p0_resolution;
uniform int hs_pass_p1_order=2;
uniform int hs_pass_p1_divisor=4;
uniform int hs_pass_p1_format=1;
uniform int hs_pass_p1_transient=1;
uniform int hs_pass_p1_last_use=3;
uniform texture2d hs_pass_p1;
uniform float3 hs_pass_p1_resolution;
uniform int hs_pass_p2_order=3;
uniform int hs_pass_p2_divisor=4;
uniform int hs_pass_p2_format=1;
uniform int hs_pass_p2_transient=1;
uniform int hs_pass_p2_last_use=4;
uniform texture2d hs_pass_p2;
uniform float3 hs_pass_p2_resolution;
uniform int hs_pass_p3_order=4;
uniform int hs_pass_p3_divisor=4;
uniform int hs_pass_p3_format=1;
uniform int hs_pass_p3_transient=1;
uniform int hs_pass_p3_last_use=5;
uniform texture2d hs_pass_p3;
uniform float3 hs_pass_p3_resolution;
uniform int hs_pass_p4_order=5;
uniform int hs_pass_p4_divisor=4;
uniform int hs_pass_p4_format=1;
uniform int hs_pass_p4_transient=1;
uniform int hs_pass_p4_last_use=6;
uniform texture2d hs_pass_p4;
uniform float3 hs_pass_p4_resolution;
uniform int hs_pass_velocity_order=6;
uniform int hs_pass_velocity_divisor=4;
uniform int hs_pass_velocity_format=1;
uniform texture2d hs_pass_velocity;
uniform texture2d hs_pass_velocity_previous;
uniform float3 hs_pass_velocity_resolution;
uniform int hs_pass_dye_order=7;
uniform int hs_pass_dye_divisor=4;
uniform int hs_pass_dye_format=1;
uniform texture2d hs_pass_dye;
uniform texture2d hs_pass_dye_previous;
uniform float3 hs_pass_dye_resolution;
sampler_state fluidSampler {Filter=Linear;AddressU=Clamp;AddressV=Clamp;};
sampler_state cellSampler {Filter=Point;AddressU=Clamp;AddressV=Clamp;};
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VSDefault(VertData v){VertData o;o.pos=mul(float4(v.pos.xyz,1),ViewProj);o.uv=v.uv;return o;}
float2 cellSize(){return 1.0/max(hs_pass_predict_resolution.xy,float2(1,1));}
float2 closedFaces(float2 velocity,float2 uv,float2 px){
 if(uv.x>1.0-px.x)velocity.x=0;
 if(uv.y>1.0-px.y)velocity.y=0;
 return velocity;
}
float divergence_predict(float2 uv,float2 px){
 float2 center=hs_pass_predict.Sample(cellSampler,uv).rg;
 float left=uv.x<px.x?0:hs_pass_predict.Sample(cellSampler,uv-float2(px.x,0)).r;
 float top=uv.y<px.y?0:hs_pass_predict.Sample(cellSampler,uv-float2(0,px.y)).g;
 return center.x-left+center.y-top;
}
float divergence_velocity(float2 uv,float2 px){
 float2 center=hs_pass_velocity.Sample(cellSampler,uv).rg;
 float left=uv.x<px.x?0:hs_pass_velocity.Sample(cellSampler,uv-float2(px.x,0)).r;
 float top=uv.y<px.y?0:hs_pass_velocity.Sample(cellSampler,uv-float2(0,px.y)).g;
 return center.x-left+center.y-top;
}
float pressureSum_p0(float2 uv,float2 px){
 return hs_pass_p0.Sample(cellSampler,uv-float2(px.x,0)).r+
 hs_pass_p0.Sample(cellSampler,uv+float2(px.x,0)).r+
 hs_pass_p0.Sample(cellSampler,uv-float2(0,px.y)).r+
 hs_pass_p0.Sample(cellSampler,uv+float2(0,px.y)).r;
}
float pressureSum_p1(float2 uv,float2 px){
 return hs_pass_p1.Sample(cellSampler,uv-float2(px.x,0)).r+
 hs_pass_p1.Sample(cellSampler,uv+float2(px.x,0)).r+
 hs_pass_p1.Sample(cellSampler,uv-float2(0,px.y)).r+
 hs_pass_p1.Sample(cellSampler,uv+float2(0,px.y)).r;
}
float pressureSum_p2(float2 uv,float2 px){
 return hs_pass_p2.Sample(cellSampler,uv-float2(px.x,0)).r+
 hs_pass_p2.Sample(cellSampler,uv+float2(px.x,0)).r+
 hs_pass_p2.Sample(cellSampler,uv-float2(0,px.y)).r+
 hs_pass_p2.Sample(cellSampler,uv+float2(0,px.y)).r;
}
float pressureSum_p3(float2 uv,float2 px){
 return hs_pass_p3.Sample(cellSampler,uv-float2(px.x,0)).r+
 hs_pass_p3.Sample(cellSampler,uv+float2(px.x,0)).r+
 hs_pass_p3.Sample(cellSampler,uv-float2(0,px.y)).r+
 hs_pass_p3.Sample(cellSampler,uv+float2(0,px.y)).r;
}
float2 emitter(float t){return float2(0.5+0.27*sin(t*0.73),0.52+0.24*cos(t*0.57));}
float4 Predict(VertData v):TARGET{
 float2 uv=v.uv,px=cellSize();
 float2 prev=hs_graph_frame==0?float2(0,0):hs_pass_velocity_previous.Sample(fluidSampler,uv).rg;
 float2 adv=hs_graph_frame==0?float2(0,0):hs_pass_velocity_previous.Sample(fluidSampler,uv-prev*px).rg;
 float2 q=uv-emitter(hs_time),q2=uv-emitter(hs_time+3.0);
 float envelope=exp(-dot(q,q)*52.0),e2=exp(-dot(q2,q2)*45.0);
 float drive=fluidDrive();
 float2 gravity=float2(cos(hs_time*0.46),sin(hs_time*0.39));
 // Local expansion and asymmetric swirl create both divergent and rotational force.
 float2 force=(q*6.0+float2(-q.y,q.x)*4.0+gravity*0.3)*envelope;
 force+=(q2*5.0-float2(-q2.y,q2.x)*6.0-gravity*0.2)*e2;
 float2 velocity=clamp(adv*velocity_decay+force*force_strength*drive,float2(-1.6,-1.6),float2(1.6,1.6));
 return float4(closedFaces(velocity,uv,px),0,1);
}
float4 Pressure0(VertData v):TARGET {
 float2 uv=v.uv;float2 px=cellSize();float div=divergence_predict(uv,px);
 float p=-div*0.25;
 return float4(p,0,0,1);
}
float4 Pressure1(VertData v):TARGET {
 float2 uv=v.uv;float2 px=cellSize();float div=divergence_predict(uv,px);
 float p=(pressureSum_p0(uv,px)-div)*0.25;
 return float4(p,0,0,1);
}
float4 Pressure2(VertData v):TARGET {
 float2 uv=v.uv;float2 px=cellSize();float div=divergence_predict(uv,px);
 float p=(pressureSum_p1(uv,px)-div)*0.25;
 return float4(p,0,0,1);
}
float4 Pressure3(VertData v):TARGET {
 float2 uv=v.uv;float2 px=cellSize();float div=divergence_predict(uv,px);
 float p=(pressureSum_p2(uv,px)-div)*0.25;
 return float4(p,0,0,1);
}
float4 Pressure4(VertData v):TARGET {
 float2 uv=v.uv;float2 px=cellSize();float div=divergence_predict(uv,px);
 float p=(pressureSum_p3(uv,px)-div)*0.25;
 return float4(p,0,0,1);
}
float4 Project(VertData v):TARGET{
 float2 uv=v.uv,px=cellSize();
 float p=hs_pass_p4.Sample(cellSampler,uv).r;
 float2 grad=float2(hs_pass_p4.Sample(cellSampler,uv+float2(px.x,0)).r-p,hs_pass_p4.Sample(cellSampler,uv+float2(0,px.y)).r-p);
 float2 velocity=hs_pass_predict.Sample(cellSampler,uv).rg-grad;
 return float4(closedFaces(velocity,uv,px),0,1);
}
float4 Dye(VertData v):TARGET{
 float2 uv=v.uv,px=cellSize();
 float2 velocity=hs_pass_velocity.Sample(fluidSampler,uv).rg;
 float3 prev=hs_graph_frame==0?float3(0,0,0):hs_pass_dye_previous.Sample(fluidSampler,uv-velocity*px).rgb;
 float2 q=uv-emitter(hs_time),q2=uv-emitter(hs_time+3.0);
 float a=exp(-dot(q,q)*190.0),b=exp(-dot(q2,q2)*250.0);
 float hue=0.5+0.5*sin(hs_time*0.65);
 float3 c1=lerp(float3(0.08,0.75,0.98),float3(0.9,0.2,0.65),hue);
 float3 c2=lerp(float3(0.9,0.45,0.06),float3(0.3,0.2,1.0),hue);
 return float4(min(prev*dye_decay+(a*c1+b*c2)*fluidDrive()*pigment*0.15,float3(3,3,3)),1);
}
float density(float2 uv){return dot(hs_pass_dye.Sample(fluidSampler,uv).rgb,float3(0.3,0.5,0.2));}
float4 Final(VertData v):TARGET{
 float2 uv=v.uv,px=cellSize();
 float4 src=image.Sample(fluidSampler,uv);
 if(effect_mix<=0.0)return src;
 if(debug_divergence>0.5){
  // Use exact solver-grid centers so measured red and green use identical stencils.
  float2 center=(floor(uv/px)+0.5)*px;
  float before=abs(divergence_predict(center,px));
  float after=abs(divergence_velocity(center,px));
  return float4(saturate(before*0.35),saturate(after*0.35),0,1);
 }
 float2 bend=float2(density(uv+float2(px.x,0))-density(uv-float2(px.x,0)),density(uv+float2(0,px.y))-density(uv-float2(0,px.y)));
 float3 dye=1.0-exp(-hs_pass_dye.Sample(fluidSampler,uv).rgb);
 float3 refracted=image.Sample(fluidSampler,uv+bend*refraction*0.16).rgb;
 float3 col=saturate(refracted*(1.0-dye*0.35)+dye*0.9+clamp((bend.x-bend.y)*0.12,-0.1,0.1));
 return float4(lerp(src.rgb,col,effect_mix),src.a);
}
technique Pass_predict {pass {vertex_shader=VSDefault(v);pixel_shader=Predict(v);}}
technique Pass_p0 {pass {vertex_shader=VSDefault(v);pixel_shader=Pressure0(v);}}
technique Pass_p1 {pass {vertex_shader=VSDefault(v);pixel_shader=Pressure1(v);}}
technique Pass_p2 {pass {vertex_shader=VSDefault(v);pixel_shader=Pressure2(v);}}
technique Pass_p3 {pass {vertex_shader=VSDefault(v);pixel_shader=Pressure3(v);}}
technique Pass_p4 {pass {vertex_shader=VSDefault(v);pixel_shader=Pressure4(v);}}
technique Pass_velocity {pass {vertex_shader=VSDefault(v);pixel_shader=Project(v);}}
technique Pass_dye {pass {vertex_shader=VSDefault(v);pixel_shader=Dye(v);}}
technique Draw {pass {vertex_shader=VSDefault(v);pixel_shader=Final(v);}}
