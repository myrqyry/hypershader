// Opt-in real Sight depth model and DIS motion producer, actual OBS filters.
// Model and runtime are supplied locally by the caller, never downloaded.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <chrono>
#include <thread>
#include <vector>
#include <mutex>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include "interop/sight_depth_v1.h"
#include "interop/sight_flow_v1.h"
using namespace std::chrono_literals;
constexpr unsigned W=320,H=192;
using Frame=std::vector<uint8_t>;
static std::mutex ui_mutex;
static std::vector<std::pair<obs_task_t,void*>> tasks;
static void queue_ui(obs_task_t fn,void* arg,bool wait){
 if(wait)std::abort();
 std::lock_guard<std::mutex> l(ui_mutex);tasks.emplace_back(fn,arg);
}
static void drain_ui(){
 std::vector<std::pair<obs_task_t,void*>> local;
 {std::lock_guard<std::mutex> l(ui_mutex);local.swap(tasks);}
 for(auto&t:local)t.first(t.second);
}
static gs_texture_t* texture=nullptr;
static Frame pattern(int shift){
 Frame f(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  unsigned q=(x+W-unsigned(shift)%W)%W;auto i=4*(y*W+x);
  bool stripe=q>55&&q<170&&y>25&&y<158;
  int noise=int(((q*73856093u)^(y*19349663u))%49)-24;
  f[i]=std::clamp((stripe?205:int(25+q*130/W))+noise,0,255);
  f[i+1]=std::clamp((stripe?100:int(40+y*140/H))+noise,0,255);
  f[i+2]=std::clamp((stripe?45:int(80+q*70/W))+noise,0,255);f[i+3]=255;
 }
 return f;
}
static const char* name(void*){return "Tessera controlled video";}
static unsigned width(void*){return W;}
static unsigned height(void*){return H;}
static void* create(obs_data_t*,obs_source_t*){
 auto f=pattern(0);const uint8_t*p=f.data();obs_enter_graphics();
 texture=gs_texture_create(W,H,GS_RGBA,1,&p,GS_DYNAMIC);obs_leave_graphics();
 return new int(1);
}
static void destroy(void*p){obs_enter_graphics();gs_texture_destroy(texture);texture=nullptr;obs_leave_graphics();delete static_cast<int*>(p);}
static void render(void*,gs_effect_t*){if(texture)obs_source_draw(texture,0,0,W,H,false);}
static Frame capture(obs_source_t* s){
 drain_ui();Frame out;obs_enter_graphics();
 auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(t&&stage&&gs_texrender_begin(t,W,H)){
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
  gs_stage_texture(stage,gs_texrender_get_texture(t));uint8_t*p=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&p,&pitch)){
   if(pitch>=W*4){out.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(out.data()+y*W*4,p+y*pitch,W*4);}
   gs_stagesurface_unmap(stage);
  }
 }
 if(stage)gs_stagesurface_destroy(stage);if(t)gs_texrender_destroy(t);obs_leave_graphics();return out;
}
static size_t delta(const Frame&a,const Frame&b){
 if(a.size()!=W*H*4||b.size()!=a.size())return 0;
 size_t count=0;for(size_t i=0;i<a.size();i+=4)for(int c=0;c<3;c++)count+=std::abs(int(a[i+c])-int(b[i+c]))>5;return count;
}
static bool equal(const Frame&a,const Frame&b){return a.size()==W*H*4&&a==b;}
static bool depth_ready(obs_source_t*s){
 sight_depth_v1 snap{};snap.abi_version=SIGHT_DEPTH_ABI_V1;snap.struct_size=sizeof(snap);
 calldata_t a{};calldata_set_int(&a,"max_age_ms",1500);calldata_set_int(&a,"known_sequence",0);calldata_set_ptr(&a,"snapshot",&snap);
 bool ok=proc_handler_call(obs_source_get_proc_handler(s),"sight_depth_read_v1",&a)&&calldata_bool(&a,"available")&&snap.sequence&&snap.width&&snap.height;
 calldata_free(&a);return ok;
}
static bool flow_ready(obs_source_t*s){
 sight_flow_v1 snap{};snap.abi_version=SIGHT_FLOW_ABI_V1;snap.struct_size=sizeof(snap);
 calldata_t a{};calldata_set_int(&a,"max_age_ms",500);calldata_set_ptr(&a,"snapshot",&snap);
 bool ok=proc_handler_call(obs_source_get_proc_handler(s),"sight_flow_read_v1",&a)&&calldata_bool(&a,"available")&&snap.sequence&&snap.coverage>=.2f;
 calldata_free(&a);return ok;
}
int main(int argc,char**argv){
 if(argc!=6||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_source_info fi{};fi.id="tessera_live_fixture";fi.type=OBS_SOURCE_TYPE_INPUT;fi.output_flags=OBS_SOURCE_VIDEO;
 fi.get_name=name;fi.create=create;fi.destroy=destroy;fi.get_width=width;fi.get_height=height;fi.video_render=render;obs_register_source(&fi);
 obs_module_t*sight=nullptr,*hyper=nullptr;
 if(obs_open_module(&sight,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(sight)||obs_open_module(&hyper,argv[3],argv[4])!=MODULE_SUCCESS||!obs_init_module(hyper))return 4;
 auto*src=obs_source_create("tessera_live_fixture","Tessera source",nullptr,nullptr);if(!src)return 5;
 obs_source_inc_showing(src);obs_set_output_source(0,src);
 auto bare=capture(src);
 auto*cfg=obs_data_create();obs_data_set_string(cfg,"model_path",argv[5]);obs_data_set_int(cfg,"view_mode",2);
 obs_data_set_int(cfg,"inference_edge",252);obs_data_set_int(cfg,"inference_cadence",4);
 auto*depth=obs_source_create("lll.sight.depth_filter","Tessera depth",cfg,nullptr);obs_data_release(cfg);if(!depth)return 6;
 obs_source_filter_add(src,depth);
 Frame current;auto wait=[&](auto pred,int attempts=120){
  for(int j=0;j<attempts;j++){std::this_thread::sleep_for(40ms);current=capture(src);if(pred())return true;}return false;
 };
 bool ready=wait([&]{return depth_ready(depth)&&equal(current,bare);},250);
 printf("TESSERA_LIVE producer_depth=%d bare=%zu\n",ready,bare.size());fflush(stdout);
 bool all=ready;
 auto create_effect=[&](const char* n){
  auto*c=obs_data_create();obs_data_set_int(c,"preset",-1);obs_data_set_int(c,"preset_schema",2);
  auto path=std::string("shaders/root/tessera/filter.tessera_")+n+".effect";
  obs_data_set_string(c,"shader_file",path.c_str());obs_data_set_bool(c,"sight_use_tracking",true);
  obs_data_set_double(c,"param_effect_mix",1);obs_data_set_double(c,"param_amount",.65);
  obs_data_set_double(c,"param_cell_size",16);obs_data_set_double(c,"param_depth_pivot",.1);
  auto*f=obs_source_create("hypershader_filter",n,c,nullptr);obs_data_release(c);
  if(f)obs_source_filter_add(src,f);return f;
 };
 auto remove_effect=[&](obs_source_t*f){
  if(f){obs_source_filter_remove(src,f);obs_source_release(f);drain_ui();obs_wait_for_destroy_queue();}
 };
 auto optout=[](obs_source_t*f){auto*c=obs_source_get_settings(f);obs_data_set_bool(c,"sight_use_tracking",false);obs_source_update(f,c);obs_data_release(c);};
 for(auto*n:{"depth_dolly","parallax_orbit","chromatic_geometry","depth_fracture","depth_stipple","spatial_dissolve","spatial_puppet"}){
  auto*f=create_effect(n);if(!f){all=false;continue;}
  bool puppet=std::string(n)=="spatial_puppet";
  bool live=wait([&]{return depth_ready(depth)&&(puppet?equal(current,bare):delta(current,bare)>50);},90);
  optout(f);bool dry=wait([&]{return equal(current,bare);},60);
  printf("TESSERA_LIVE %s model_depth=%d dry=%d%s\n",n,live,dry,puppet?" matte_absent":"");fflush(stdout);all&=live&&dry;remove_effect(f);
 }
 cfg=obs_data_create();obs_data_set_int(cfg,"flow_view",0);obs_data_set_int(cfg,"flow_interval",100);obs_data_set_int(cfg,"flow_edge",320);
 auto*flow=obs_source_create("lll.sight.spatial_motion_filter","Tessera motion",cfg,nullptr);obs_data_release(cfg);
 if(flow){
  obs_source_filter_add(src,flow);
  int shift=0;
  auto advance=[&](){shift=(shift+5)%W;auto f=pattern(shift);obs_enter_graphics();gs_texture_set_image(texture,f.data(),W*4,false);obs_leave_graphics();return f;};
  for(auto*n:{"tracking_ink","surface_memory","geometry_trails"}){
   auto*f=create_effect(n);if(!f){all=false;continue;}
   unsigned observed=0,active=0;
   for(int j=0;j<22&&active<3;j++){
    auto expected=advance();
    for(int k=0;k<4;k++){
     std::this_thread::sleep_for(40ms);current=capture(src);
     if(depth_ready(depth)&&flow_ready(flow)){observed++;if(delta(current,expected)>50)active++;}
    }
   }
   auto expected=pattern(shift);optout(f);bool dry=wait([&]{return equal(current,expected);},60);
   printf("TESSERA_LIVE %s observations=%u active=%u dry=%d\n",n,observed,active,dry);fflush(stdout);
   all&=observed>0&&active>0&&dry;remove_effect(f);
  }
  obs_source_filter_remove(src,flow);obs_source_release(flow);
 }else all=false;
 obs_source_filter_remove(src,depth);obs_source_release(depth);obs_set_output_source(0,nullptr);obs_source_dec_showing(src);obs_source_release(src);drain_ui();obs_wait_for_destroy_queue();obs_shutdown();
 printf("TESSERA_LIVE_TOTAL PASS=%d\n",all);return all?0:1;
}
