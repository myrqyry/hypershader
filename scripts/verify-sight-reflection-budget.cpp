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
static unsigned W=960,H=540;
static std::string read(const char *path){
 std::ifstream f(path);return {std::istreambuf_iterator<char>(f),{}};
}
int main(int argc,char**argv){
 if(argc!=3&&argc!=4)return 2;
 if(argc==4){if(std::string(argv[3])!="1080p")return 2;W=1920;H=1080;}
 if(!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 3;}
 obs_enter_graphics();gs_set_cull_mode(GS_NEITHER);
 auto shader=read(argv[1]);auto common=read(argv[2]);
 const std::string include="#include \"../../stdlib/sight_reflection.glsl\"";
 auto pos=shader.find(include);
 if(pos==std::string::npos||common.empty()){obs_leave_graphics();obs_shutdown();return 4;}
 shader.replace(pos,include.size(),common);
 // Probe the real compiled helper, not a parallel C++ budget formula.
 shader+=R"(
 float4 PSBudget(VertData v):TARGET {
   float n=float(reflectionMarchSteps(hs_resolution.xy))/24.0;
   return float4(n,n,n,1);
 }
 technique BudgetProbe { pass { vertex_shader=VSDefault(v); pixel_shader=PSBudget(v); } }
 )";
 char* error=nullptr;auto* e=gs_effect_create(shader.c_str(),argv[1],&error);
 if(error){fprintf(stderr,"%s\n",error);bfree(error);}
 if(!e){obs_leave_graphics();obs_shutdown();return 5;}
 Bytes source(W*H*4),depth(W*H*4);
 // Repeated shallow ramps with a raised narrow donor and open miss paths.
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
  auto i=4*(y*W+x);unsigned t=x%160;
  source[i]=uint8_t(80+(x+y)%40);source[i+1]=100;source[i+2]=100;source[i+3]=255;
  depth[i]=uint8_t(t<36?135:t<76?135-(t-36)/3:122);
  if(t>=136&&t<143&&y%160<80){depth[i]=230;source[i]=220;source[i+1]=10;source[i+2]=10;}
  depth[i+3]=255;
 }
 auto texture=[](const Bytes& b){const uint8_t* p=b.data();return gs_texture_create(W,H,GS_RGBA,1,&p,0);};
 auto* src=texture(source);auto* map=texture(depth);
 auto* dest=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 auto draw=[&](int mode,const char* technique,unsigned rw=W,unsigned rh=H,bool present=true){
  Bytes result;
  if(!src||!map||!dest||!stage)return result;
  gs_texrender_reset(dest);if(!gs_texrender_begin(dest,W,H))return result;
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,float(W),0,float(H),-100,100);
  gs_blend_state_push();gs_enable_blending(false);
  auto p=[&](const char*n){return gs_effect_get_param_by_name(e,n);};
  auto f=[&](const char*n,float v){if(auto*q=p(n))gs_effect_set_float(q,v);};
  gs_effect_set_texture(p("image"),src);gs_effect_set_texture(p("hs_sight_depth"),map);
  struct vec3 size;vec3_set(&size,rw,rh,float(rw)/rh);gs_effect_set_vec3(p("hs_resolution"),&size);
  gs_effect_set_int(p("reflection_quality"),mode);gs_effect_set_int(p("debug_view"),0);
  f("hs_sight_depth_present",present);f("reflection_strength",1);f("effect_mix",1);
  f("relief",.55f*540.f/H);f("normal_radius",6);f("edge_tolerance",.1f);f("reflection_reach",144);f("reflection_thickness",.06f);f("reflection_roughness",0);
  while(gs_effect_loop(e,technique))gs_draw_sprite(src,0,W,H);
  gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(dest);
  gs_stage_texture(stage,gs_texrender_get_texture(dest));
  uint8_t* data=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&data,&pitch)){
   if(pitch>=W*4){result.resize(W*H*4);for(unsigned y=0;y<H;++y)std::copy_n(data+y*pitch,W*4,result.data()+y*W*4);}
   gs_stagesurface_unmap(stage);
  }
  return result;
 };
 auto steps=[&](int mode,unsigned w,unsigned h){
  auto a=draw(mode,"BudgetProbe",w,h);return a.empty()?-1:int(std::lround(a[0]*24./255.));
 };
 bool caps=steps(0,W,H)==24&&steps(1,W,H)==16&&steps(2,W,H)==8&&
    steps(3,1280,720)==24&&steps(3,1600,900)==16&&steps(3,1920,1080)==12&&steps(3,3840,2160)==8&&steps(99,W,H)==24;
 auto full=draw(0,"Pass_hits"),balanced=draw(1,"Pass_hits"),low=draw(2,"Pass_hits"),automatic=draw(3,"Pass_hits"),missing=draw(2,"Pass_hits",W,H,false);
 auto hits=[](const Bytes& f){unsigned n=0;for(size_t i=3;i<f.size();i+=4)n+=f[i]>0;return n;};
 bool valid=full.size()==W*H*4&&balanced.size()==full.size()&&low.size()==full.size()&&missing.size()==full.size()&&
    hits(full)>0&&hits(balanced)>0&&hits(low)>0&&(W==960?full==automatic:(hits(automatic)>0&&automatic!=full))&&hits(missing)==0;
 printf("SIGHT_REFLECTION_BUDGET caps=%d valid=%d size=%ux%u full_hits=%u balanced_hits=%u low_hits=%u adaptive_hits=%u PASS=%d\n",caps,valid,W,H,hits(full),hits(balanced),hits(low),hits(automatic),caps&&valid);
 // Synchronized offline pass + readback timings. Interleave modes to
 // avoid assigning all warm-up or machine-load drift to one tier.
 std::vector<double> samples[4];
 for(int repeat=0;repeat<12;++repeat)for(int j=0;j<4;++j){
    int mode=(repeat+j)%4;
    auto start=std::chrono::steady_clock::now();auto result=draw(mode,"Pass_hits");
    double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    if(result.size()!=full.size())valid=false;
    if(repeat>=3)samples[mode].push_back(ms);
 }
 for(int mode=0;mode<4;++mode){
   auto& v=samples[mode];std::sort(v.begin(),v.end());
   const auto& f=mode==0?full:mode==1?balanced:mode==2?low:automatic;
   unsigned overlap=0,united=0;double delta=0;
   if(f.size()==full.size())for(size_t i=3;i<f.size();i+=4){
      overlap+=f[i]>0&&full[i]>0;united+=f[i]>0||full[i]>0;delta+=std::abs(int(f[i])-int(full[i]));
   }
   printf("SIGHT_REFLECTION_COST mode=%d median_ms=%.3f hit_iou=%.4f confidence_mae=%.6f\n",mode,v[v.size()/2],united?double(overlap)/united:0,delta/(W*H*255.));
 }
 gs_stagesurface_destroy(stage);gs_texrender_destroy(dest);gs_texture_destroy(src);gs_texture_destroy(map);gs_effect_destroy(e);obs_leave_graphics();obs_shutdown();
 return !(caps&&valid);
}
