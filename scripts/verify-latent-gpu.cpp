// Real libobs pixel and control-response checks; no camera or installed scene.
#include <obs.h>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <regex>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>
constexpr unsigned W=128,H=96;
using Frame=std::vector<uint8_t>;
struct Control{std::string name;float value=0,lo=0,hi=0;bool color=false;float r=0,g=0,b=0;};
static gs_texture_t* input=nullptr;
static Frame draw(gs_effect_t*fx,const std::vector<Control>& controls,int changed=-1,int endpoint=0,float time=4.25f){
 Frame out;auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(rt&&stage&&gs_texrender_begin(rt,W,H)){
  vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_blend_state_push();gs_enable_blending(false);gs_set_cull_mode(GS_NEITHER);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  vec3 res;vec3_set(&res,W,H,float(W)/H);gs_effect_set_vec3(gs_effect_get_param_by_name(fx,"hs_resolution"),&res);
  gs_effect_set_float(gs_effect_get_param_by_name(fx,"hs_time"),time);
  for(size_t i=0;i<controls.size();i++){
   const auto &c=controls[i];auto*q=gs_effect_get_param_by_name(fx,c.name.c_str());if(!q)continue;
   if(c.color){vec3 val;if(int(i)==changed)vec3_set(&val,endpoint?1:0,endpoint?0:1,endpoint?1:0);else vec3_set(&val,c.r,c.g,c.b);gs_effect_set_vec3(q,&val);}
   else gs_effect_set_float(q,int(i)==changed?(endpoint?c.hi:c.lo):c.value);
  }
  if(input){
   if(auto*image=gs_effect_get_param_by_name(fx,"image"))gs_effect_set_texture(image,input);
   if(auto*history=gs_effect_get_param_by_name(fx,"hs_history"))gs_effect_set_texture(history,input);
  }
  if(auto*dt=gs_effect_get_param_by_name(fx,"hs_delta_time"))gs_effect_set_float(dt,1.f/60.f);
  while(gs_effect_loop(fx,"Draw"))gs_draw_sprite(input,0,W,H);
  gs_matrix_pop();gs_projection_pop();gs_blend_state_pop();gs_texrender_end(rt);
  gs_stage_texture(stage,gs_texrender_get_texture(rt));uint8_t*data=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&data,&pitch)){out.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(out.data()+y*W*4,data+y*pitch,W*4);gs_stagesurface_unmap(stage);}
 }
 if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);return out;
}
static size_t delta(const Frame&a,const Frame&b){if(a.size()!=W*H*4||a.size()!=b.size())return 0;size_t n=0;for(size_t i=0;i<a.size();i++)n+=std::abs(int(a[i])-int(b[i]))>1;return n;}
int main(int argc,char**argv){
 if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
 std::ifstream in(argv[1]);std::string line;
 std::regex decl(R"re(^uniform (float3|float) ([A-Za-z_][A-Za-z_0-9]*);.*@default (?:"([^"]+)"|([^ ]+)))re");
 std::regex minre(R"(@min ([^ ]+))"),maxre(R"(@max ([^ ]+))");
 std::vector<Control> controls;
 while(std::getline(in,line)){
  std::smatch m;if(!std::regex_search(line,m,decl))continue;
  Control c;c.name=m[2];c.color=m[1]=="float3";
  if(c.color){char comma;std::istringstream ss(m[3]);ss>>c.r>>comma>>c.g>>comma>>c.b;if(!ss)return 2;}
  else{c.value=std::stof(m[4]);std::smatch a,b;if(!std::regex_search(line,a,minre)||!std::regex_search(line,b,maxre))return 2;c.lo=std::stof(a[1]);c.hi=std::stof(b[1]);}
  controls.push_back(c);
 }
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_enter_graphics();char*error=nullptr;std::ifstream shader(argv[1]);std::string text((std::istreambuf_iterator<char>(shader)),{});
 const bool filter=text.find("uniform texture2d image;")!=std::string::npos;
 Frame fixture(W*H*4);
 const bool history=text.find("uniform texture2d hs_history;")!=std::string::npos;
 if(filter||history){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   auto i=(y*W+x)*4;fixture[i]=uint8_t((x*3+y*7)%256);fixture[i+1]=uint8_t((x*9+y*2)%256);fixture[i+2]=uint8_t((x*11+y*13)%256);fixture[i+3]=255;
  }
  const uint8_t* data=fixture.data();input=gs_texture_create(W,H,GS_RGBA,1,&data,0);
 }
 auto*fx=gs_effect_create(text.c_str(),argv[1],&error);
 if(error){fprintf(stderr,"%s\n",error);bfree(error);}if(!fx){obs_leave_graphics();obs_shutdown();return 4;}
 auto base=draw(fx,controls),later=draw(fx,controls,-1,0,9.25f);
 bool ok=base.size()==W*H*4&&(!filter?delta(base,later)>0:delta(base,fixture)>0)&&controls.size()>=(std::string(argv[1]).find(".numo_")!=std::string::npos?5:std::string(argv[1]).find("source.diffusion_ribbons.effect")!=std::string::npos?7:9);
 unsigned low=255,high=0;for(size_t i=0;i+3<base.size();i+=4){for(int k=0;k<3;k++){low=std::min(low,unsigned(base[i+k]));high=std::max(high,unsigned(base[i+k]));}ok&=base[i+3]==255;}
 ok&=high>low+20;
 size_t responsive=0;
 for(size_t i=0;i<controls.size();i++){
  const auto&a=controls[i];auto lo=draw(fx,controls,int(i),0),hi=draw(fx,controls,int(i),1);
  const size_t changes=std::max({delta(lo,hi),delta(base,lo),delta(base,hi)});bool pass=changes>0;
  if(a.name=="effect_mix")pass=pass&&lo==fixture;
  if(history&&a.name=="hold")pass=pass&&hi==fixture;
  if(history&&a.name=="clear"){
   bool black=hi.size()==fixture.size();
   for(size_t j=0;black&&j<hi.size();j+=4)black&=hi[j]==0&&hi[j+1]==0&&hi[j+2]==0&&hi[j+3]==255;
   pass&=black;
  }
  printf("LATENT_CONTROL %s delta=%zu PASS=%d\n",a.name.c_str(),changes,pass);ok&=pass;responsive+=pass;
 }
 if(std::string(argv[1]).find("filter.cel_residual.effect")!=std::string::npos){
  // At default radius and full gamut clamp, each channel must stay
  // inside the exact 3x3 neighborhood range (allow one byte rounding).
  bool bounded=base.size()==fixture.size();
  size_t violations=0;
  for(unsigned y=0;bounded&&y<H;y++)for(unsigned x=0;x<W;x++)for(int k=0;k<3;k++){
   int low=255,high=0;
   for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){
    auto i=(std::clamp(int(y)+dy,0,int(H)-1)*W+std::clamp(int(x)+dx,0,int(W)-1))*4+k;
    low=std::min(low,int(fixture[i]));high=std::max(high,int(fixture[i]));
   }
   int value=base[(y*W+x)*4+k];violations+=value<low-1||value>high+1;
  }
  bounded&=violations==0;ok&=bounded;
  printf("CEL_RESIDUAL_GAMUT violations=%zu PASS=%d\n",violations,bounded);
  gs_texture_destroy(input);
  Frame flat(W*H*4,128);
  for(size_t i=3;i<flat.size();i+=4)flat[i]=255;
  const uint8_t* data=flat.data();input=gs_texture_create(W,H,GS_RGBA,1,&data,0);
  bool stable=draw(fx,controls)==flat;ok&=stable;
  printf("CEL_RESIDUAL_FLAT PASS=%d\n",stable);
 }
 printf("LATENT_GPU %s responsive=%zu/%zu time_delta=%zu range=%u..%u PASS=%d\n",argv[1],responsive,controls.size(),delta(base,later),low,high,ok);
 gs_effect_destroy(fx);if(input)gs_texture_destroy(input);obs_leave_graphics();obs_shutdown();return ok?0:1;
}
