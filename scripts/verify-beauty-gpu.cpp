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
static Frame draw(gs_effect_t*fx,const Frame& src,bool present,float mix,int variant=0){
 Frame mask(W*H*4,0);
 for(unsigned y=16;y<80;y++)for(unsigned x=30;x<98;x++){
  // Simulate an occlusion gap and a face contour close to the warped eye.
  if(variant==12&&(x<43||x==51))continue;
  mask[(y*W+x)*4+3]=255;
 }
 std::array<float,468*4> pts{};
 auto put=[&](int id,float x,float y){
  if(variant==1){float dx=x-64,dy=y-48;x=64-dy;y=48+dx;}
  if(variant==3&&id==13)return;
  if(variant==4&&(id==50||id==280||id==1||id==10||id==152))return;
  pts[id*4]=x/W;pts[id*4+1]=y/H;pts[id*4+3]=1;
 };
 put(50,44,48);put(280,84,48);put(1,64,48);put(10,64,20);put(152,64,76);
 const int eyes[2][8]={{133,158,159,160,33,144,145,153},{362,385,386,387,263,373,374,380}};
 for(int e=0;e<2;e++)for(int i=0;i<8;i++){
  float t=3.14159265f+i*3.14159265f/4;
  put(eyes[e][i],(e?83:45)+10*std::cos(t),34+(variant==2?0:4)*std::sin(t));
 }
 const int outer[]={61,40,37,0,267,270,291,321,314,17,84,91};
 const int inner[]={78,81,13,311,308,402,14,178};
 for(int i=0;i<12;i++){float t=3.14159265f+i*3.14159265f/6;put(outer[i],64+15*std::cos(t),66+7*std::sin(t));}
 for(int i=0;i<8;i++){float t=3.14159265f+i*3.14159265f/4;put(inner[i],64+10*std::cos(t),(variant==13?66.5f:66.f)+(variant==13?0.f:2.f)*std::sin(t));}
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
  vec4 lip;vec4_set(&lip,0.85,0.05,0.3,1);
  if(auto*q=gs_effect_get_param_by_name(fx,"lip_color"))gs_effect_set_vec4(q,&lip);
  vec4 liner;vec4_set(&liner,0.08,0.03,0.09,1);
  if(auto*q=gs_effect_get_param_by_name(fx,"liner_color"))gs_effect_set_vec4(q,&liner);
  val("key",variant==5?-0.65:0.65);val("fill",0.1);val("warmth",0.0);
  val("eye_size",variant==6?-0.35:0.35);val("nose_width",0.0);val("cheek_shape",0.0);
  if(variant==7){val("eye_size",0);val("nose_width",0);val("cheek_shape",0);val("key",0);val("fill",0);}
  if(variant>=8&&variant<=11){
   val("eye_size",0);val("key",0);val("fill",0);
   if(variant==8)val("nose_width",0.35);
   if(variant==9)val("cheek_shape",0.35);
   if(variant==10)val("warmth",0.7);
   if(variant==11)val("fill",0.7);
  }
  val("gloss",0.4);val("thickness",0.12);val("lift",0.5);val("sheen",0.5);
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
  if(mode=="lip_glaze"){
   auto closed=draw(fx,src,true,1,13);
   bool closed_tint=closed.size()==src.size()&&at(closed,66,66,1)+8<at(src,66,66,1);
   bool open_gap=at(wet,66,66,1)==at(src,66,66,1);
   std::printf("BEAUTY_GPU lip_aperture closed_tint=%d open_gap=%d\n",closed_tint,open_gap);
   behavior=closed_tint&&open_gap&&at(wet,66,61,1)<at(src,66,61,1)&&at(wet,44,48,1)==at(src,44,48,1);
  }
  if(mode=="lashline")behavior=at(wet,45,29,0)<at(src,45,29,0)&&at(wet,45,34,0)==at(src,45,34,0)&&at(wet,45,42,0)==at(src,45,42,0);
  if(mode=="bright_eyes")behavior=at(wet,45,41,0)>at(src,45,41,0)&&at(wet,45,34,0)==at(src,45,34,0)&&at(wet,45,26,0)==at(src,45,26,0);
  if(mode=="dewdrop")behavior=at(wet,44,48,0)>at(src,44,48,0)&&at(wet,60,48,0)==at(src,60,48,0);
  if(mode=="studio_light"){
   auto reverse=draw(fx,src,true,1,5),neutral=draw(fx,src,true,1,7);
   behavior=reverse.size()==src.size()&&neutral==src&&at(wet,84,48,0)>at(wet,44,48,0)&&at(reverse,84,48,0)<at(reverse,44,48,0);
   auto warm=draw(fx,src,true,1,10),fillOnly=draw(fx,src,true,1,11);
   behavior&=warm.size()==src.size()&&fillOnly.size()==src.size();
   if(behavior)behavior=at(warm,44,48,0)>at(src,44,48,0)&&at(warm,44,48,2)<at(src,44,48,2)&&at(fillOnly,60,48,0)>at(src,60,48,0);
  }
  if(mode=="face_sculpt"){
   auto reverse=draw(fx,src,true,1,6),neutral=draw(fx,src,true,1,7);
   behavior=reverse.size()==src.size()&&neutral==src&&reverse!=wet&&at(wet,52,34,0)!=at(src,52,34,0)&&at(wet,44,66,0)==at(src,44,66,0);
   auto nose=draw(fx,src,true,1,8),cheeks=draw(fx,src,true,1,9);
   behavior&=nose.size()==src.size()&&cheeks.size()==src.size()&&nose!=src&&cheeks!=src&&nose!=cheeks;
   if(behavior)behavior=at(nose,59,48,0)!=at(src,59,48,0)&&at(nose,44,48,0)==at(src,44,48,0)&&at(cheeks,49,48,0)!=at(src,49,48,0)&&at(cheeks,64,48,0)==at(src,64,48,0);
  }
 }
 bool geometry=true;
 if(mode=="lip_glaze"||mode=="lashline"||mode=="bright_eyes"){
  auto rotated=draw(fx,src,true,1,1);
  auto invalid=draw(fx,src,true,1,mode=="lip_glaze"?3:2);
  geometry=rotated.size()==src.size()&&invalid==src;
  if(geometry){
   if(mode=="lip_glaze")geometry=at(rotated,50,50,1)<at(src,50,50,1)&&at(rotated,45,50,1)==at(src,45,50,1);
   if(mode=="lashline")geometry=at(rotated,82,29,0)<at(src,82,29,0)&&at(rotated,77,29,0)==at(src,77,29,0);
   if(mode=="bright_eyes")geometry=at(rotated,70,29,0)>at(src,70,29,0)&&at(rotated,77,29,0)==at(src,77,29,0);
  }
 }
 if(mode=="studio_light"||mode=="face_sculpt"){
  auto invalid=draw(fx,src,true,1,4),rotated=draw(fx,src,true,1,1);
  geometry=invalid==src&&rotated.size()==src.size()&&rotated!=wet;
  if(geometry&&mode=="studio_light")geometry=at(rotated,64,68,0)>at(rotated,64,28,0);
 }
 if(mode=="face_sculpt"){
  auto guarded=draw(fx,src,true,1,12);
  geometry&=guarded.size()==src.size();
  if(geometry){
   bool interior=false;
   for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
    auto i=(y*W+x)*4;
    bool protectedEdge=x<=55;
    if(protectedEdge)for(unsigned c=0;c<4;c++)geometry&=guarded[i+c]==src[i+c];
    if(x>=70&&x<=90&&guarded[i]!=src[i])interior=true;
   }
   geometry&=interior;
  }
 }
 Frame translucent=src;
 for(size_t i=0;i<translucent.size();i+=4){
  for(unsigned c=0;c<4;c++)translucent[i+c]/=2;
 }
 auto partialDry=draw(fx,translucent,true,0),partialWet=draw(fx,translucent,true,1);
 bool partial=partialDry==translucent&&partialWet.size()==translucent.size();
 if(partial)for(size_t i=0;i<partialWet.size();i+=4){
   partial&=partialWet[i+3]==translucent[i+3];
   for(unsigned c=0;c<3;c++)partial&=partialWet[i+c]<=partialWet[i+3];
 }
 bool fallback=valid&&(!tracked||lost==src);
 bool ok=bypass&&alpha&&local&&active&&behavior&&fallback&&geometry&&partial;
 printf("BEAUTY_GPU %s dry=%d alpha=%d local=%d active=%d behavior=%d fallback=%d geometry=%d partial=%d PASS=%d\n",mode.c_str(),bypass,alpha,local,active,behavior,fallback,geometry,partial,ok);
 gs_effect_destroy(fx);obs_leave_graphics();obs_shutdown();return !ok;
}
