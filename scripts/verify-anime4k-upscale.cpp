#include <regex>
#include <fstream>
#include <array>
#include <cmath>
#include <util/platform.h>
// Audit every shipped effect through the real loader and its advertised OBS lane.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <vector>
#include <algorithm>
#include <chrono>
#include <thread>
#include <mutex>
#include <cstring>
#include <cstdio>
#include "shader/shader_display_name.h"
namespace fs=std::filesystem;
using namespace std::chrono_literals;
#ifndef HS_TEST_WIDTH
#define HS_TEST_WIDTH 160
#define HS_TEST_HEIGHT 96
#endif
constexpr unsigned W=HS_TEST_WIDTH,H=HS_TEST_HEIGHT;
using Frame=std::vector<uint8_t>;
static std::mutex uiMutex;
static std::vector<std::pair<obs_task_t,void*>> uiTasks;
static void queueUI(obs_task_t task,void*arg,bool wait){
 if(wait)std::abort();
 std::lock_guard<std::mutex> lock(uiMutex);uiTasks.emplace_back(task,arg);
}
static void drainUI(){
 std::vector<std::pair<obs_task_t,void*>> tasks;
 {std::lock_guard<std::mutex> lock(uiMutex);tasks.swap(uiTasks);}
 for(auto&t:tasks)t.first(t.second);
}
static const char* pcmName(void*){return "Spatial PCM";}
static void* pcmCreate(obs_data_t*,obs_source_t*){return new int(1);}
static void pcmDestroy(void*p){delete static_cast<int*>(p);}
struct Fixture{gs_texture_t* texture=nullptr;unsigned w=W,h=H;bool hdr=false;};
static const char* fixtureName(void*){return "Audit video";}
static unsigned width(void*p){return static_cast<Fixture*>(p)->w;}
static unsigned height(void*p){return static_cast<Fixture*>(p)->h;}
static enum gs_color_space fixtureColor(void*p,size_t,const enum gs_color_space*){
 return static_cast<Fixture*>(p)->hdr?GS_CS_709_EXTENDED:GS_CS_SRGB;
}
static void* create(obs_data_t*settings,obs_source_t*){
 auto*f=new Fixture;f->hdr=obs_data_get_bool(settings,"fixture_hdr");
 if(obs_data_has_user_value(settings,"fixture_width")){
  f->w=unsigned(obs_data_get_int(settings,"fixture_width"));
  f->h=unsigned(obs_data_get_int(settings,"fixture_height"));
  return f; // Boundary-only source: no huge GPU allocation or render.
 }
 Frame frame(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
 auto i=(y*W+x)*4;frame[i]=uint8_t(x*255/(W-1));frame[i+1]=uint8_t(y*255/(H-1));frame[i+2]=((x/13+y/11)%2)*200+20;frame[i+3]=255;}
 if(obs_data_get_bool(settings,"alpha_fixture")){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){auto i=(y*W+x)*4;frame[i]=frame[i+1]=frame[i+2]=0;frame[i+3]=x<W/3?0:x<2*W/3?128:255;}
 }
 if(obs_data_get_bool(settings,"lookdev_edge_fixture")){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   auto i=(y*W+x)*4;
   const unsigned value=x<W/2?12:250;
   frame[i]=frame[i+1]=frame[i+2]=value;frame[i+3]=255;
  }
 }
 if(obs_data_get_bool(settings,"cel_soft_edges")){
  const uint8_t profile[]={24,24,45,103,187,228,228,187,103,45};
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   const auto i=(y*W+x)*4;
   frame[i]=frame[i+1]=frame[i+2]=profile[x%10];frame[i+3]=255;
  }
 }
 if(obs_data_get_bool(settings,"solid_fixture")){for(size_t i=0;i<frame.size();i+=4){frame[i]=230;frame[i+1]=20;frame[i+2]=90;frame[i+3]=255;}}
 if(obs_data_get_bool(settings,"pattern_fixture")){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   size_t i=(y*W+x)*4; unsigned zone=x*4/W; unsigned a=y<H/2?255:128;
   for(unsigned c=0;c<3;c++)frame[i+c]=zone==3?127:zone==c?255:0;
   if(zone==0&&y<H/8)frame[i]=224;
   if(zone==0&&y>=H/8&&y<H/4)frame[i]=128;
   frame[i+3]=a;
  }
 }
 int spatialColor=obs_data_get_int(settings,"spatial_color");
 if(spatialColor>=1&&spatialColor<=3){
  const int colors[3][3]={{230,20,90},{20,220,70},{50,70,240}};
  for(size_t i=0;i<frame.size();i+=4){for(int c=0;c<3;c++)frame[i+c]=colors[spatialColor-1][c];frame[i+3]=255;}
 }
 if(obs_data_get_bool(settings,"premul_fixture")){for(size_t i=0;i<frame.size();i+=4){frame[i]=115;frame[i+1]=10;frame[i+2]=45;frame[i+3]=128;}}
 const uint8_t*p=frame.data();obs_enter_graphics();f->texture=gs_texture_create(W,H,GS_RGBA,1,&p,0);obs_leave_graphics();return f;
}
static void destroy(void*p){auto*f=static_cast<Fixture*>(p);if(f->texture){obs_enter_graphics();gs_texture_destroy(f->texture);obs_leave_graphics();}delete f;}
static void render(void*p,gs_effect_t*){auto*f=static_cast<Fixture*>(p);if(f->texture)obs_source_draw(f->texture,0,0,f->w,f->h,false);}
static Frame capture(obs_source_t*source,unsigned w=W,unsigned h=H){
 Frame out;obs_enter_graphics();
 auto*target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto*stage=gs_stagesurface_create(w,h,GS_RGBA);
 if(target&&stage&&gs_texrender_begin(target,w,h)){
 gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,w,0,h,-100,100);
 struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);obs_source_video_render(source);
 gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
 if(auto*tex=gs_texrender_get_texture(target)){
 gs_stage_texture(stage,tex);uint8_t*p=nullptr;uint32_t pitch=0;
 if(gs_stagesurface_map(stage,&p,&pitch)){out.resize(w*h*4);for(unsigned y=0;y<h;y++)std::memcpy(out.data()+y*w*4,p+y*pitch,w*4);gs_stagesurface_unmap(stage);}}}
 if(stage)gs_stagesurface_destroy(stage);if(target)gs_texrender_destroy(target);obs_leave_graphics();return out;
}

#include "anime4k-reference-weights.h"
static std::vector<double> features(const Frame& src){
 std::vector<double> prev(src.size()),next(src.size());
 for(size_t i=0;i<src.size();++i)prev[i]=src[i]/255.;
 for(int layer=0;layer<4;++layer){
  const auto& l=anime_upscale[layer];
  for(int y=0;y<int(H);++y)for(int x=0;x<int(W);++x)for(int c=0;c<4;++c){
   double value=l.bias[c];
   for(int j=0;j<l.count;++j){
    const auto&t=l.terms[j];size_t i=(std::clamp(y+t.y,0,int(H)-1)*W+std::clamp(x+t.x,0,int(W)-1))*4;
    for(int k=0;k<4;++k){double z=prev[i+k];if(layer)z=std::max(t.sign?-z:z,0.);value+=t.weights[k*4+c]*z;}
   }
   next[(y*W+x)*4+c]=value;
  }prev.swap(next);
 }return prev;
}
static double bilinear(const Frame& src,int x,int y,int c){
 double px=(x+.5)/2.-.5,py=(y+.5)/2.-.5;
 int ix=int(std::floor(px)),iy=int(std::floor(py));
 double fx=px-ix,fy=py-iy,value=0;
 for(int j=0;j<2;j++)for(int k=0;k<2;k++)
  value+=src[(std::clamp(iy+j,0,int(H)-1)*W+std::clamp(ix+k,0,int(W)-1))*4+c]/255.*(k?fx:1-fx)*(j?fy:1-fy);
 return value;
}
static bool compare(const Frame& src,const Frame& out,bool wet){
 if(src.size()!=W*H*4||out.size()!=W*H*16)return false;
 auto f=features(src);int worst=0;double error=0;size_t changed=0;
 for(int y=0;y<int(H*2);y++)for(int x=0;x<int(W*2);x++){
  double residual=f[((y/2)*W+x/2)*4+(y%2)*2+x%2];
  for(int c=0;c<4;c++){
   double base=bilinear(src,x,y,c);
   int expected=int(std::lround(std::clamp(base+(wet&&c<3?residual:0),0.,1.)*255));
   int delta=std::abs(expected-int(out[(y*W*2+x)*4+c]));worst=std::max(worst,delta);error+=delta;
   if(c<3)changed+=int(std::lround(base*255))!=out[(y*W*2+x)*4+c];
  }
 }
 std::cout<<"ANIME4K_X2 "<<(wet?"wet":"dry")<<" mae="<<error/out.size()<<" max="<<worst<<" changed="<<changed<<std::endl;
 return worst<=2&&error/out.size()<.4&&(!wet||changed>0);
}
int main(int argc,char**argv){
 if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=W*2;v.base_height=v.output_height=H*2;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_source_info fixture{};fixture.id="hs_audit_input";fixture.type=OBS_SOURCE_TYPE_INPUT;fixture.output_flags=OBS_SOURCE_VIDEO;
 fixture.get_name=fixtureName;fixture.create=create;fixture.destroy=destroy;fixture.video_render=render;fixture.get_width=width;fixture.get_height=height;fixture.video_get_color_space=fixtureColor;obs_register_source(&fixture);
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*base=obs_source_create("hs_audit_input","Anime4K source",nullptr,nullptr);obs_source_inc_showing(base);
 auto src=capture(base);
 auto*filter=obs_source_create("hypershader_anime4k_x2","Anime4K x2",nullptr,nullptr);
 if(!filter){std::cout<<"ANIME4K_X2 missing=1"<<std::endl;obs_source_dec_showing(base);obs_source_release(base);obs_shutdown();return 5;}
 obs_source_filter_add(base,filter);obs_set_output_source(0,base);
 auto pump=[&](obs_source_t*source){Frame f;for(int i=0;i<10;i++){drainUI();f=capture(source,W*2,H*2);std::this_thread::sleep_for(20ms);}return f;};
 auto setMix=[&](double m){auto*d=obs_source_get_settings(filter);obs_data_set_double(d,"mix",m);obs_source_update(filter,d);obs_data_release(d);};
 auto wet=pump(base);bool dims=obs_source_get_width(base)==W*2&&obs_source_get_height(base)==H*2;
 bool actual=compare(src,wet,true);setMix(0);bool bypass=compare(src,pump(base),false);
 auto*d=obs_data_create();obs_data_set_bool(d,"premul_fixture",true);auto*alpha=obs_source_create("hs_audit_input","Anime4K alpha",d,nullptr);obs_data_release(d);
 obs_source_inc_showing(alpha);obs_source_filter_remove(base,filter);obs_source_filter_add(alpha,filter);obs_set_output_source(0,alpha);
 auto dry=pump(alpha);setMix(1);auto translucent=pump(alpha);bool preserve=dry==translucent&&!dry.empty();
 obs_source_filter_remove(alpha,filter);obs_set_output_source(0,nullptr);obs_source_dec_showing(alpha);obs_source_release(alpha);
 auto boundary=[&](unsigned w,unsigned h,bool allowed,const char* reason,bool hdr){
  auto*settings=obs_data_create();obs_data_set_int(settings,"fixture_width",w);obs_data_set_int(settings,"fixture_height",h);
  obs_data_set_bool(settings,"fixture_hdr",hdr);
  auto*source=obs_source_create("hs_audit_input","Anime4K boundary",settings,nullptr);obs_data_release(settings);
  obs_source_inc_showing(source);obs_source_filter_add(source,filter);
  auto got_w=obs_source_get_width(source),got_h=obs_source_get_height(source);
  bool ok=got_w==w*(allowed?2u:1u)&&got_h==h*(allowed?2u:1u);
  auto*properties=obs_source_properties(filter);auto*info=properties?obs_properties_get(properties,"info"):nullptr;
  std::string label=info?obs_property_description(info):"";
  bool explained=label.find(reason)!=std::string::npos&&label.find(std::to_string(w)+"x"+std::to_string(h))!=std::string::npos;
  if(properties)obs_properties_destroy(properties);
  std::cout<<"ANIME4K_X2 boundary="<<w<<"x"<<h<<" got="<<got_w<<"x"<<got_h<<" expected="<<(allowed?"2x":"bypass")<<" explained="<<explained<<" ok="<<ok<<std::endl;
  obs_source_filter_remove(source,filter);obs_source_dec_showing(source);obs_source_release(source);return ok&&explained;
 };
 bool limits=boundary(1920,1080,true,"Ready",false)&&boundary(1080,1920,true,"Ready",false)&&
             boundary(1440,1440,true,"Ready",false)&&boundary(1920,1081,false,"exceeds",false)&&
             boundary(1921,1000,false,"exceeds",false)&&boundary(640,360,false,"SDR sRGB",true);
 std::cout<<"ANIME4K_X2 limits="<<limits<<" portrait=1080x1920 square=1440x1440"<<std::endl;
 obs_source_dec_showing(base);obs_source_release(base);obs_source_release(filter);
 drainUI();obs_wait_for_destroy_queue();obs_shutdown();
 std::cout<<"ANIME4K_X2 dims="<<dims<<" reference="<<actual<<" bypass="<<bypass<<" alpha="<<preserve<<" limits="<<limits<<" PASS="<<(dims&&actual&&bypass&&preserve&&limits)<<std::endl;
 return dims&&actual&&bypass&&preserve&&limits?0:1;
}
