#include <obs.h>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include <array>
#include <vector>
#include <string>
#include <cstdio>
#include <cstring>
#include <cmath>
constexpr unsigned W=128,H=96;
using Frame=std::vector<uint8_t>;
static Frame fixture(){
 Frame f(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  auto i=(y*W+x)*4;int k=x%2?8:0;
  f[i]=190+k;f[i+1]=120+k;f[i+2]=100+k;f[i+3]=255;
  if(x>=60&&x<64){f[i]=20;f[i+1]=20;f[i+2]=20;}
  if(y<12){f[i]=245;f[i+1]=240;f[i+2]=230;}
  if(y>=84){f[i]/=2;f[i+1]/=2;f[i+2]/=2;f[i+3]=128;}
 }
 return f;
}
static Frame draw(gs_effect_t*fx,const Frame& src,bool present,float mix){
 Frame mask(W*H*4,0);
 for(unsigned y=16;y<80;y++)for(unsigned x=30;x<98;x++)mask[(y*W+x)*4+3]=255;
 std::array<float,468*4> pts{};
 for(int id:{50,280}){pts[id*4]=(id==50?44.f:84.f)/W;pts[id*4+1]=48.f/H;pts[id*4+3]=1;}
 const uint8_t *p=src.data(),*m=mask.data(),*l=reinterpret_cast<const uint8_t*>(pts.data());
 auto*im=gs_texture_create(W,H,GS_RGBA,1,&p,0);
 auto*surface=gs_texture_create(W,H,GS_RGBA,1,&m,0);
 auto*landmarks=gs_texture_create(468,1,GS_RGBA32F,1,&l,0);
 auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 Frame out;
 if(im&&surface&&landmarks&&rt&&stage&&gs_texrender_begin(rt,W,H)){
  vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_blend_state_push();gs_enable_blending(false);gs_set_cull_mode(GS_NEITHER);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  auto tex=[&](const char*n,gs_texture_t*t){if(auto*q=gs_effect_get_param_by_name(fx,n))gs_effect_set_texture(q,t);};
  auto val=[&](const char*n,float x){if(auto*q=gs_effect_get_param_by_name(fx,n))gs_effect_set_float(q,x);};
  vec3 res;vec3_set(&res,W,H,float(W)/H);
  if(auto*q=gs_effect_get_param_by_name(fx,"hs_resolution"))gs_effect_set_vec3(q,&res);
  tex("image",im);tex("hs_face_surface",surface);tex("hs_landmarks",landmarks);
  val("hs_face_present",present?1:0);val("effect_mix",mix);val("radius",4);
  val("detail",0.12);val("tolerance",0.07);val("spread",0.2);val("threshold",0.4);
  vec4 blush;vec4_set(&blush,0.9,0.35,0.48,1);
  if(auto*q=gs_effect_get_param_by_name(fx,"blush_color"))gs_effect_set_vec4(q,&blush);
  while(gs_effect_loop(fx,"Draw"))gs_draw_sprite(nullptr,0,W,H);
  gs_matrix_pop();gs_projection_pop();gs_blend_state_pop();gs_texrender_end(rt);
  gs_stage_texture(stage,gs_texrender_get_texture(rt));
  uint8_t*data=nullptr;uint32_t stride=0;
  if(gs_stagesurface_map(stage,&data,&stride)){out.resize(W*H*4);
   for(unsigned y=0;y<H;y++)memcpy(out.data()+y*W*4,data+y*stride,W*4);
   gs_stagesurface_unmap(stage);}
 }
 if(im)gs_texture_destroy(im);if(surface)gs_texture_destroy(surface);if(landmarks)gs_texture_destroy(landmarks);
 if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);
 return out;
}
static int at(const Frame&f,unsigned x,unsigned y,unsigned c){return f[(y*W+x)*4+c];}
int main(int argc,char**argv){
 if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.output_width=v.base_width=W;v.output_height=v.base_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_enter_graphics();char*err=nullptr;auto*fx=gs_effect_create_from_file(argv[1],&err);
 if(err){fprintf(stderr,"%s\n",err);bfree(err);}
 if(!fx){obs_leave_graphics();obs_shutdown();return 4;}
 auto src=fixture(),dry=draw(fx,src,true,0),wet=draw(fx,src,true,1),lost=draw(fx,src,false,1);
 const std::string mode=argv[2];bool tracked=mode!="soft_focus";
 bool valid=dry.size()==src.size()&&wet.size()==src.size()&&lost.size()==src.size();
 bool bypass=valid&&dry==src,alpha=valid,local=valid,active=valid&&wet!=dry,behavior=false;
 if(valid){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   auto i=(y*W+x)*4;alpha&=wet[i+3]==src[i+3];
   if(tracked&&(x<30||x>=98||y<16||y>=80))
    for(unsigned c=0;c<4;c++)local&=wet[i+c]==src[i+c];
  }
  if(mode=="porcelain")behavior=std::abs(at(wet,44,48,0)-at(wet,45,48,0))<8&&at(wet,60,48,0)==20;
  if(mode=="complexion"){
   float dy=0.2126f*(at(wet,44,48,0)-at(src,44,48,0))+0.7152f*(at(wet,44,48,1)-at(src,44,48,1));
   behavior=at(wet,44,48,0)<at(src,44,48,0)&&std::abs(dy)<1;
  }
  if(mode=="rosewater")behavior=at(wet,44,48,0)>at(src,44,48,0)&&at(wet,74,68,0)==at(src,74,68,0);
  if(mode=="soft_focus")behavior=at(wet,44,12,0)>at(src,44,12,0)&&lost==wet;
 }
 bool fallback=valid&&(!tracked||lost==src);
 bool ok=bypass&&alpha&&local&&active&&behavior&&fallback;
 printf("BEAUTY_GPU %s dry=%d alpha=%d local=%d active=%d behavior=%d fallback=%d PASS=%d\n",mode.c_str(),bypass,alpha,local,active,behavior,fallback,ok);
 gs_effect_destroy(fx);obs_leave_graphics();obs_shutdown();return !ok;
}
