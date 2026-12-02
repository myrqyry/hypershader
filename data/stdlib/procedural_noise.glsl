// Original HyperShader multidimensional value-noise helpers.
// FastNoise2-inspired composition; no upstream implementation copied.
// Legacy noise.glsl remains unchanged.
#ifndef HS_PROCEDURAL_NOISE
#define HS_PROCEDURAL_NOISE
float hs_pn_hash(float4 p){
    p=frac(p*float4(0.1031,0.1030,0.0973,0.1099));
    p+=dot(p,p.wzxy+19.19);
    return frac((p.x+p.y)*(p.z+p.w));
}
float3 hs_pn_fade3(float3 f){return f*f*f*(f*(f*6.0-15.0)+10.0);}
float hs_pn_cube(float3 i,float3 u,float w){
    float a=lerp(hs_pn_hash(float4(i,w)),hs_pn_hash(float4(i+float3(1,0,0),w)),u.x);
    float b=lerp(hs_pn_hash(float4(i+float3(0,1,0),w)),hs_pn_hash(float4(i+float3(1,1,0),w)),u.x);
    float c=lerp(hs_pn_hash(float4(i+float3(0,0,1),w)),hs_pn_hash(float4(i+float3(1,0,1),w)),u.x);
    float d=lerp(hs_pn_hash(float4(i+float3(0,1,1),w)),hs_pn_hash(float4(i+float3(1,1,1),w)),u.x);
    return lerp(lerp(a,b,u.y),lerp(c,d,u.y),u.z);
}
float hs_noise3(float3 p){
    return hs_pn_cube(floor(p),hs_pn_fade3(frac(p)),0.0);
}
float hs_noise4(float4 p){
    float4 i=floor(p),f=frac(p);
    float w=f.w*f.w*f.w*(f.w*(f.w*6.0-15.0)+10.0);
    float3 u=hs_pn_fade3(f.xyz);
    return lerp(hs_pn_cube(i.xyz,u,i.w),hs_pn_cube(i.xyz,u,i.w+1.0),w);
}
// Normalized [0,1], 1..5 octaves; ridged mode folds around the midpoint.
float hs_fractal4(float4 p,int octaves,bool ridged){
    float sum=0.0,norm=0.0,amp=1.0;
    for(int i=0;i<5;i++){
        if(i>=max(octaves,1))break;
        float n=hs_noise4(p);
        if(ridged)n=1.0-abs(2.0*n-1.0);
        sum+=n*amp;norm+=amp;
        p=p*2.0+float4(13.1,7.7,23.3,5.9);amp*=0.5;
    }
    return saturate(sum/norm);
}
float hs_fractal3(float3 p,int octaves){
    float sum=0.0,norm=0.0,amp=1.0;
    for(int i=0;i<5;i++){
        if(i>=max(octaves,1))break;
        sum+=hs_noise3(p)*amp;norm+=amp;
        p=p*2.0+float3(13.1,7.7,23.3);amp*=0.5;
    }
    return saturate(sum/norm);
}
// F1 distance in a 3x3 neighborhood with bounded feature jitter.
float hs_cellular2(float2 p){
    float2 i=floor(p),f=frac(p);float nearest=8.0;
    for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
        float2 o=float2(float(x),float(y)),c=i+o;
        float2 j=float2(hs_pn_hash(float4(c,17.0,3.0)),hs_pn_hash(float4(c,5.0,29.0)));
        float2 d=o+0.25+0.5*j-f;
        nearest=min(nearest,dot(d,d));
    }
    return saturate(sqrt(nearest));
}
float2 hs_domain_warp4(float4 p,float strength){
    if(strength<=0.0)return p.xy;
    float2 d=float2(hs_noise4(p+float4(8.3,19.1,3.7,5.2)),hs_noise4(p+float4(31.7,2.5,11.1,17.6)));
    return p.xy+(d*2.0-1.0)*strength;
}
#endif
