// Shared native coarse-to-fine reconstruction passes. Controls are declared by each effect.
uniform int hs_pass_seed_order = 0;
uniform int hs_pass_seed_divisor = 4;
uniform int hs_pass_seed_format = 1;
uniform int hs_pass_seed_transient = 1;
uniform int hs_pass_seed_last_use = 8;
uniform texture2d hs_pass_seed;
uniform int hs_pass_coarse_order = 1;
uniform int hs_pass_coarse_divisor = 8;
uniform int hs_pass_coarse_format = 1;
uniform int hs_pass_coarse_transient = 1;
uniform int hs_pass_coarse_last_use = 3;
uniform texture2d hs_pass_coarse;
uniform int hs_pass_c1_order = 2;
uniform int hs_pass_c1_divisor = 8;
uniform int hs_pass_c1_format = 1;
uniform int hs_pass_c1_transient = 1;
uniform int hs_pass_c1_last_use = 3;
uniform texture2d hs_pass_c1;
uniform int hs_pass_c2_order = 3;
uniform int hs_pass_c2_divisor = 8;
uniform int hs_pass_c2_format = 1;
uniform int hs_pass_c2_transient = 1;
uniform int hs_pass_c2_last_use = 4;
uniform texture2d hs_pass_c2;
uniform int hs_pass_lift_order = 4;
uniform int hs_pass_lift_divisor = 4;
uniform int hs_pass_lift_format = 1;
uniform int hs_pass_lift_transient = 1;
uniform int hs_pass_lift_last_use = 5;
uniform texture2d hs_pass_lift;
uniform int hs_pass_f1_order = 5;
uniform int hs_pass_f1_divisor = 4;
uniform int hs_pass_f1_format = 1;
uniform int hs_pass_f1_transient = 1;
uniform int hs_pass_f1_last_use = 6;
uniform texture2d hs_pass_f1;
uniform int hs_pass_f2_order = 6;
uniform int hs_pass_f2_divisor = 4;
uniform int hs_pass_f2_format = 1;
uniform int hs_pass_f2_transient = 1;
uniform int hs_pass_f2_last_use = 7;
uniform texture2d hs_pass_f2;
uniform int hs_pass_f3_order = 7;
uniform int hs_pass_f3_divisor = 4;
uniform int hs_pass_f3_format = 1;
uniform int hs_pass_f3_transient = 1;
uniform int hs_pass_f3_last_use = 8;
uniform texture2d hs_pass_f3;
sampler_state pointS {Filter=Point;AddressU=Clamp;AddressV=Clamp;};
sampler_state linearS {Filter=Linear;AddressU=Clamp;AddressV=Clamp;};
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VSDefault(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
float3 straight(float4 c){return c.a>.00001?c.rgb/c.a:float3(0,0,0);}
float edgeDiff(float4 c,float4 n){return max(length(straight(c)-straight(n))*.57735027,abs(c.a-n.a));}
float4 PSSeed(VertData v):TARGET{
 float2 uv=v.uv,px=1/hs_pass_seed_resolution.xy;
 float4 c=image.Sample(pointS,uv);
 float e=max(max(edgeDiff(c,image.Sample(pointS,uv+float2(px.x,0))),edgeDiff(c,image.Sample(pointS,uv-float2(px.x,0)))),max(edgeDiff(c,image.Sample(pointS,uv+float2(0,px.y))),edgeDiff(c,image.Sample(pointS,uv-float2(0,px.y)))));
 float2 cell=floor(uv*hs_pass_seed_resolution.xy);
 float stepSize=max(4,floor(anchor_spacing+.5));
 float2 rem=cell-stepSize*floor(cell/stepSize);
 float anchor=rem.x<.5&&rem.y<.5?1:0;
 float fixedPoint=max(anchor,step(edge_threshold,e));
 // Keep the original guide in RGB even for unconstrained cells.
 return float4(straight(c),fixedPoint);
}
float4 PSCoarse(VertData v):TARGET{
 float2 p=.25/hs_pass_coarse_resolution.xy,uv=v.uv;
 float4 a=hs_pass_seed.Sample(pointS,uv+float2(-p.x,-p.y)),b=hs_pass_seed.Sample(pointS,uv+float2(p.x,-p.y)),c=hs_pass_seed.Sample(pointS,uv+float2(-p.x,p.y)),d=hs_pass_seed.Sample(pointS,uv+p);
 float count=a.a+b.a+c.a+d.a;
 float3 rgb=count>.5?(a.rgb*a.a+b.rgb*b.a+c.rgb*c.a+d.rgb*d.a)/max(count,1):(a.rgb+b.rgb+c.rgb+d.rgb)*.25;
 return float4(rgb,step(.5,count));
}
float guideWeight(float3 a,float3 b){float3 delta=a-b;return exp2(-edge_stop*dot(delta,delta));}
float4 PSC1(VertData v):TARGET{
 float2 uv=v.uv,px=1/hs_pass_coarse_resolution.xy;
 float4 fixedPoint=hs_pass_coarse.Sample(pointS,uv);
 if(fixedPoint.a>.5)return fixedPoint;
 float3 old=hs_pass_coarse.Sample(pointS,uv).rgb,sum=old;float total=1;
 for(int i=0;i<4;i++){
  float2 off=i==0?float2(px.x,0):(i==1?float2(-px.x,0):(i==2?float2(0,px.y):float2(0,-px.y)));
  float2 at=uv+off;
  float w=guideWeight(fixedPoint.rgb,hs_pass_coarse.Sample(pointS,at).rgb);
  sum+=w*hs_pass_coarse.Sample(pointS,at).rgb;total+=w;
 }
 return float4(lerp(old,sum/total,relaxation),0);
}
float4 PSC2(VertData v):TARGET{
 float2 uv=v.uv,px=1/hs_pass_coarse_resolution.xy;
 float4 fixedPoint=hs_pass_coarse.Sample(pointS,uv);
 if(fixedPoint.a>.5)return fixedPoint;
 float3 old=hs_pass_c1.Sample(pointS,uv).rgb,sum=old;float total=1;
 for(int i=0;i<4;i++){
  float2 off=i==0?float2(px.x,0):(i==1?float2(-px.x,0):(i==2?float2(0,px.y):float2(0,-px.y)));
  float2 at=uv+off;
  float w=guideWeight(fixedPoint.rgb,hs_pass_coarse.Sample(pointS,at).rgb);
  sum+=w*hs_pass_c1.Sample(pointS,at).rgb;total+=w;
 }
 return float4(lerp(old,sum/total,relaxation),0);
}
float4 PSLift(VertData v):TARGET{
 float4 seed=hs_pass_seed.Sample(pointS,v.uv);
 if(seed.a>.5)return seed;
 return float4(hs_pass_c2.Sample(linearS,v.uv).rgb,0);
}
float4 PSF1(VertData v):TARGET{
 float2 uv=v.uv,px=1/hs_pass_seed_resolution.xy;
 float4 fixedPoint=hs_pass_seed.Sample(pointS,uv);
 if(fixedPoint.a>.5)return fixedPoint;
 float3 old=hs_pass_lift.Sample(pointS,uv).rgb,sum=old;float total=1;
 for(int i=0;i<4;i++){
  float2 off=i==0?float2(px.x,0):(i==1?float2(-px.x,0):(i==2?float2(0,px.y):float2(0,-px.y)));
  float2 at=uv+off;
  float w=guideWeight(fixedPoint.rgb,hs_pass_seed.Sample(pointS,at).rgb);
  sum+=w*hs_pass_lift.Sample(pointS,at).rgb;total+=w;
 }
 return float4(lerp(old,sum/total,relaxation),0);
}
float4 PSF2(VertData v):TARGET{
 float2 uv=v.uv,px=1/hs_pass_seed_resolution.xy;
 float4 fixedPoint=hs_pass_seed.Sample(pointS,uv);
 if(fixedPoint.a>.5)return fixedPoint;
 float3 old=hs_pass_f1.Sample(pointS,uv).rgb,sum=old;float total=1;
 for(int i=0;i<4;i++){
  float2 off=i==0?float2(px.x,0):(i==1?float2(-px.x,0):(i==2?float2(0,px.y):float2(0,-px.y)));
  float2 at=uv+off;
  float w=guideWeight(fixedPoint.rgb,hs_pass_seed.Sample(pointS,at).rgb);
  sum+=w*hs_pass_f1.Sample(pointS,at).rgb;total+=w;
 }
 return float4(lerp(old,sum/total,relaxation),0);
}
float4 PSF3(VertData v):TARGET{
 float2 uv=v.uv,px=1/hs_pass_seed_resolution.xy;
 float4 fixedPoint=hs_pass_seed.Sample(pointS,uv);
 if(fixedPoint.a>.5)return fixedPoint;
 float3 old=hs_pass_f2.Sample(pointS,uv).rgb,sum=old;float total=1;
 for(int i=0;i<4;i++){
  float2 off=i==0?float2(px.x,0):(i==1?float2(-px.x,0):(i==2?float2(0,px.y):float2(0,-px.y)));
  float2 at=uv+off;
  float w=guideWeight(fixedPoint.rgb,hs_pass_seed.Sample(pointS,at).rgb);
  sum+=w*hs_pass_f2.Sample(pointS,at).rgb;total+=w;
 }
 return float4(lerp(old,sum/total,relaxation),0);
}
technique Pass_seed {pass{vertex_shader=VSDefault(v);pixel_shader=PSSeed(v);}}
technique Pass_coarse {pass{vertex_shader=VSDefault(v);pixel_shader=PSCoarse(v);}}
technique Pass_c1 {pass{vertex_shader=VSDefault(v);pixel_shader=PSC1(v);}}
technique Pass_c2 {pass{vertex_shader=VSDefault(v);pixel_shader=PSC2(v);}}
technique Pass_lift {pass{vertex_shader=VSDefault(v);pixel_shader=PSLift(v);}}
technique Pass_f1 {pass{vertex_shader=VSDefault(v);pixel_shader=PSF1(v);}}
technique Pass_f2 {pass{vertex_shader=VSDefault(v);pixel_shader=PSF2(v);}}
technique Pass_f3 {pass{vertex_shader=VSDefault(v);pixel_shader=PSF3(v);}}
