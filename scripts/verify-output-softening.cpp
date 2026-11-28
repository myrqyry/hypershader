// End-to-end hypershader/libobs graphics regression: real module,
// async shader loader, moving pixel fixture, feedback and clean I-frame.
// No mock plugin or fake P-frame results.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/platform.h>
#include <vector>
#include <cstdio>
#include <string>
#include <thread>
#include <chrono>
#include <iostream>
#include <cstring>
using namespace std::chrono_literals;
constexpr unsigned W=240,H=136;
using Frame=std::vector<uint8_t>;
struct TestSource {gs_texture_t* texture=nullptr;};
TestSource* active=nullptr;
Frame make_frame(int x){
 Frame pixels(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned z=0;z<W;z++){
  size_t i=4*(y*W+z);
  bool moving=z>=unsigned(x)&&z<unsigned(x+48)&&y>=33&&y<111;
  pixels[i]=moving?230:uint8_t((z*3+y)%125);
  pixels[i+1]=moving?45:uint8_t((z+y)%93);
  pixels[i+2]=moving?12:uint8_t((y*3+z)%110);
  pixels[i+3]=255;
 }
 return pixels;
}
const char* source_name(void*){return "Temporary moving video fixture";}
uint32_t source_width(void*){return W;}
uint32_t source_height(void*){return H;}
void* source_create(obs_data_t*,obs_source_t*){
 auto* s=new TestSource;
 auto frame=make_frame(10);
 const uint8_t* pixels=frame.data();
 obs_enter_graphics();
 s->texture=gs_texture_create(W,H,GS_RGBA,1,&pixels,GS_DYNAMIC);
 active=s;obs_leave_graphics();return s;
}
void source_destroy(void* data){
 auto* s=(TestSource*)data;
 obs_enter_graphics();
 if(s->texture)gs_texture_destroy(s->texture);
 if(active==s)active=nullptr;
 obs_leave_graphics();delete s;
}
void source_render(void* data,gs_effect_t*){
 auto* s=(TestSource*)data;
 if(s->texture)obs_source_draw(s->texture,0,0,W,H,false);
}
obs_source_info source_info{
 .id="hyper_pframe_test_source",
 .type=OBS_SOURCE_TYPE_INPUT,
 .output_flags=OBS_SOURCE_VIDEO,
 .get_name=source_name,
 .create=source_create,
 .destroy=source_destroy,
 .get_width=source_width,
 .get_height=source_height,
 .video_render=source_render,
};
Frame render(obs_source_t* source) {
 Frame frame;
 obs_enter_graphics();
 auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(target&&stage&&gs_texrender_begin(target,W,H)){
  gs_projection_push();gs_matrix_push();gs_matrix_identity();
  gs_ortho(0,float(W),0,float(H),-100,100);
  obs_source_video_render(source);
  gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
  if(auto* texture=gs_texrender_get_texture(target)){
   gs_stage_texture(stage,texture);
   uint8_t* data=nullptr;uint32_t pitch=0;
   if(gs_stagesurface_map(stage,&data,&pitch)){
    frame.resize(W*H*4);
    for(unsigned y=0;y<H;y++)std::memcpy(frame.data()+y*W*4,data+y*pitch,W*4);
    gs_stagesurface_unmap(stage);
   }
  }
 }
 if(stage)gs_stagesurface_destroy(stage);
 if(target)gs_texrender_destroy(target);
 obs_leave_graphics();
 return frame;
}

int main(int argc,char**argv){
 if(argc!=4||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info info{};info.graphics_module="libobs-opengl";info.fps_num=30;info.fps_den=1;
 info.base_width=W;info.base_height=H;info.output_width=W;info.output_height=H;
 info.output_format=VIDEO_FORMAT_RGBA;info.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&info)!=OBS_VIDEO_SUCCESS)return 3;
 obs_register_source(&source_info);
 obs_module_t* module=nullptr;
 if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 4;
 bool filter=std::string(argv[3])=="filter";
 bool graph=std::string(argv[3])=="graph";
 bool feedback=std::string(argv[3])=="feedback";
 auto*d=obs_data_create();
 obs_data_set_string(d,"shader_file",graph?"shaders/tests/soften_graph.effect":feedback?"shaders/tests/soften_feedback.effect":"shaders/tests/soften.effect");
 obs_data_set_int(d,"source_width",W);obs_data_set_int(d,"source_height",H);
 obs_data_set_double(d,"param_amount",0.);
 obs_data_set_double(d,"compose_change_limit",1.);
 auto*effect=obs_source_create(filter?"hypershader_filter":"hypershader_source","Change limiter",d,nullptr);
 obs_data_release(d);if(!effect)return 5;
 auto*src=effect;
 if(filter){src=obs_source_create("hyper_pframe_test_source","Upstream",nullptr,nullptr);obs_source_filter_add(src,effect);}
 obs_source_inc_showing(src);obs_set_output_source(0,src);
 auto draw=[&](){auto f=render(src);std::this_thread::sleep_for(34ms);return f.empty()?-1:int(f[4*(W*(H/2)+W/2)]);};
 for(int i=0;i<40;i++)draw();
 auto*p=obs_source_properties(effect);
 auto*g=obs_properties_get(p,"global_overrides_group");
 auto*prop=g?obs_properties_get(obs_property_group_content(g),"compose_change_limit"):nullptr;
 bool properties=prop&&obs_property_get_type(prop)==OBS_PROPERTY_FLOAT;
 obs_properties_destroy(p);
 auto set=[&](double level,double limit){
  auto*s=obs_source_get_settings(effect);obs_data_set_double(s,"param_amount",level);
  obs_data_set_double(s,"compose_change_limit",limit);obs_source_update(effect,s);obs_data_release(s);
 };
 auto state=[&](){calldata_t cd;calldata_init(&cd);bool called=proc_handler_call(obs_source_get_proc_handler(effect),"hypershader_output_limit_status",&cd);int value=called?int(calldata_int(&cd,"state")):-1;calldata_free(&cd);return value;};
 int zero=draw();bool active=state()==2;set(1.,1.);
 int early=0,mid=0,peak=0;
 for(int i=0;i<10;i++){int v=draw();if(i<3)early=std::max(early,v);mid=v;peak=std::max(peak,v);}
 for(int i=0;i<40;i++)peak=std::max(peak,draw());
 set(0.,1.);int falling=255;for(int i=0;i<8;i++)falling=std::min(falling,draw());
 bool compare=true;
 if(filter){
  calldata_t cd;calldata_init(&cd);calldata_set_int(&cd,"mode",1);calldata_set_int(&cd,"position",1000);
  compare=proc_handler_call(obs_source_get_proc_handler(effect),"hypershader_compare_wipe",&cd)&&calldata_bool(&cd,"ok");calldata_free(&cd);
  for(int i=0;i<4;i++)draw();
  compare&=state()==3;
  calldata_init(&cd);calldata_set_int(&cd,"mode",0);calldata_set_int(&cd,"position",0);proc_handler_call(obs_source_get_proc_handler(effect),"hypershader_compare_wipe",&cd);calldata_free(&cd);
  for(int i=0;i<4;i++)draw();compare&=state()==2;
 }
 set(0.,0.);int off=-1;for(int i=0;i<8;i++)off=draw();
 set(1.,0.);int raw=-1;for(int i=0;i<8;i++)raw=draw();
 bool ok=active&&compare&&state()==0&&properties&&zero<=2&&early<90&&mid>20&&mid<150&&peak>=250&&falling>100&&falling<250&&off<=2&&raw>=250;
 printf("OUTPUT_SOFTEN %s property=%d active=%d compare=%d zero=%d early=%d mid=%d peak=%d falling=%d disabled=%d raw=%d PASS=%d\n",argv[3],properties,active,compare,zero,early,mid,peak,falling,off,raw,ok);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(src);
 if(filter){obs_source_filter_remove(src,effect);obs_source_remove(effect);obs_source_release(effect);}
 obs_source_remove(src);obs_source_release(src);obs_wait_for_destroy_queue();obs_shutdown();
 return ok?0:1;
}
