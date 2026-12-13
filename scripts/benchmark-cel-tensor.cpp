// Isolated GPU timer comparison of two native residual effects.
#include <obs.h>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"TENSOR_BENCH_FAIL %d: %s\n",__LINE__,#x);std::exit(1);} } while(0)
using Frame=std::vector<uint8_t>;
int main(int argc,char** argv){
 CHECK(argc==5);
 unsigned W=std::atoi(argv[3]),H=std::atoi(argv[4]);
 CHECK(W>=128&&W<=3840&&H>=96&&H<=2160);
 CHECK(obs_startup("en-US",nullptr,nullptr));
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);
 obs_enter_graphics();
 gs_effect_t* effects[2]{};
 for(int i=0;i<2;i++){
  std::ifstream in(argv[1+i]);CHECK(in.good());std::string text((std::istreambuf_iterator<char>(in)),{});
  char* error=nullptr;effects[i]=gs_effect_create(text.c_str(),argv[1+i],&error);
  if(error){fprintf(stderr,"%s\n",error);bfree(error);}CHECK(effects[i]);
 }
 auto* rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 auto* timer=gs_timer_create();CHECK(rt&&stage&&timer);
 Frame fixture(size_t(W)*H*4);
 gs_texture_t* input=nullptr;
 auto texture=[&](int profile){
  if(input)gs_texture_destroy(input);
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   const size_t i=(size_t(y)*W+x)*4;
   int p=0;
   if(profile==0){
    fixture[i]=(x*3+y*7)%256;fixture[i+1]=(x*9+y*2)%256;fixture[i+2]=(x*11+y*13)%256;
   }else{
    // Soft diagonal and vertical structures, plus low contrast gradients.
    p=int(128+64*std::sin(x*.17+y*.08)+18*std::sin(y*.12)+2*std::cos(x*.3));
    fixture[i]=fixture[i+1]=fixture[i+2]=std::clamp(p,0,255);
   }
   fixture[i+3]=255;
  }
  const uint8_t* data=fixture.data();input=gs_texture_create(W,H,GS_RGBA,1,&data,0);CHECK(input);
 };
 auto setup=[&](gs_effect_t* f,int profile){
  vec3 res;vec3_set(&res,W,H,float(W)/H);gs_effect_set_vec3(gs_effect_get_param_by_name(f,"hs_resolution"),&res);
  gs_effect_set_texture(gs_effect_get_param_by_name(f,"image"),input);
  struct Param{const char* name;float normal,extreme;};
  const Param params[]={{"effect_mix",1,1},{"sharpness",1.1,2.5},{"line_darken",.22,.8},{"anti_ring",1,.5},
      {"radius",1,1.5},{"edge_floor",.012,.001},{"coherence",.45,1},{"residual_limit",.12,.25},{"flat_protect",.8,.7}};
  const Param flow[]={{"effect_mix",1,1},{"stroke_length",8,18},{"radius",1.5,4},{"range_sigma",.12,.25},{"coherence",.25,.1},{"ink_protect",.65,.3},{"stroke_falloff",1.2,.25},{"pigment",1.1,1.5},{"angle_offset",0,.5}};
  const Param skip[]={{"effect_mix",1,1},{"domain",1,3},{"palette_strength",.55,.9},{"block_size",3,7},{"flow_smooth",2.2,6},{"compression",1.35,3},{"skip_strength",.8,1.5},{"skip_threshold",.08,.025},{"detail_preserve",.25,.9},{"output_gamma",1.2,.6}};
  std::string path=argv[2];
  auto assign=[&](auto& list){for(auto p:list){auto* q=gs_effect_get_param_by_name(f,p.name);CHECK(q);gs_effect_set_float(q,profile?p.extreme:p.normal);}};
  if(path.find("cel_tensor_flow")!=std::string::npos)assign(flow);
  else if(path.find("latent_skip_bridge")!=std::string::npos)assign(skip);
  else assign(params);
 };
 auto draw=[&](int mode,int profile,bool timed,Frame* read){
  auto* fx=effects[mode];setup(fx,profile);
  gs_texrender_reset(rt);CHECK(gs_texrender_begin(rt,W,H));
  gs_blend_state_push();gs_enable_blending(false);gs_set_cull_mode(GS_NEITHER);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  if(timed)gs_timer_begin(timer);
  while(gs_effect_loop(fx,"Draw"))gs_draw_sprite(input,0,W,H);
  if(timed)gs_timer_end(timer);
  gs_matrix_pop();gs_projection_pop();gs_blend_state_pop();gs_texrender_end(rt);
  uint64_t ticks=0;
  if(timed){CHECK(gs_timer_get_data(timer,&ticks)&&ticks>0);}
  if(read){
   gs_stage_texture(stage,gs_texrender_get_texture(rt));uint8_t* data=nullptr;uint32_t pitch=0;
   CHECK(gs_stagesurface_map(stage,&data,&pitch)&&pitch>=W*4);
   read->resize(fixture.size());for(unsigned y=0;y<H;y++)memcpy(read->data()+size_t(y)*W*4,data+size_t(y)*pitch,W*4);
   gs_stagesurface_unmap(stage);
  }
  return double(ticks)/1e6;
 };
 for(int profile=0;profile<2;profile++){
  texture(profile);
  Frame a,b;draw(0,profile,false,&a);draw(1,profile,false,&b);
  double mean=0;int worst=0;size_t changed=0,over1=0;
  for(size_t i=0;i<a.size();i++){
   int err=std::abs(int(a[i])-int(b[i]));worst=std::max(worst,err);mean+=err;changed+=err>0;over1+=err>1;
   if(i%4==3)CHECK(a[i]==b[i]&&b[i]==255);
  }
  mean/=a.size();
  printf("TENSOR_PIXEL size=%ux%u profile=%d max=%d mean=%.8f changed=%zu over1=%zu\n",W,H,profile,worst,mean,changed,over1);
  CHECK(worst<=1);
  // Alternate order, reuse resources, and exclude CPU readback from timing.
  for(int j=0;j<8;j++){draw(0,profile,true,nullptr);draw(1,profile,true,nullptr);}
  std::vector<double> sample[2];
  for(int j=0;j<20;j++)for(int k=0;k<2;k++){int m=(j+k)%2;sample[m].push_back(draw(m,profile,true,nullptr));}
  for(auto& x:sample)std::sort(x.begin(),x.end());
  double old=(sample[0][9]+sample[0][10])*.5,new_=(sample[1][9]+sample[1][10])*.5;
  printf("TENSOR_GPU size=%ux%u profile=%d samples=20 old_ms=%.5f new_ms=%.5f ratio=%.3f\n",W,H,profile,old,new_,old/new_);fflush(stdout);
 }
 gs_texture_destroy(input);gs_timer_destroy(timer);gs_stagesurface_destroy(stage);gs_texrender_destroy(rt);
 for(auto* f:effects)gs_effect_destroy(f);
 obs_leave_graphics();obs_shutdown();
}
