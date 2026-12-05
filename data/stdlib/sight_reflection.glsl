// Shared relative-depth geometry and reflection intersection; original hypershader implementation.
float depthAt(float2 uv) { return saturate(hs_sight_depth.Sample(linearClamp,uv).r); }

// Reject samples on the far side of depth discontinuities. Use one-sided
// estimates at silhouettes and borders instead of treating them as steep walls.
float slope(float center,float minus,float plus,float span,float wm,float wp) {
    float tolerance=max(edge_tolerance,0.01);
    wm*=1.0-smoothstep(tolerance*0.5,tolerance,abs(center-minus));
    wp*=1.0-smoothstep(tolerance*0.5,tolerance,abs(plus-center));
    return ((center-minus)*wm+(plus-center)*wp)/max(span*max(wm+wp,1.0),0.00001);
}
float3 surfaceNormal(float2 uv,float d,float2 res) {
    float radius=max(normal_radius,1.0);
    float2 stepUV=radius/res;
    float dx=slope(d,depthAt(uv-float2(stepUV.x,0)),depthAt(uv+float2(stepUV.x,0)),
        radius/res.y,step(stepUV.x,uv.x),step(uv.x+stepUV.x,1.0));
    float dy=slope(d,depthAt(uv-float2(0,stepUV.y)),depthAt(uv+float2(0,stepUV.y)),
        radius/res.y,step(stepUV.y,uv.y),step(uv.y+stepUV.y,1.0));
    // UV y increases downward; the lighting space's y axis points up.
    return normalize(float3(-dx*relief,dy*relief,1.0));
}
bool inside(float2 uv) {
    return uv.x>=0.0&&uv.x<=1.0&&uv.y>=0.0&&uv.y<=1.0;
}

// Opt-in area-based march budget. At and below 1080p the adaptive
// tiers target at most ~24.9 million candidate taps per full frame.
// Beyond 1080p the 8-step floor is a quality bound, not a time guarantee.
int reflectionMarchSteps(float2 res) {
    if(reflection_quality==1)return 16;
    if(reflection_quality==2)return 8;
    if(reflection_quality==3){
        float pixels=max(res.x,1.0)*max(res.y,1.0);
        if(pixels<=1036800.0)return 24;
        if(pixels<=1555200.0)return 16;
        if(pixels<=2073600.0)return 12;
        return 8;
    }
    return 24;
}

// depthAt is saturated to [0,1]. An outward ray that has risen
// above the maximum representable height cannot intersect later.
// Keep a conservative numerical margin in height units; the original
// reach still defines the sample lattice, confidence and edge fade.
float reflectionMarchLimit(float reach,float d,float rise) {
    return min(reach,((1.0-d)*relief+0.0001)/rise);
}

// Spend the existing budget on the Full lattice when the provably
// reachable interval fits. Otherwise preserve the selected coarse lattice.
float reflectionMarchStride(float reach,float limit,float start,int steps) {
    float fullStride=max(1.0,reach/24.0);
    if(steps<24&&start+float(steps)*fullStride>limit)return fullStride;
    return max(1.0,reach/float(steps));
}

// Orthographic height-field ray, not metric perspective SSR. Trace the
// reflection of the camera's incoming direction; only outward rays with
// visible, bracketed height intersections can contribute. A missing hit
// has zero confidence rather than a clamped screen-edge colour.
float4 traceReflectionHit(float2 uv,float d,float2 res,float3 N) {
    float3 ray=reflect(float3(0.0,0.0,-1.0),N);
    float horizontal=length(ray.xy);
    if(relief<=0.0||horizontal<0.05||ray.z<=0.025)return float4(0,0,0,0);
    float2 axis=float2(ray.x,-ray.y)/horizontal;
    float rise=ray.z/horizontal/res.y;
    float reach=clamp(reflection_reach,4.0,192.0);
    int steps=reflectionMarchSteps(res);
    float thickness=clamp(reflection_thickness,0.005,0.15);
    float start=max(2.0,normal_radius);
    float marchLimit=reflectionMarchLimit(reach,d,rise);
    float stride=reflectionMarchStride(reach,marchLimit,start,steps);
    float previous=start;
    bool clear=false;
    for(int i=0;i<24;i++){
        if(i>=steps)break;
        float travel=start+float(i)*stride;
        if(travel>marchLimit)break;
        float2 at=uv+axis*travel/res;
        if(!inside(at))break;
        float gap=(depthAt(at)-d)*relief-travel*rise;
        if(gap < -0.002){
            clear=true;
            previous=travel;
        }else if(clear&&gap>=0.0){
            float lo=previous;
            float hi=travel;
            for(int j=0;j<4;j++){
                float mid=(lo+hi)*0.5;
                float delta=(depthAt(uv+axis*mid/res)-d)*relief-mid*rise;
                if(delta>=0.0)hi=mid;
                else lo=mid;
            }
            float2 hit=uv+axis*hi/res;
            float residual=(depthAt(hit)-d)*relief-hi*rise;
            float confidence=1.0-smoothstep(thickness*0.5,thickness,abs(residual));
            float2 donorUV=(floor((hit+axis*0.5/res)*res)+0.5)/res;
            if(!inside(donorUV))return float4(0,0,0,0);
            float2 border=min(hit,1.0-hit)*res;
            confidence*=smoothstep(0.0,4.0,min(border.x,border.y));
            confidence*=1.0-smoothstep(reach*0.75,reach,hi);
            float rough=saturate(reflection_roughness);
            // Roughness is an artistic coherence/strength control, not a
            // recovered material or a physically integrated GGX lobe.
            confidence*=1.0-rough*rough;
            return float4(donorUV,d,saturate(confidence));
        }
    }
    return float4(0,0,0,0);
}
