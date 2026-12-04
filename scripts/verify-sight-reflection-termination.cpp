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
static unsigned W=1920,H=1080,DW=1920,DH=1080;
static std::string read(const char *path){
 std::ifstream f(path);return {std::istreambuf_iterator<char>(f),{}};
}
int main(int argc,char**argv){
 if(argc<4||argc>7)return 2;
 bool refinement=false,gpu_timing=false;
 for(int i=4;i<argc;++i){
    std::string arg=argv[i];
    if(arg=="native"){DW=320;DH=180;}
    else if(arg=="odd"){DW=317;DH=179;}
    else if(arg=="refinement")refinement=true;
    else if(arg=="gpu-timing")gpu_timing=true;
    else return 2;
 }

 if(!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 3;}
 obs_enter_graphics();gs_set_cull_mode(GS_NEITHER);
 auto shader=read(argv[1]);auto common=read(argv[2]);
 const std::string include="#include \"../../stdlib/sight_reflection.glsl\"";
 auto pos=shader.find(include);
 if(pos==std::string::npos||common.empty()){obs_leave_graphics();obs_shutdown();return 4;}
 // Independent reference is the pinned pre-optimization shared shader.
 auto reference=shader;
 reference.replace(pos,include.size(),read(argv[3]));
 char* reference_error=nullptr;
 auto* baseline=gs_effect_create(reference.c_str(),argv[1],&reference_error);
 if(reference_error){fprintf(stderr,"%s\n",reference_error);bfree(reference_error);}
 if(!baseline){obs_leave_graphics();obs_shutdown();return 5;}
 shader.replace(pos,include.size(),common);
 shader+=R"(
 float4 PSTermination(VertData v):TARGET {
   float2 res=max(hs_resolution.xy,float2(1,1));
   float d=depthAt(v.uv);
   float3 ray=reflect(float3(0,0,-1),surfaceNormal(v.uv,d,res));
   float horizontal=length(ray.xy);
   if(relief<=0.0||horizontal<0.05||ray.z<=0.025)return float4(0,0,0,1);
   float rise=ray.z/horizontal/res.y;
   float reach=clamp(reflection_reach,4.0,192.0);
   float limit=reflectionMarchLimit(reach,d,rise);
   float stride=max(1.0,reach/float(reflectionMarchSteps(res)));
   float start=max(2.0,normal_radius);
   int saved=0;
   for(int i=0;i<24;i++){
      if(i>=reflectionMarchSteps(res))break;
      float travel=start+float(i)*stride;
      if(travel>reach||!inside(v.uv+float2(ray.x,-ray.y)/horizontal*travel/res))break;
      if(travel>limit)saved++;
   }
   return float4(saved>0?1:0,float(saved)/24.0,0,1);
 }
 technique TerminationProbe { pass { vertex_shader=VSDefault(v); pixel_shader=PSTermination(v); } }
 )";
 if(refinement)shader+=R"(
 float4 PSRefinement(VertData v):TARGET {
   float2 res=max(hs_resolution.xy,float2(1,1));
   float d=depthAt(v.uv);
   float3 ray=reflect(float3(0,0,-1),surfaceNormal(v.uv,d,res));
   float horizontal=length(ray.xy);
   if(relief<=0.0||horizontal<0.05||ray.z<=0.025)return float4(0,0,0,1);
   float rise=ray.z/horizontal/res.y;
   float reach=clamp(reflection_reach,4.0,192.0);
   float limit=reflectionMarchLimit(reach,d,rise);
   int steps=reflectionMarchSteps(res);
   float stride=reflectionMarchStride(reach,limit,max(2.0,normal_radius),steps);
   return float4(stride<max(1.0,reach/float(steps))?1:0,0,0,1);
 }
 technique RefinementProbe { pass { vertex_shader=VSDefault(v); pixel_shader=PSRefinement(v); } }
 )";
 char* error=nullptr;auto* candidate=gs_effect_create(shader.c_str(),argv[1],&error);
 auto* e=candidate;
 if(error){fprintf(stderr,"%s\n",error);bfree(error);}
 if(!e){obs_leave_graphics();obs_shutdown();return 5;}
 Bytes source(W*H*4),depth(DW*DH);
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
   size_t i=4*(y*W+x);source[i]=80;source[i+1]=100;source[i+2]=100;source[i+3]=255;
 }
 const uint8_t* src_data=source.data();const uint8_t* map_data=depth.data();
 auto* src=gs_texture_create(W,H,GS_RGBA,1,&src_data,0);
 auto* map=gs_texture_create(DW,DH,GS_R8,1,&map_data,GS_DYNAMIC);
 auto* dest=gs_texrender_create(GS_RGBA16F,GS_ZS_NONE);auto* stage=gs_stagesurface_create(W,H,GS_RGBA16F);
 auto fill=[&](int phase){
   for(unsigned y=0;y<DH;++y)for(unsigned x=0;x<DW;++x){
      unsigned sx=x*W/DW,sy=y*H/DH;
      unsigned t=(phase==3?sy+sx/2:sx+3*phase)%160;
      unsigned z=t<36?135:t<76?135-(t-36)/3:122;
      if(t>=136&&t<143&&(sy+7*phase)%160<80)z=230;
      if(phase==1)z=std::min(255u,z+105);
      if(phase==2&&((x*17+y*19)%97)==0)z=255;
      depth[y*DW+x]=uint8_t(z);
   }
   gs_texture_set_image(map,depth.data(),DW,false);
 };
 // Explicit offline instrumentation. Timer retrieval can block on
 // OpenGL; never call it from the production render path.
 auto* timer=gpu_timing?gs_timer_create():nullptr;
 // This harness explicitly selects libobs-opengl; GL timestamps are
 // nanoseconds. GL has no timer-range object (D3D11 uses one).
 bool timing_ok=!gpu_timing||timer;
 double last_gpu_ms=0.0;
 int phase_settings=0;
 auto draw=[&](bool optimized,int mode,const char* technique="Pass_hits",bool measure=false){
  e=optimized?candidate:baseline;
  Bytes result;
  if(!src||!map||!dest||!stage)return result;
  gs_texrender_reset(dest);if(!gs_texrender_begin(dest,W,H))return result;
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,float(W),0,float(H),-100,100);
  gs_blend_state_push();gs_enable_blending(false);
  auto p=[&](const char*n){return gs_effect_get_param_by_name(e,n);};
  auto f=[&](const char*n,float v){if(auto*q=p(n))gs_effect_set_float(q,v);};
  gs_effect_set_texture(p("image"),src);gs_effect_set_texture(p("hs_sight_depth"),map);
  struct vec3 size;vec3_set(&size,W,H,float(W)/H);gs_effect_set_vec3(p("hs_resolution"),&size);
  gs_effect_set_int(p("reflection_quality"),mode);gs_effect_set_int(p("debug_view"),0);
  f("hs_sight_depth_present",1);f("reflection_strength",1);f("effect_mix",1);
  f("relief",phase_settings==3?.65f:.55f*540.f/H);f("normal_radius",phase_settings==3?12.f:6.f);f("edge_tolerance",.1f);f("reflection_reach",phase_settings==3?192.f:144.f);f("reflection_thickness",.06f);f("reflection_roughness",0);
  last_gpu_ms=0.0;
  const bool timed=measure&&gpu_timing&&timer;
  if(timed)gs_timer_begin(timer);
  while(gs_effect_loop(e,technique))gs_draw_sprite(src,0,W,H);
  if(timed)gs_timer_end(timer);
  gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(dest);
  gs_stage_texture(stage,gs_texrender_get_texture(dest));
  uint8_t* data=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&data,&pitch)){
   if(pitch>=W*8){result.resize(W*H*8);for(unsigned y=0;y<H;++y)std::copy_n(data+y*pitch,W*8,result.data()+y*W*8);}
   gs_stagesurface_unmap(stage);
  }
  if(timed){
      uint64_t ticks=0;
      if(gs_timer_get_data(timer,&ticks)&&ticks){
          last_gpu_ms=double(ticks)/1000000.0;
          timing_ok &= std::isfinite(last_gpu_ms)&&last_gpu_ms>0;
      }else timing_ok=false;
  }
  return result;
 };
 auto nonzero=[](const Bytes& b,size_t i){return b[i]||(b[i+1]&0x7f);};
 bool valid=true;size_t eligible_total=0,hit_total=0,recovered_total=0;
 std::vector<double> samples[2],gpu_samples[2],phase_gpu[4][2];
 for(int phase=0;phase<4;++phase){
    phase_settings=phase;fill(phase);
    if(refinement){
        auto full=draw(false,0),current_full=draw(true,0);
        valid &= full.size()==W*H*8&&full==current_full;
        for(int quality=1;quality<4;++quality){
            auto old=draw(false,quality),now=draw(true,quality),mask=draw(true,quality,"RefinementProbe");
            if(old.size()!=W*H*8||now.size()!=old.size()||mask.size()!=old.size()||full.size()!=old.size()){
                valid=false;continue;
            }
            size_t eligible=0,recovered=0,removed=0,errors=0,old_intersection=0,old_union=0,new_intersection=0,new_union=0;
            for(size_t i=0;i<old.size();i+=8){
                const bool selected=nonzero(mask,i),o=nonzero(old,i+6),n=nonzero(now,i+6),f=nonzero(full,i+6);
                eligible+=selected;recovered+=!o&&n&&f;removed+=o&&!n&&f;
                const auto& expected=selected?full:old;
                errors+=!std::equal(now.begin()+i,now.begin()+i+8,expected.begin()+i);
                old_intersection+=o&&f;old_union+=o||f;new_intersection+=n&&f;new_union+=n||f;
            }
            eligible_total+=eligible;recovered_total+=recovered;
            valid &= errors==0&&removed==0&&new_intersection>=old_intersection;
            printf("SIGHT_REFINEMENT phase=%d quality=%d eligible=%zu recovered=%zu lost_full=%zu errors=%zu old_iou=%.4f new_iou=%.4f\n",phase,quality,eligible,recovered,removed,errors,old_union?double(old_intersection)/old_union:1.,new_union?double(new_intersection)/new_union:1.);
        }
        // Compare the 1080p adaptive cap with the original adaptive cap.
        auto old=draw(false,3),now=draw(true,3);
        for(int repeat=0;repeat<8;++repeat)for(int j=0;j<2;++j){
            int mode=(repeat+j)%2;
            auto start=std::chrono::steady_clock::now();auto result=draw(mode!=0,3,"Pass_hits",true);
            double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            valid &= result==(mode?now:old);
            if(repeat>=2){
                samples[mode].push_back(ms);
                if(gpu_timing&&last_gpu_ms>0){gpu_samples[mode].push_back(last_gpu_ms);phase_gpu[phase][mode].push_back(last_gpu_ms);}
            }
        }
        continue;
    }
    auto probe=draw(true,0,"TerminationProbe");
    size_t eligible=0;
    for(size_t i=0;i<probe.size();i+=8)eligible+=nonzero(probe,i);
    eligible_total+=eligible;
    valid &= probe.size()==W*H*8;
    printf("SIGHT_TERMINATION_ELIGIBLE phase=%d pixels=%zu\n",phase,eligible);
    for(int quality=0;quality<4;++quality){
       auto old=draw(false,quality),now=draw(true,quality);
       size_t hits=0;
       for(size_t i=6;i<old.size();i+=8)hits+=nonzero(old,i);
       hit_total+=hits;
       bool equal=old.size()==W*H*8&&old==now;
       valid &= equal;
       printf("SIGHT_TERMINATION_EQ phase=%d quality=%d hits=%zu PASS=%d\n",phase,quality,hits,equal);
    }
    auto old=draw(false,0);
    for(int repeat=0;repeat<8;++repeat)for(int j=0;j<2;++j){
       int mode=(repeat+j)%2;
       auto start=std::chrono::steady_clock::now();auto result=draw(mode!=0,0,"Pass_hits",true);
       double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
       valid &= result==old;
       if(repeat>=2){
                samples[mode].push_back(ms);
                if(gpu_timing&&last_gpu_ms>0){gpu_samples[mode].push_back(last_gpu_ms);phase_gpu[phase][mode].push_back(last_gpu_ms);}
            }
    }
 }
 for(int mode=0;mode<2;++mode){
   auto& v=samples[mode];std::sort(v.begin(),v.end());
   printf("SIGHT_TERMINATION_COST mode=%d median_ms=%.3f\n",mode,v[v.size()/2]);
 }
 if(gpu_timing){
    auto report=[&](int phase,int mode,std::vector<double>& values,size_t expected){
        timing_ok &= values.size()==expected;
        if(values.empty())return;
        std::sort(values.begin(),values.end());
        printf("SIGHT_GPU_TIMING phase=%d mode=%d count=%zu median_ms=%.4f min_ms=%.4f max_ms=%.4f\n",
            phase,mode,values.size(),values[values.size()/2],values.front(),values.back());
    };
    for(int mode=0;mode<2;++mode){
        report(-1,mode,gpu_samples[mode],24);
        for(int phase=0;phase<4;++phase)report(phase,mode,phase_gpu[phase][mode],6);
    }
    printf("SIGHT_GPU_TIMING PASS=%d\n",timing_ok);
    valid &= timing_ok;
 }
 valid &= eligible_total>0&&(refinement?recovered_total>0:hit_total>0);
 if(refinement)printf("SIGHT_REFINEMENT_RECOVERED pixels=%zu PASS=%d\n",recovered_total,valid);
 printf("SIGHT_TERMINATION depth=%ux%u PASS=%d\n",DW,DH,valid);
 if(timer)gs_timer_destroy(timer);
 gs_stagesurface_destroy(stage);gs_texrender_destroy(dest);gs_texture_destroy(src);gs_texture_destroy(map);gs_effect_destroy(candidate);gs_effect_destroy(baseline);obs_leave_graphics();obs_shutdown();
 return !valid;
}
