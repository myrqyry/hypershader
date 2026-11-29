// Original fixed-capacity GPU particle state and trail renderer.
// 8x8 logical cells, each storing position.xy and velocity.xy in signed FP16.
// Requires output >=64x64 for the 1/8 state atlas. No host changes.
uniform float4x4 ViewProj;
uniform float3 hs_resolution;
uniform int hs_graph_frame;
sampler_state simSampler {Filter=Linear;AddressU=Clamp;AddressV=Clamp;};
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VSDefault(VertData v){VertData o;o.pos=mul(float4(v.pos.xyz,1),ViewProj);o.uv=v.uv;return o;}
uniform int hs_pass_particles_order=0;
uniform int hs_pass_particles_divisor=8;
uniform int hs_pass_particles_format=1;
uniform texture2d hs_pass_particles;
uniform texture2d hs_pass_particles_previous;
uniform float3 hs_pass_particles_resolution;
uniform int hs_pass_trails_order=1;
uniform int hs_pass_trails_divisor=4;
uniform int hs_pass_trails_format=1;
uniform texture2d hs_pass_trails;
uniform texture2d hs_pass_trails_previous;
uniform float3 hs_pass_trails_resolution;
uniform int hs_pass_glow_order=2;
uniform int hs_pass_glow_divisor=8;
uniform int hs_pass_glow_format=1;
uniform int hs_pass_glow_transient=1;
uniform texture2d hs_pass_glow;
uniform float3 hs_pass_glow_resolution;

sampler_state stateSampler {Filter=Point;AddressU=Clamp;AddressV=Clamp;};
float rnd(float n){return frac(sin(n*17.731+7.234)*43758.5453);}
float2 slot(float id){return (float2(frac(id/8.0)*8.0,floor(id/8.0))+0.5)/8.0;}
float4 UpdateParticles(VertData v):TARGET{
 float2 tile=min(floor(v.uv*8.0),float2(7,7));
 float id=tile.x+tile.y*8.0;
 float2 address=(tile+0.5)/8.0;
 if(hs_pass_particles_resolution.x<8.0||hs_pass_particles_resolution.y<8.0)return float4(-2,-2,0,0);
 float4 old=hs_graph_frame==0?float4(-2,-2,0,0):hs_pass_particles_previous.Sample(stateSampler,address);
 float frame=float(hs_graph_frame);
 float interval=60.0+floor(rnd(id+20.0)*52.0);
 float birth=frac((frame+floor(id*13.0))/interval)*interval;
 float alive=step(0.0,old.x)*step(old.x,1.0)*step(0.0,old.y)*step(old.y,1.0);
 float drive=particleDrive();
 if(alive<0.5||birth<1.0){
  float epoch=floor((frame+floor(id*13.0))/interval);
  if(drive<=0.001||rnd(id*43.0+epoch*23.0)>saturate(drive))return float4(-2,-2,0,0);
  float2 p=particleEmitter(id,hs_time);
  float a=rnd(id*2.0+epoch*5.0)*6.2831853;
  float2 vel=particleBirthVelocity(id,p,hs_time,a)*motion_speed;
  return float4(p,vel);
 }
 float2 q=old.xy;
 float2 force=particleForce(q,id,hs_time)*0.00045*motion_speed;
 float2 velocity=clamp(old.zw*0.97+force,float2(-0.018,-0.018),float2(0.018,0.018));
 float2 pos=q+velocity;
 if(pos.x<0.0||pos.x>1.0||pos.y<0.0||pos.y>1.0)return float4(-2,-2,0,0);
 return float4(pos,velocity);
}
float4 Trail(VertData v):TARGET{
 float2 uv=v.uv;
 float3 old=hs_graph_frame==0?float3(0,0,0):hs_pass_trails_previous.Sample(simSampler,uv).rgb;
 float3 color=float3(0,0,0);
 float aspect=hs_resolution.x/max(hs_resolution.y,1.0);
 if(hs_pass_particles_resolution.x>=8.0&&hs_pass_particles_resolution.y>=8.0){
  for(int i=0;i<64;i++){
   float id=float(i);
   float4 state=hs_pass_particles.Sample(stateSampler,slot(id));
   if(state.x>=0.0&&state.x<=1.0&&state.y>=0.0&&state.y<=1.0){
    float2 delta=(uv-state.xy)*float2(aspect,1.0);
    float2 tail=state.zw*float2(aspect,1.0)*2.0;
    float k=saturate(dot(delta,-tail)/max(dot(tail,tail),0.000001));
    float2 q=delta+tail*k;
    float rad=particle_radius*(0.7+0.6*rnd(id));
    float core=exp(-dot(q,q)/max(rad*rad,0.000001));
    float halo=exp(-dot(delta,delta)/max(rad*rad*5.0,0.000001))*0.12;
    color+=particleColor(id)*(core+halo)*particle_light*0.18;
   }
  }
 }
 return float4(min(old*trail_decay+color,float3(3,3,3)),1);
}
float4 Glow(VertData v):TARGET{
 float2 px=2.0/max(hs_pass_trails_resolution.xy,float2(1,1));
 float3 col=float3(0,0,0);
 for(int y=-1;y<=1;y++){for(int x=-1;x<=1;x++)col+=hs_pass_trails.Sample(simSampler,v.uv+float2(float(x),float(y))*px).rgb/9.0;}
 return float4(col,1);
}
float4 Final(VertData v):TARGET{
 float3 c=hs_pass_trails.Sample(simSampler,v.uv).rgb+hs_pass_glow.Sample(simSampler,v.uv).rgb*glow;
 return float4(saturate((1.0-exp(-c))*brightness),1);
}
technique Pass_particles {pass {vertex_shader=VSDefault(v);pixel_shader=UpdateParticles(v);}}
technique Pass_trails {pass {vertex_shader=VSDefault(v);pixel_shader=Trail(v);}}
technique Pass_glow {pass {vertex_shader=VSDefault(v);pixel_shader=Glow(v);}}
technique Draw {pass {vertex_shader=VSDefault(v);pixel_shader=Final(v);}}
