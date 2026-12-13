// Offscreen GPU draw timings, excluding source upload and readback.
// This is deliberately not a live OBS capture or a frame-rate benchmark.
#include <obs.h>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"RESTORATION_BENCH_FAIL %d: %s\n",__LINE__,#x);std::exit(1);} } while(0)
int main(int argc,char**argv){
 CHECK(argc==4);
 const unsigned w=std::atoi(argv[2]),h=std::atoi(argv[3]);
 CHECK(w>=128&&w<=1920&&h>=96&&h<=1080);
 CHECK(obs_startup("en-US",nullptr,nullptr));
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;
 v.base_width=v.output_width=w;v.base_height=v.output_height=h;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);
 obs_enter_graphics();
 char *error=nullptr;auto *fx=gs_effect_create_from_file(argv[1],&error);
 if(error){fprintf(stderr,"%s\n",error);bfree(error);}CHECK(fx);
 std::vector<uint8_t> image(size_t(w)*h*4);
 uint32_t seed=12345;
 for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
  seed=1664525u*seed+1013904223u;
  int n=int((seed>>24)%17)-8;
  int value=int(128+45*std::sin(x*.17+y*.08)+12*std::sin(y*.12))+n;
  const auto i=(size_t(y)*w+x)*4;
  image[i]=std::clamp(value+20,0,255);
  image[i+1]=std::clamp(value,0,255);
  image[i+2]=std::clamp(value-20,0,255);
  image[i+3]=255;
 }
 const uint8_t* bytes=image.data();
 auto *input=gs_texture_create(w,h,GS_RGBA,1,&bytes,0);
 auto *rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto *timer=gs_timer_create();CHECK(input&&rt&&timer);
 auto set=[&](const char *name,float value){
  auto *p=gs_effect_get_param_by_name(fx,name);CHECK(p);gs_effect_set_float(p,value);
 };
 vec3 resolution;vec3_set(&resolution,w,h,float(w)/h);
 gs_effect_set_vec3(gs_effect_get_param_by_name(fx,"hs_resolution"),&resolution);
 vec4 color;vec4_set(&color,1,203,1000,0);
 gs_effect_set_vec4(gs_effect_get_param_by_name(fx,"hs_color_info"),&color);
 gs_effect_set_texture(gs_effect_get_param_by_name(fx,"image"),input);
 gs_effect_set_int(gs_effect_get_param_by_name(fx,"content_profile"),0);
 set("effect_mix",1);set("cleanup",.6);set("detail",.25);set("edge_threshold",.08);
 set("vibrance",0);set("deband",.35);set("compare",0);set("split",.5);
 set("suspend_on_seek",1);set("hs_restoration_seeking",0);set("hs_restoration_pressure",0);
 set("nlm_bandwidth",.06);
 auto draw=[&](unsigned mode){
  gs_effect_set_int(gs_effect_get_param_by_name(fx,"quality"),mode==0?0:2);
  set("patch_denoise",mode==1?1:0);set("nlm_denoise",mode==2?1:0);
  gs_texrender_reset(rt);CHECK(gs_texrender_begin(rt,w,h));
  gs_blend_state_push();gs_enable_blending(false);gs_set_cull_mode(GS_NEITHER);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,w,0,h,-100,100);
  gs_timer_begin(timer);
  while(gs_effect_loop(fx,"Draw"))gs_draw_sprite(input,0,w,h);
  gs_timer_end(timer);
  gs_matrix_pop();gs_projection_pop();gs_blend_state_pop();gs_texrender_end(rt);
  uint64_t ticks=0;CHECK(gs_timer_get_data(timer,&ticks)&&ticks>0);
  return double(ticks)/1e6;
 };
 constexpr int samples=12;
 for(int i=0;i<4;++i)for(unsigned m=0;m<3;++m)draw(m);
 std::vector<double> timing[3];
 for(int i=0;i<samples;++i)for(unsigned j=0;j<3;++j){
  unsigned m=(i+j)%3;timing[m].push_back(draw(m));
 }
 const char *names[]={"economy","patch","nlm"};
 for(unsigned m=0;m<3;++m){
  auto &t=timing[m];std::sort(t.begin(),t.end());
  printf("RESTORATION_GPU size=%ux%u mode=%s samples=%d median_ms=%.4f min_ms=%.4f max_ms=%.4f\n",w,h,names[m],samples,(t[5]+t[6])*.5,t.front(),t.back());
 }
 gs_timer_destroy(timer);gs_texrender_destroy(rt);gs_texture_destroy(input);gs_effect_destroy(fx);
 obs_leave_graphics();obs_shutdown();
}
