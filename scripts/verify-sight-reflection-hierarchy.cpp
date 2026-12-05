#include "fixtures/sight_hierarchy_cache.hpp"
#include <obs.h>
#include <graphics/graphics.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using Bytes=std::vector<uint8_t>;
static unsigned W=1920,H=1080,DW=320,DH=180;
static std::string read(const char *path){
 std::ifstream f(path);return {std::istreambuf_iterator<char>(f),{}};
}
int main(int argc,char**argv){
 if(argc!=3&&argc!=4)return 2;
 if(argc==4){if(std::string(argv[3])=="full-depth"){DW=W;DH=H;}else if(std::string(argv[3])=="odd-depth"){DW=317;DH=179;}else return 2;}
 if(!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 3;}
 obs_enter_graphics();gs_set_cull_mode(GS_NEITHER);
 auto shader=read(argv[1]);auto common=read(argv[2]);
 const std::string include="#include \"../../stdlib/sight_reflection.glsl\"";
 auto pos=shader.find(include);
 if(pos==std::string::npos||common.empty()){obs_leave_graphics();obs_shutdown();return 4;}
 auto original_shader=shader;
 original_shader.replace(pos,include.size(),common);
 char* original_error=nullptr;
 auto* original=gs_effect_create(original_shader.c_str(),argv[1],&original_error);
 if(original_error){fprintf(stderr,"%s\n",original_error);bfree(original_error);}
 if(!original){obs_leave_graphics();obs_shutdown();return 5;}
 // Inject the test-only hierarchy implementation into the same shader.
 auto hierarchy=read("scripts/fixtures/sight_reflection_hierarchy.effect.inc");
 if(hierarchy.empty()){fprintf(stderr,"missing hierarchy prototype\n");obs_leave_graphics();obs_shutdown();return 4;}
 auto marker=common.find("float4 traceReflectionHit(");
 if(marker==std::string::npos)return 4;
 common.insert(marker,hierarchy);
 marker=common.find("        float gap=(depthAt(at)-d)*relief-travel*rise;");
 if(marker==std::string::npos)return 4;
 common.insert(marker,R"(
        if(hierarchy_enabled){
            int skip=hierarchySkip(at,uv,axis,res,i,steps,start,stride,reach,d,rise);
            if(skip>0){
                clear=true;
                previous=start+float(i+skip-1)*stride;
                i+=skip-1;
                continue;
            }
        }
 )");
 shader.replace(pos,include.size(),common);
 shader+=R"(
 technique BoundsProbe { pass { vertex_shader=VSDefault(v); pixel_shader=PSBounds(v); } }
 float4 PSCheck(VertData v):TARGET {
     int2 tile=clamp(int2(floor(v.uv*hierarchy_depth_size.xy/8.0)),int2(0,0),int2(hierarchy_bounds_size.xy)-1);
     float b=hierarchy_bounds.Load(int3(tile,0)).r;
     float c=depthAt(v.uv);
     return float4(b+0.0001<c?1:0,b,c,1);
 }
 technique BoundsCheck { pass { vertex_shader=VSDefault(v); pixel_shader=PSCheck(v); } }
 float4 PSGroupCheck(VertData v):TARGET {
     float2 res=max(hs_resolution.xy,float2(1,1));
     float d=depthAt(v.uv);
     float3 ray=reflect(float3(0,0,-1),surfaceNormal(v.uv,d,res));
     float horizontal=length(ray.xy);
     if(relief<=0.0||horizontal<0.05||ray.z<=0.025)return float4(0,0,0,1);
     float2 axis=float2(ray.x,-ray.y)/horizontal;
     float rise=ray.z/horizontal/res.y;
     float reach=clamp(reflection_reach,4.0,192.0);
     int steps=reflectionMarchSteps(res);
     float stride=max(1.0,reach/float(steps)),start=max(2.0,normal_radius);
     for(int i=0;i<24;i++){
        float travel=start+float(i)*stride;
        float2 at=v.uv+axis*travel/res;
        if(i>=steps||travel>reach||!inside(at))break;
        if(hierarchySkip(at,v.uv,axis,res,i,steps,start,stride,reach,d,rise)>1)
           return float4(1,0,0,1);
     }
     return float4(0,0,0,1);
 }
 technique GroupCheck { pass { vertex_shader=VSDefault(v); pixel_shader=PSGroupCheck(v); } }

 )";
 char* error=nullptr;auto* experimental=gs_effect_create(shader.c_str(),argv[1],&error);
 auto* e=experimental;
 if(error){fprintf(stderr,"%s\n",error);bfree(error);}
 if(!e){gs_effect_destroy(original);obs_leave_graphics();obs_shutdown();return 5;}
 Bytes source(W*H*4),depth(DW*DH);
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
    auto i=4*(y*W+x);source[i]=80;source[i+1]=100;source[i+2]=100;source[i+3]=255;
 }
 auto texture=[](const Bytes& b,unsigned w,unsigned h){const uint8_t* p=b.data();return gs_texture_create(w,h,GS_RGBA,1,&p,GS_DYNAMIC);};
 auto* src=texture(source,W,H);const uint8_t* z=depth.data();auto* map=gs_texture_create(DW,DH,GS_R8,1,&z,GS_DYNAMIC);
 unsigned bw=(DW+7)/8,bh=(DH+7)/8;
 auto* bounds=gs_texrender_create(GS_RGBA16F,GS_ZS_NONE);
 auto* dest=gs_texrender_create(GS_RGBA16F,GS_ZS_NONE);auto* stage=gs_stagesurface_create(W,H,GS_RGBA16F);
 auto p=[&](const char*n){return gs_effect_get_param_by_name(e,n);};
 HierarchyCache cache;
 DepthIdentity depth_identity{1,0,DW,DH,1};
 uint64_t builds=0,hits_cache=0;
 auto fill_depth=[&](int phase){
    ++depth_identity.sequence;
    for(unsigned y=0;y<DH;++y)for(unsigned x=0;x<DW;++x){
        auto i=y*DW+x;float sx=float(x)*W/DW,sy=float(y)*H/DH;
        float t=std::fmod(sx+phase*3.f,160.f);
        depth[i]=uint8_t(t<36?135:t<76?135-(t-36)/3:122);
        if(t>=136&&t<143&&std::fmod(sy+phase*7.f,160.f)<80)depth[i]=230;
        if(phase==2&&((x*17+y*19)%97)==0)depth[i]=255;
    }
    gs_texture_set_image(map,depth.data(),DW,false);
 };
 auto set_sizes=[&](){
    struct vec3 size;vec3_set(&size,DW,DH,0);gs_effect_set_vec3(p("hierarchy_depth_size"),&size);
    vec3_set(&size,bw,bh,0);gs_effect_set_vec3(p("hierarchy_bounds_size"),&size);
 };
 auto build_bounds=[&](){
    cache.invalidate();
    gs_texrender_reset(bounds);if(!gs_texrender_begin(bounds,bw,bh))return false;
    gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,float(bw),0,float(bh),-100,100);
    gs_blend_state_push();gs_enable_blending(false);
    gs_effect_set_texture(p("hs_sight_depth"),map);set_sizes();
    while(gs_effect_loop(e,"BoundsProbe"))gs_draw_sprite(map,0,bw,bh);
    gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(bounds);
    if(!gs_texrender_get_texture(bounds))return false;
    ++builds;
    cache.publish(depth_identity);
    return true;
 };
 // Mode 0 is the untouched production effect, 1 is the compiled
 // experimental effect disabled, 2 rebuilds, 3 reuses bounds,
 // 4 reuses bounds and uses the simpler tile endpoint test.
 auto draw=[&](int mode,const char* technique="Pass_hits"){
  e=experimental;
  Bytes result;
  if(!src||!map||!bounds||!dest||!stage)return result;
  if(mode>=2){
      if(mode>=3&&cache.matches(depth_identity))++hits_cache;
      else if(!build_bounds())return result;
  }
  e=mode==0?original:experimental;
  gs_texrender_reset(dest);if(!gs_texrender_begin(dest,W,H))return result;
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,float(W),0,float(H),-100,100);
  gs_blend_state_push();gs_enable_blending(false);
  auto f=[&](const char*n,float v){if(auto*q=p(n))gs_effect_set_float(q,v);};
  gs_effect_set_texture(p("image"),src);gs_effect_set_texture(p("hs_sight_depth"),map);
  struct vec3 size;vec3_set(&size,W,H,float(W)/H);gs_effect_set_vec3(p("hs_resolution"),&size);
  gs_effect_set_int(p("reflection_quality"),0);gs_effect_set_int(p("debug_view"),0);
  if(mode!=0){
   gs_effect_set_bool(p("hierarchy_enabled"),mode>=2);
   gs_effect_set_bool(p("hierarchy_fast_exit"),mode==4);set_sizes();
   gs_effect_set_texture(p("hierarchy_bounds"),gs_texrender_get_texture(bounds));
  }
  f("hs_sight_depth_present",1);f("reflection_strength",1);f("effect_mix",1);
  f("relief",.55f*540.f/H);f("normal_radius",6);f("edge_tolerance",.1f);f("reflection_reach",144);f("reflection_thickness",.06f);f("reflection_roughness",0);
  while(gs_effect_loop(e,technique))gs_draw_sprite(src,0,W,H);
  gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(dest);
  gs_stage_texture(stage,gs_texrender_get_texture(dest));
  uint8_t* data=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&data,&pitch)){
   if(pitch>=W*8){result.resize(W*H*8);for(unsigned y=0;y<H;++y)std::copy_n(data+y*pitch,W*8,result.data()+y*W*8);}
   gs_stagesurface_unmap(stage);
  }
  return result;
 };
 auto nonzero=[](const Bytes& b,size_t i){return b[i]!=0||(b[i+1]&0x7f)!=0;};
 bool valid=true;
 std::vector<double> samples[5];
 for(int phase=0;phase<3;++phase){
    fill_depth(phase);
    const auto before_new=builds;
    auto new_sequence=draw(4);
    const bool new_built=builds==before_new+1;
    auto check=draw(2,"BoundsCheck");
    unsigned violations=0;
    for(size_t i=0;i<check.size();i+=8)violations+=nonzero(check,i);
    printf("SIGHT_HIERARCHY_BOUNDS phase=%d violations=%u size=%zu\n",phase,violations,check.size());
    valid &= check.size()==W*H*8&&violations==0;
    auto groups=draw(2,"GroupCheck");
    unsigned group_pixels=0;
    for(size_t i=0;i<groups.size();i+=8)group_pixels+=nonzero(groups,i);
    printf("SIGHT_HIERARCHY_GROUPS phase=%d eligible_pixels=%u\n",phase,group_pixels);
    valid &= groups.size()==W*H*8&&group_pixels>0;

    auto full=draw(0),disabled=draw(1),skipped=draw(2);
    const auto before=builds;
    auto cached=draw(3),fast=draw(4);
    bool reuse=builds==before&&cached==full&&fast==full;
    // Invalidation must rebuild even with the same sequence. A different
    // producer lifetime with the same sequence must also rebuild.
    cache.invalidate();
    auto lost=draw(4);
    bool rebuilt=builds==before+1&&lost==full;
    ++depth_identity.owner;
    auto replaced=draw(4);
    rebuilt &= builds==before+2&&replaced==full;
    printf("SIGHT_HIERARCHY_REUSE phase=%d reuse=%d rebuild=%d fast_equal=%d\n",phase,reuse,rebuilt,fast==full);
    bool changed_ok=new_built&&new_sequence==full;
    printf("SIGHT_HIERARCHY_NEW_SEQUENCE phase=%d rebuild=%d equal=%d\n",phase,new_built,new_sequence==full);
    valid &= full==disabled&&reuse&&rebuilt&&changed_ok;
    size_t diff=0,hits=0,other_hits=0;
    if(full.size()==skipped.size()&&full.size()==W*H*8){
        for(size_t i=0;i<full.size();++i)diff+=full[i]!=skipped[i];
        for(size_t i=6;i<full.size();i+=8){hits+=nonzero(full,i);other_hits+=nonzero(skipped,i);}
    }else diff=SIZE_MAX;
    valid &= diff==0&&hits>0;
    printf("SIGHT_HIERARCHY_EQ depth=%ux%u phase=%d hits=%zu skipped_hits=%zu different_bytes=%zu disabled_equal=%d PASS=%d\n",DW,DH,phase,hits,other_hits,diff,full==disabled,diff==0&&hits>0&&full==disabled);
    for(int repeat=0;repeat<8;++repeat)for(int j=0;j<5;++j){
        int mode=(repeat+j)%5;auto start=std::chrono::steady_clock::now();
        auto result=draw(mode);
        double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        valid &= result==full;
        if(repeat>=2)samples[mode].push_back(ms);
    }
 }
 for(int mode=0;mode<5;++mode){
    auto& v=samples[mode];std::sort(v.begin(),v.end());
    printf("SIGHT_HIERARCHY_COST depth=%ux%u mode=%d median_ms=%.3f\n",DW,DH,mode,v[v.size()/2]);
 }
 printf("SIGHT_HIERARCHY_CACHE builds=%llu hits=%llu PASS=%d\n",(unsigned long long)builds,(unsigned long long)hits_cache,valid);
 gs_texrender_destroy(bounds);
 gs_stagesurface_destroy(stage);gs_texrender_destroy(dest);gs_texture_destroy(src);gs_texture_destroy(map);gs_effect_destroy(experimental);gs_effect_destroy(original);obs_leave_graphics();obs_shutdown();
 return !valid;
}
