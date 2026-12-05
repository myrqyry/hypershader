// Controlled maps exercise the actual libobs shader techniques, not inference.
#include <obs.h>
#include <graphics/graphics.h>
#include <vector>
#include <cstdio>
#include <cmath>
#include <cstring>
constexpr unsigned W=64,H=48;
using F=std::vector<float>;
using B=std::vector<uint8_t>;
static gs_texture_t* tex(const F& f){
 const uint8_t* p=reinterpret_cast<const uint8_t*>(f.data());
 return gs_texture_create(W,H,GS_RGBA32F,1,&p,GS_DYNAMIC);
}
int main(int argc,char**argv){
 if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_enter_graphics();gs_set_cull_mode(GS_NEITHER);
 char*err=nullptr;auto* e=gs_effect_create_from_file(argv[1],&err);
 if(err){fprintf(stderr,"%s\n",err);bfree(err);}
 if(!e)return 4;
 auto p=[&](const char*n){return gs_effect_get_param_by_name(e,n);};
 for(auto n:{"sight_matte_seed","sight_depth_seed","sight_motion_seed","sight_follow","sight_clip","hs_sight_flow_linked_step","hs_sight_content_conflict"})if(!p(n)){printf("LIVING_SIGHT missing %s\n",n);return 1;}
 auto f=[&](const char*n,float v){if(auto*q=p(n))gs_effect_set_float(q,v);};
 auto i=[&](const char*n,int v){if(auto*q=p(n))gs_effect_set_int(q,v);};
 auto t=[&](const char*n,gs_texture_t*v){if(auto*q=p(n))gs_effect_set_texture(q,v);};
 F src(W*H*4),state(src.size()),matte(src.size()),depth(src.size()),flow(src.size());
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  auto k=4*(y*W+x);
  src[k]=.4f;src[k+1]=.2f;src[k+2]=.1f;src[k+3]=1;
  state[k]=.8f;state[k+1]=x>=12&&x<20?.4f:.1f;state[k+2]=1;state[k+3]=1;
  matte[k]=x>=W/2?1:0;matte[k+3]=1;
  depth[k]=y>=H/2?1:0;depth[k+3]=1;
  flow[k]=-8.f/W;flow[k+2]=1;
 }
 auto*input=tex(src);auto*old=tex(state);auto*mask=tex(matte);auto*z=tex(depth);auto*motion=tex(flow);
 auto*dst=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 auto draw=[&](float ms=0,float ds=0,float fs=0,float follow=0,int clip=0,float present=1,float linked=1,float conflict=0,float rate=1,int mode=0,bool display=false,float coverage=1){
  B result;gs_texrender_reset(dst);if(!gs_texrender_begin(dst,W,H))return result;
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  gs_blend_state_push();gs_enable_blending(false);
  t("image",input);t("hs_pass_field_previous",old);t("hs_pass_field",old);t("hs_segmentation",mask);t("hs_sight_depth",z);t("hs_sight_flow",motion);
  struct vec3 size;vec3_set(&size,W,H,float(W)/H);gs_effect_set_vec3(p("hs_pass_field_resolution"),&size);
  i("hs_graph_frame",1);i("pattern_model",0);i("sight_matte_mode",mode);i("sight_clip",clip);
  f("rate",rate);f("seed_scale",6);f("audio_envelope",0);f("effect_mix",1);f("source_seed",0);f("audio_seed",0);f("relief",0);
  struct vec4 white,black;vec4_set(&white,1,1,1,1);vec4_set(&black,0,0,0,1);
  gs_effect_set_vec4(p("light_color"),&white);gs_effect_set_vec4(p("dark_color"),&black);
  f("sight_matte_seed",ms);f("sight_depth_seed",ds);f("sight_motion_seed",fs);f("sight_follow",follow);
  f("hs_sight_matte_present",present);f("hs_sight_depth_present",present);f("hs_sight_flow_present",present);
  f("hs_sight_flow_linked_step",linked);f("hs_sight_content_conflict",conflict);f("hs_sight_flow_coverage",coverage);
  while(gs_effect_loop(e,display?"Draw":"Pass_field"))gs_draw_sprite(input,0,W,H);
  gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(dst);
  gs_stage_texture(stage,gs_texrender_get_texture(dst));uint8_t*ptr=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&ptr,&pitch)){if(pitch>=W*4){result.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(result.data()+y*W*4,ptr+y*pitch,W*4);}gs_stagesurface_unmap(stage);}
  return result;
 };
 auto px=[](const B& b,unsigned x,unsigned y,unsigned c=1){return b.size()==W*H*4?int(b[4*(y*W+x)+c]):-999;};
 auto base=draw(), subject=draw(1), background=draw(1,0,0,0,0,1,1,0,1,2), edge=draw(1,0,0,0,0,1,1,0,1,1), near=draw(0,1), motionSeed=draw(0,0,1), moved=draw(0,0,0,1);
 bool matteOK=px(subject,48,24)>px(base,48,24)+5&&px(subject,8,24)==px(base,8,24)&&px(background,8,24)>px(base,8,24)+5&&px(background,48,24)==px(base,48,24);
 bool edgeOK=px(edge,31,24)>px(base,31,24)+5&&px(edge,8,24)==px(base,8,24)&&px(edge,48,24)==px(base,48,24);
 bool depthOK=px(near,48,36)>px(base,48,36)+5&&px(near,48,8)==px(base,48,8);
 bool motionOK=px(motionSeed,48,24)>px(base,48,24)+5&&px(moved,24,24)>px(base,24,24)+30&&px(moved,16,24)<px(base,16,24)-30;
 bool fallback=draw(1,1,1,1,0,0)==base&&draw(0,0,1,1,0,1,0)==base&&draw(0,0,1,1,0,1,1,1)==base&&draw(0,0,1,1,0,1,1,0,1,0,false,.1f)==base;
 F weak=flow;for(size_t k=2;k<weak.size();k+=4)weak[k]=.1f;
 gs_texture_set_image(motion,reinterpret_cast<const uint8_t*>(weak.data()),W*16,false);
 bool lowConfidence=draw(0,0,1,1)==base;
 gs_texture_set_image(motion,reinterpret_cast<const uint8_t*>(flow.data()),W*16,false);
 bool frozen=draw(1,1,1,1,0,1,1,0,0)==draw(0,0,0,0,0,1,1,0,0);
 auto full=draw(0,0,0,0,0,1,1,0,1,0,true),clip=draw(0,0,0,0,1,1,1,0,1,0,true),dry=draw(0,0,0,0,1,0,1,0,1,0,true);
 bool clipping=px(clip,48,24,0)==px(full,48,24,0)&&px(clip,8,24,0)==102&&px(dry,48,24,0)==102&&px(dry,8,24,0)==102;
 printf("LIVING_SIGHT matte=%d edge=%d depth=%d motion=%d fallback=%d low_confidence=%d frozen=%d clip=%d\n",matteOK,edgeOK,depthOK,motionOK,fallback,lowConfidence,frozen,clipping);
 for(auto*x:{input,old,mask,z,motion})gs_texture_destroy(x);
 gs_stagesurface_destroy(stage);gs_texrender_destroy(dst);gs_effect_destroy(e);obs_leave_graphics();obs_shutdown();
 return !(matteOK&&edgeOK&&depthOK&&motionOK&&fallback&&lowConfidence&&frozen&&clipping);
}
