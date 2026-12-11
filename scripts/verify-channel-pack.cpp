// Audit every shipped effect through the real loader and its advertised OBS lane.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <filesystem>
#include <iostream>
#include <vector>
#include <algorithm>
#include <chrono>
#include <thread>
#include <mutex>
#include <cstring>
#include "shader/shader_display_name.h"
namespace fs=std::filesystem;
using namespace std::chrono_literals;
constexpr unsigned W=160,H=96;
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
struct Fixture{gs_texture_t* texture=nullptr;};
static const char* fixtureName(void*){return "Audit video";}
static unsigned width(void*){return W;}static unsigned height(void*){return H;}
static void* create(obs_data_t*settings,obs_source_t*){
 auto*f=new Fixture;
 Frame frame(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
 auto i=(y*W+x)*4;frame[i]=uint8_t(x*255/(W-1));frame[i+1]=uint8_t(y*255/(H-1));frame[i+2]=((x/13+y/11)%2)*200+20;frame[i+3]=255;}
 if(obs_data_get_bool(settings,"alpha_fixture")){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){auto i=(y*W+x)*4;frame[i]=frame[i+1]=frame[i+2]=0;frame[i+3]=x<W/3?0:x<2*W/3?128:255;}
 }
 const uint8_t*p=frame.data();obs_enter_graphics();f->texture=gs_texture_create(W,H,GS_RGBA,1,&p,0);obs_leave_graphics();return f;
}
static void destroy(void*p){auto*f=static_cast<Fixture*>(p);obs_enter_graphics();gs_texture_destroy(f->texture);obs_leave_graphics();delete f;}
static void render(void*p,gs_effect_t*){obs_source_draw(static_cast<Fixture*>(p)->texture,0,0,W,H,false);}
static Frame capture(obs_source_t*source){
 Frame out;obs_enter_graphics();
 auto*target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(target&&stage&&gs_texrender_begin(target,W,H)){
 gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
 struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);obs_source_video_render(source);
 gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
 if(auto*tex=gs_texrender_get_texture(target)){
 gs_stage_texture(stage,tex);uint8_t*p=nullptr;uint32_t pitch=0;
 if(gs_stagesurface_map(stage,&p,&pitch)){out.resize(W*H*4);for(unsigned y=0;y<H;y++)std::memcpy(out.data()+y*W*4,p+y*pitch,W*4);gs_stagesurface_unmap(stage);}}}
 if(stage)gs_stagesurface_destroy(stage);if(target)gs_texrender_destroy(target);obs_leave_graphics();return out;
}

static bool near(int a,int b){return abs(a-b)<=3;}
int main(int argc,char**argv){
 if(argc!=5||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_source_info fixture{};fixture.id="hs_pack_input";fixture.type=OBS_SOURCE_TYPE_INPUT;fixture.output_flags=OBS_SOURCE_VIDEO;
 fixture.get_name=fixtureName;fixture.create=create;fixture.destroy=destroy;fixture.get_width=width;fixture.get_height=height;fixture.video_render=render;
 obs_register_source(&fixture);
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*live=obs_source_create("hs_pack_input","Pack live input",nullptr,nullptr);
 obs_source_inc_showing(live);
 auto*cfg=obs_data_create();
 obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
 obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);
 auto*src=obs_source_create("hypershader_source","Pack test",cfg,nullptr);obs_data_release(cfg);
 if(!src)return 5;
 obs_source_inc_showing(src);obs_set_output_source(0,src);
 const char*path="shaders/root/source.texture_channel_pack.effect";
 auto*priv=obs_source_get_private_settings(src);
 obs_data_set_string(priv,"hypershader_builder_compile_path",path);
 obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
 cfg=obs_source_get_settings(src);obs_data_set_string(cfg,"shader_file",path);obs_source_update(src,cfg);obs_data_release(cfg);
 auto wait=[&](int count=25){Frame out;for(int i=0;i<count;i++){drainUI();out=capture(src);std::this_thread::sleep_for(25ms);}return out;};
 auto blank=wait(50);
 priv=obs_source_get_private_settings(src);std::string state=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);
 bool defaults=blank.size()==W*H*4;
 for(size_t i=0;defaults&&i<blank.size();i+=4)defaults=blank[i]==0&&blank[i+1]==0&&blank[i+2]==0&&blank[i+3]==255;
 auto*props=obs_source_properties(src);
 const char* labels[]={"Red Channel Source","Green Channel Source","Blue Channel Source","Alpha Channel Source"};
 bool slots=true;for(int i=0;i<4;i++){auto*p=obs_properties_get(props,("channel"+std::to_string(i)+"_group").c_str());slots&=p&&obs_property_visible(p)&&std::string(obs_property_description(p))==labels[i];}
 obs_properties_destroy(props);
 cfg=obs_source_get_settings(src);
 obs_data_set_int(cfg,"channel0_type",1);obs_data_set_string(cfg,"channel0_file",argv[3]);
 obs_data_set_int(cfg,"channel1_type",2);obs_data_set_string(cfg,"channel1_source",obs_source_get_name(live));
 obs_data_set_int(cfg,"channel2_type",1);obs_data_set_string(cfg,"channel2_file",argv[4]);
 obs_data_set_int(cfg,"param_red_pick",2);obs_data_set_int(cfg,"param_green_pick",0);
 obs_data_set_int(cfg,"param_blue_pick",1);obs_data_set_bool(cfg,"param_blue_invert",true);
 obs_source_update(src,cfg);obs_data_release(cfg);
 auto packed=wait(50);
 bool pixels=packed.size()==W*H*4;
 for(unsigned y=8;pixels&&y<H-8;y+=13)for(unsigned x=8;pixels&&x<W-8;x+=13){
   size_t i=(y*W+x)*4;
   pixels&=near(packed[i],80)&&near(packed[i+1],x*255/(W-1))&&near(packed[i+2],255-70)&&packed[i+3]==255;
 }
 cfg=obs_source_get_settings(src);
 obs_data_set_int(cfg,"channel3_type",1);obs_data_set_string(cfg,"channel3_file",argv[3]);
 obs_data_set_int(cfg,"param_alpha_pick",1);obs_data_set_int(cfg,"param_view_mode",4);
 obs_source_update(src,cfg);obs_data_release(cfg);
 auto alpha=wait(40);
 bool alphaOK=alpha.size()==W*H*4;
 for(size_t i=0;alphaOK&&i<alpha.size();i+=4)alphaOK=near(alpha[i],40)&&near(alpha[i+1],40)&&near(alpha[i+2],40)&&alpha[i+3]==255;
 cfg=obs_source_get_settings(src);obs_data_set_int(cfg,"channel3_type",0);
 obs_source_update(src,cfg);obs_data_release(cfg);
 auto restored=wait();
 bool clear=restored.size()==W*H*4&&std::all_of(restored.begin(),restored.end(),[](uint8_t value){return value==255;});
 bool ok=state=="succeeded"&&defaults&&slots&&pixels&&alphaOK&&clear;
 std::cout<<"CHANNEL_PACK compile="<<state<<" defaults="<<defaults<<" slots="<<slots<<" rgb="<<pixels<<" alpha_preview="<<alphaOK<<" disconnected="<<clear<<" PASS="<<ok<<std::endl;
 if(!packed.empty()){size_t i=(H/2*W+W/2)*4;std::cout<<"CHANNEL_PACK midpoint="<<(int)packed[i]<<","<<(int)packed[i+1]<<","<<(int)packed[i+2]<<","<<(int)packed[i+3]<<std::endl;}
 obs_set_output_source(0,nullptr);obs_source_dec_showing(src);obs_source_release(src);obs_source_dec_showing(live);obs_source_release(live);drainUI();obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
