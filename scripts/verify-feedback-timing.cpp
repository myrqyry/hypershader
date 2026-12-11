// Isolated real shader passes. Float surfaces avoid conflating coefficient
// correctness with the separately tracked RGBA8 simulation quantization.
#include <obs.h>
#include <graphics/graphics.h>
#include <graphics/vec3.h>
#include <util/bmem.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
constexpr unsigned W=16,H=16;
static std::string read(const std::string& path){std::ifstream in(path);return {std::istreambuf_iterator<char>(in),{}};}
int main(int argc,char**argv){
 if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_enter_graphics();gs_set_cull_mode(GS_NEITHER);
 auto constant=[](float r,float g,float b){std::vector<float> f(W*H*4);for(size_t i=0;i<f.size();i+=4){f[i]=r;f[i+1]=g;f[i+2]=b;f[i+3]=1;}const uint8_t*p=(const uint8_t*)f.data();return gs_texture_create(W,H,GS_RGBA32F,1,&p,0);};
 auto*black=constant(0,0,0);auto*prior=constant(.8f,.4f,.2f);auto*velocity=constant(.5f,.5f,0);
 auto*target=gs_texrender_create(GS_RGBA32F,GS_ZS_NONE);auto*alternate=gs_texrender_create(GS_RGBA32F,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA32F);
 if(!black||!prior||!velocity||!target||!alternate||!stage)return 4;
 bool pass=true;
 for(auto name:{"filter.vidicon_afterglow","filter.ink_currents","ink_reaction_buffers","filter.liquid_light","filter.ripple_glass"}){
  auto path=std::string(argv[1])+"/shaders/root/"+name+".effect";auto code=read(path);
  const std::string inc="#include \"../../stdlib/feedback.glsl\"";
  auto at=code.find(inc);if(at!=std::string::npos)code.replace(at,inc.size(),read(std::string(argv[1])+"/stdlib/feedback.glsl"));
  char*err=nullptr;auto*effect=gs_effect_create(code.c_str(),path.c_str(),&err);if(err){puts(err);bfree(err);}if(!effect)return 5;
  auto real=[&](const char*n,float x){if(auto*p=gs_effect_get_param_by_name(effect,n))gs_effect_set_float(p,x);};
  auto tex=[&](const char*n,gs_texture_t*t){if(auto*p=gs_effect_get_param_by_name(effect,n))gs_effect_set_texture(p,t);};
  bool vid=std::string(name)=="filter.vidicon_afterglow",ink=std::string(name)=="filter.ink_currents",liquid=std::string(name)=="filter.liquid_light",ripple=std::string(name)=="filter.ripple_glass";
  auto sample=[&](float dt,float retention,const char*tech,int count=1){
   gs_texture_t* previous=prior;
   for(int frame=0;frame<count;frame++){
   auto*dest=frame%2?alternate:target;
   gs_texrender_reset(dest);if(!gs_texrender_begin(dest,W,H))return -1.f;
   gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
   gs_blend_state_push();gs_enable_blending(false);
   tex("image",black);tex("hs_buffer_a",(ink||ripple||liquid)?velocity:black);tex("hs_buffer_b",black);tex("hs_buffer_a_previous",previous);tex("hs_buffer_b_previous",previous);
   real("hs_delta_time",dt);real("phosphor_decay",retention);real("bloom_retention",retention);real("pigment_decay",retention);real("trail_decay",retention);real("persistence",retention);real("caustic_persistence",retention);real("flow_speed",0);real("video_influence",0);real("audio_response",0);real("pigment_injection",0);real("highlight_threshold",.23f);real("bloom_radius",1);
   vec3 res;vec3_set(&res,W,H,1);if(auto*p=gs_effect_get_param_by_name(effect,"hs_resolution"))gs_effect_set_vec3(p,&res);
   if(auto*p=gs_effect_get_param_by_name(effect,"hs_graph_frame"))gs_effect_set_int(p,1);
   while(gs_effect_loop(effect,tech))gs_draw_sprite(black,0,W,H);
   gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(dest);
   previous=gs_texrender_get_texture(dest);if(!previous)return -1.f;
   }
   gs_stage_texture(stage,previous);uint8_t*p=nullptr;uint32_t pitch=0;float out=-1;
   if(gs_stagesurface_map(stage,&p,&pitch)){memcpy(&out,p+H/2*pitch+W/2*16,4);gs_stagesurface_unmap(stage);}return out;
  };
  for(const char*tech:vid?std::vector<const char*>{"BufferA","BufferB"}:std::vector<const char*>{"BufferB"}){
   float a=sample(1.f/30,.92f,tech),b=sample(1.f/60,.92f,tech),c=sample(1.f/120,.92f,tech),z=sample(0,.92f,tech),stall=sample(1,.92f,tech),zero=sample(1.f/60,0,tech);
   const float fresh=liquid?zero:0.f;
   auto expect=[&](float steps){return fresh+(.8f-fresh)*std::pow(.92f,steps);};
   bool good=std::abs(a-expect(2))<.0001f&&std::abs(b-expect(1))<.0001f&&std::abs(c-expect(.5f))<.0001f&&std::abs(z-.8f)<.0001f&&std::abs(stall-expect(15))<.0001f&&(liquid||std::abs(zero)<.0001f);
   // Repeated actual ping-pong draws for one simulated second; no
   // analytic extrapolation from a single frame.
   float s30=sample(1.f/30,.92f,tech,30),s60=sample(1.f/60,.92f,tech,60),s120=sample(1.f/120,.92f,tech,120);
   good&=std::abs(s30-expect(60))<.0001f&&std::abs(s60-expect(60))<.0001f&&std::abs(s120-expect(60))<.0001f;
   printf("FEEDBACK_TIMING %s %s step=%.6f/%.6f/%.6f held=%.6f stall=%.6f zero=%.6f one_second=%.6f/%.6f/%.6f PASS=%d\n",name,tech,a,b,c,z,stall,zero,s30,s60,s120,good);
   pass&=good;
  }
  gs_effect_destroy(effect);
 }
 gs_stagesurface_destroy(stage);gs_texrender_destroy(alternate);gs_texrender_destroy(target);gs_texture_destroy(velocity);gs_texture_destroy(prior);gs_texture_destroy(black);obs_leave_graphics();obs_shutdown();return pass?0:1;
}
