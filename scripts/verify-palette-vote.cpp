#include <obs.h>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include <array>
#include <vector>
#include <cstdio>
#include <cstring>
#include <algorithm>
using Frame=std::vector<uint8_t>;
constexpr unsigned W=19,H=13;
using RGB=std::array<uint8_t,3>;
constexpr RGB red{206,98,87},blue{40,91,109},cream{243,231,206};
static void put(Frame& f,unsigned x,unsigned y,RGB rgb,uint8_t a=255){
 size_t i=4*(y*W+x);for(int k=0;k<3;k++)f[i+k]=(rgb[k]*unsigned(a)+127)/255;f[i+3]=a;
}
static bool rgb(const Frame& f,unsigned x,unsigned y,RGB expected){
 size_t i=4*(y*W+x);return f.size()==W*H*4&&std::equal(expected.begin(),expected.end(),f.begin()+i);
}
static void sizeparam(gs_effect_t* e,const char* n,unsigned w,unsigned h){
 vec3 s{};vec3_set(&s,w,h,float(w)/h);auto*p=gs_effect_get_param_by_name(e,n);if(p)gs_effect_set_vec3(p,&s);
}
int main(int argc,char**argv){
 if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=32;v.base_height=v.output_height=32;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_enter_graphics();char* err=nullptr;auto* e=gs_effect_create_from_file(argv[1],&err);
 if(err){fprintf(stderr,"%s\n",err);bfree(err);}if(!e){obs_leave_graphics();obs_shutdown();return 4;}
 Frame fixture(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  RGB color=cream;uint8_t a=255;
  if(x<4&&y<4)color=(x>=2&&y>=2)?blue:red; // 3:1
  if(x>=4&&x<8&&y<4)color=x<6?blue:red; // 2:2, first sample wins
  if(x>=8&&x<12&&y<4){color=red;a=(x<10&&y<2)?255:0;} // 1 eligible
  if(x>=12&&x<16&&y<4){color={205,97,86};a=(x<14)?255:0;} // 2 eligible
  if(x>=16&&y<4)color=blue; // truncated right edge
  if(x<4&&y>=4&&y<8)color={16,16,208}; // hue penalty changes the winning swatch
  if(x>=4&&x<8&&y>=4&&y<8){color={255,0,0};a=128;}
  if(y>=12)color=red; // truncated bottom edge
  put(fixture,x,y,color,a);
 }
 // Coverage fallback must preserve a color not in the palette.
 put(fixture,8,0,{17,23,31});put(fixture,9,0,{17,23,31});put(fixture,8,1,{17,23,31});put(fixture,9,1,{17,23,31});
 const uint8_t* p=fixture.data();auto* input=gs_texture_create(W,H,GS_RGBA,1,&p,0);
 auto* atlas=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto* out=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 auto draw=[&](float mix,float minimum,float cell,float hue=1.f,float threshold=.5f){
  Frame result;
  auto pass=[&](gs_texrender_t* rt,const char* tech,unsigned w,unsigned h){
   gs_texrender_reset(rt);if(!gs_texrender_begin(rt,w,h))return false;
   gs_blend_state_push();gs_enable_blending(false);gs_set_cull_mode(GS_NEITHER);gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,w,0,h,-100,100);
   sizeparam(e,"hs_resolution",w,h);sizeparam(e,"hs_graph_output_resolution",W,H);sizeparam(e,"hs_pass_vote_resolution",(W+3)/4,(H+3)/4);
   gs_effect_set_texture(gs_effect_get_param_by_name(e,"image"),input);
   gs_effect_set_texture(gs_effect_get_param_by_name(e,"hs_pass_vote"),rt==out?gs_texrender_get_texture(atlas):input);
   for(auto kv:{std::pair<const char*,float>{"pixel_size",cell},{"effect_mix",mix},{"minimum_coverage",minimum},{"alpha_threshold",threshold},{"hue_preserve",hue}})gs_effect_set_float(gs_effect_get_param_by_name(e,kv.first),kv.second);
   bool drew=false;while(gs_effect_loop(e,tech)){gs_draw_sprite(input,0,w,h);drew=true;}
   gs_matrix_pop();gs_projection_pop();gs_blend_state_pop();gs_texrender_end(rt);return drew;
  };
  if(pass(atlas,"Pass_vote",(W+3)/4,(H+3)/4)&&pass(out,"Draw",W,H)){
   gs_stage_texture(stage,gs_texrender_get_texture(out));uint8_t* q=nullptr;uint32_t pitch=0;
   if(gs_stagesurface_map(stage,&q,&pitch)){result.resize(fixture.size());for(unsigned y=0;y<H;y++)memcpy(result.data()+y*W*4,q+y*pitch,W*4);gs_stagesurface_unmap(stage);}
  }return result;
 };
 auto wet=draw(1,2,4),dry=draw(0,2,4),strict=draw(1,3,4),wide=draw(1,2,8);
 bool vote=rgb(wet,0,0,red)&&rgb(wet,3,3,red)&&rgb(wet,4,0,blue)&&rgb(wet,7,0,blue);
 bool coverage=rgb(wet,8,0,{17,23,31})&&rgb(wet,12,0,red)&&rgb(strict,8,0,{17,23,31})&&rgb(strict,12,0,{205,97,86})&&rgb(wet,18,0,blue)&&rgb(wet,18,12,red);
 bool alpha=wet.size()==fixture.size();for(size_t i=3;alpha&&i<wet.size();i+=4)alpha=wet[i]==fixture[i];
 Frame dry_ref=fixture;
 for(unsigned y=4;y<8;y++)for(unsigned x=4;x<8;x++)dry_ref[4*(y*W+x)]=255;
 bool bypass=dry==dry_ref,resize=wide.size()==fixture.size()&&wide!=wet;
 auto hue0=draw(1,2,4,0),hue4=draw(1,2,4,4),opaqueOnly=draw(1,2,4,1,1);
 bool hue=rgb(hue0,0,4,{93,75,130})&&rgb(hue4,0,4,{52,64,91});
 bool threshold=rgb(opaqueOnly,4,4,{255,0,0})&&!rgb(wet,4,4,{255,0,0});

 printf("PALETTE_VOTE majority_tie=%d coverage_edges=%d alpha=%d bypass=%d size_response=%d hue_response=%d threshold_response=%d PASS=%d\n",vote,coverage,alpha,bypass,resize,hue,threshold,vote&&coverage&&alpha&&bypass&&resize&&hue&&threshold);
 gs_stagesurface_destroy(stage);gs_texrender_destroy(out);gs_texrender_destroy(atlas);gs_texture_destroy(input);gs_effect_destroy(e);obs_leave_graphics();obs_shutdown();
 return vote&&coverage&&alpha&&bypass&&resize&&hue&&threshold?0:1;
}
