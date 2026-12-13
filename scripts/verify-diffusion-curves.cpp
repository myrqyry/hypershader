#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <vector>
#include <mutex>
#include <thread>
#include <chrono>
#include <string>
#include <fstream>
#include <iostream>
#include <cstring>
#include <algorithm>
using namespace std::chrono_literals;
using Frame=std::vector<uint8_t>;
static std::mutex guard;
static std::vector<std::pair<obs_task_t,void*>> tasks;
static void queue(obs_task_t f,void*p,bool wait){if(wait)std::abort();std::lock_guard lock(guard);tasks.emplace_back(f,p);}
static void drain(){std::vector<std::pair<obs_task_t,void*>> t;{std::lock_guard lock(guard);t.swap(tasks);}for(auto&v:t)v.first(v.second);}
constexpr unsigned W=160,H=96;
static Frame capture(obs_source_t* src){
 Frame f;obs_enter_graphics();
 auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(rt&&stage&&gs_texrender_begin(rt,W,H)){
  vec4 zero{};gs_clear(GS_CLEAR_COLOR,&zero,0,0);gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  obs_source_video_render(src);gs_matrix_pop();gs_projection_pop();gs_texrender_end(rt);
  gs_stage_texture(stage,gs_texrender_get_texture(rt));uint8_t*p=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&p,&pitch)){f.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(f.data()+y*W*4,p+y*pitch,W*4);gs_stagesurface_unmap(stage);}
 }
 if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);obs_leave_graphics();return f;
}
int main(int argc,char**argv){
 if(argc!=4||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queue);
 obs_audio_info a{};a.samples_per_sec=48000;a.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&a))return 3;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
 auto*src=obs_source_create("hypershader_source","Imported editable curves",cfg,nullptr);obs_data_release(cfg);if(!src)return 5;
 obs_source_inc_showing(src);obs_set_output_source(0,src);bool ok=true;
 for(std::string name:{"traced","edited","curved","fitted","maximum"}){
  auto path=std::string("shaders/curve-import-test/")+name+".effect";
  auto*priv=obs_source_get_private_settings(src);obs_data_set_string(priv,"hypershader_builder_compile_path",path.c_str());obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
  cfg=obs_source_get_settings(src);obs_data_set_string(cfg,"shader_file",path.c_str());obs_source_update(src,cfg);obs_data_release(cfg);
  Frame f;std::string state;
  for(int i=0;i<200;i++){drain();f=capture(src);std::this_thread::sleep_for(20ms);priv=obs_source_get_private_settings(src);state=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);if(state=="failed"||(state=="succeeded"&&i>=8))break;}
  std::ifstream file(std::string(argv[3])+"/"+name+".rgba",std::ios::binary);
  Frame ref((std::istreambuf_iterator<char>(file)),{});
  unsigned worst=0;size_t bad=0;bool pass=state=="succeeded"&&f.size()==W*H*4&&f.size()==ref.size();
  for(size_t i=0;pass&&i<f.size();i++){unsigned e=std::abs(int(f[i])-int(ref[i]));worst=std::max(worst,e);bad+=e>2;if(i%4==3&&f[i]!=255)pass=false;}
  pass&=bad==0;
  std::cout<<"CURVE_IMPORT "<<name<<" state="<<state<<" max_error="<<worst<<" bad="<<bad<<" PASS="<<pass<<std::endl;ok&=pass;
 }
 obs_set_output_source(0,nullptr);obs_source_dec_showing(src);obs_source_remove(src);obs_source_release(src);drain();obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
