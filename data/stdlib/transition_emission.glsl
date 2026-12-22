// Original shared transition erosion field and threshold mapping.
float hash2(float2 p){
 float3 p3=frac(float3(p.xyx)*0.1031);
 p3+=dot(p3,p3.yzx+33.33);
 return frac((p3.x+p3.y)*p3.z);
}
float noise2(float2 p){float2 i=floor(p),f=frac(p);f=f*f*(3-2*f);return lerp(lerp(hash2(i),hash2(i+float2(1,0)),f.x),lerp(hash2(i+float2(0,1)),hash2(i+1),f.x),f.y);}
float hs_emission_field(float2 uv,float2 m,float scale,float bx,float by){
 float2 q=uv*m*scale;
 float n=noise2(q)*.57+noise2(q*2.1+17.3)*.29+noise2(q*4.3-9.2)*.14;
 return saturate(n+(uv.x-.5)*bx*.45+(uv.y-.5)*by*.45);
}

float hs_emission_threshold(float progress,float curve,float width){
 float t=saturate(progress+curve*progress*(1-progress));
 return lerp(-2*width,1+2*width,t);
}
