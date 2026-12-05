// Research-only: upper depth bounds over native 8x8 tiles plus one texel halo.
// The halo covers bilinear filtering at tile edges, including partial tiles.
uniform bool hierarchy_enabled;
uniform bool hierarchy_fast_exit;
uniform float3 hierarchy_depth_size;
uniform float3 hierarchy_bounds_size;
uniform texture2d hierarchy_bounds;

float4 PSBounds(VertData v):TARGET {
    int2 dims=int2(hierarchy_depth_size.xy);
    int2 tile=min(int2(v.uv*hierarchy_bounds_size.xy),int2(hierarchy_bounds_size.xy)-1);
    float upper=0.0;
    for(int y=-1;y<9;y++){
        for(int x=-1;x<9;x++){
            int2 q=clamp(tile*8+int2(x,y),int2(0,0),dims-1);
            upper=max(upper,saturate(hs_sight_depth.Load(int3(q,0)).r));
        }
    }
    // Round conservatively for the RGBA16F bounds target.
    return float4(min(1.0,upper+0.001),0,0,1);
}

int hierarchySkip(float2 at,float2 uv,float2 axis,float2 res,int i,int steps,
                  float start,float stride,float reach,float d,float rise){
    float2 dims=hierarchy_depth_size.xy;
    int2 limit=int2(hierarchy_bounds_size.xy)-1;
    int2 tile=clamp(int2(floor(at*dims/8.0)),int2(0,0),limit);
    float upper=hierarchy_bounds.Load(int3(tile,0)).r;
    float travel=start+float(i)*stride;
    // Outward ray rises monotonically: if the earliest sample is strictly
    // clear, the entire portion of the ray inside this tile is clear.
    if((upper-d)*relief-travel*rise>=-0.002)return 0;
    if(hierarchy_fast_exit){
        // Test the farthest lattice endpoint first. Convex tiles and
        // monotone travel make an interior endpoint sufficient. A failed
        // group falls back to an ordinary sample, never a guessed skip.
        int count=min(4,steps-i);
        if(count<2)return 0;
        float end=start+float(i+count-1)*stride;
        float2 last=uv+axis*end/res;
        int2 lastTile=int2(floor(last*dims/8.0));
        if(end<=reach&&inside(last)&&lastTile.x==tile.x&&lastTile.y==tile.y)return count;
        end=start+float(i+1)*stride;
        last=uv+axis*end/res;
        lastTile=int2(floor(last*dims/8.0));
        if(end<=reach&&inside(last)&&lastTile.x==tile.x&&lastTile.y==tile.y)return 2;
        return 0;
    }
    // Preserve the exact original discrete sample lattice and bracket.
    // Skip only if the last candidate remains in the same convex tile.
    int count=min(4,steps-i);
    for(int k=0;k<3;k++){
        float end=start+float(i+count-1)*stride;
        float2 last=uv+axis*end/res;
        int2 lastTile=clamp(int2(floor(last*dims/8.0)),int2(0,0),limit);
        if(end<=reach&&inside(last)&&lastTile.x==tile.x&&lastTile.y==tile.y)return count;
        count=max(1,count/2);
    }
    return 0;
}
