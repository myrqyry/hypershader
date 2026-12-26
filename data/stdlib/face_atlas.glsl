// Stable face atlas lookup. Declare hs_face_surface, hs_face_triangles,
// hs_face_uv (texture2d), hs_face_present and hs_face_uv_ready (float).
// Returns atlas UV in RG and valid coverage in B.
#ifndef HS_FACE_ATLAS_GLSL
#define HS_FACE_ATLAS_GLSL
float3 hs_face_art_uv(float2 screen_uv){
    if(hs_face_present<0.5||hs_face_uv_ready<0.5)return float3(0,0,0);
    // Discrete triangle IDs and their weights must never be bilinearly mixed.
    float4 face=hs_face_surface.Load(int3(clamp(int2(screen_uv*256.0),int2(0,0),int2(255,255)),0));
    if(face.a<0.5)return float3(0,0,0);
    int triangle=int(floor(face.r*898.0));
    if(triangle<0||triangle>=898)return float3(0,0,0);
    float3 ids=hs_face_triangles.Load(int3(triangle,0,0)).rgb;
    if(min(min(ids.x,ids.y),ids.z)<0.0||max(max(ids.x,ids.y),ids.z)>467.0)return float3(0,0,0);
    float3 weights=max(float3(face.g,face.b,1.0-face.g-face.b),0.0);
    weights/=max(dot(weights,float3(1,1,1)),0.00001);
    float2 uv=hs_face_uv.Load(int3(int(ids.x),0,0)).rg*weights.x+
              hs_face_uv.Load(int3(int(ids.y),0,0)).rg*weights.y+
              hs_face_uv.Load(int3(int(ids.z),0,0)).rg*weights.z;
    return float3(uv,1.0);
}
#endif
