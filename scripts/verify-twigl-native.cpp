// Isolated real hypershader source pixel test. No scene or installation changes.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include <filesystem>
#include <thread>
#include <chrono>
#include <vector>
#include <string>
#include <cstring>
#include <cstdio>
#include <cmath>
using namespace std::chrono_literals;
namespace fs=std::filesystem;
constexpr unsigned W=80,H=64;
using Frame=std::vector<uint8_t>;
static Frame capture(obs_source_t* source){
 Frame out;obs_enter_graphics();
 auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(rt&&stage&&gs_texrender_begin(rt,W,H)){
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  obs_source_video_render(source);gs_matrix_pop();gs_projection_pop();gs_texrender_end(rt);
  gs_stage_texture(stage,gs_texrender_get_texture(rt));uint8_t*data=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&data,&pitch)){out.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(out.data()+y*W*4,data+y*pitch,W*4);gs_stagesurface_unmap(stage);}
 }
 if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);obs_leave_graphics();return out;
}
static unsigned at(const Frame&f,unsigned x,unsigned y,unsigned c){return f[(y*W+x)*4+c];}
static bool approx(unsigned x,unsigned expected,unsigned tolerance=4){return std::abs(int(x)-int(expected))<=int(tolerance);}
int main(int argc,char**argv){
 if(argc!=5||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t*module=nullptr;if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 4;
 char*dir=obs_module_get_config_path(module,"builder-applied");if(!dir)return 5;
 fs::path managed(dir);bfree(dir);fs::create_directories(managed);
 bool all=true;
 for(int mode=0;mode<2;mode++){
  const std::string id=mode?"00000002-0000-0000-0000-000000000002.effect":"00000001-0000-0000-0000-000000000001.effect";
  fs::copy_file(argv[3+mode],managed/id);
  const std::string path="managed/builder-applied/"+id;
  auto*settings=obs_data_create();obs_data_set_int(settings,"source_width",W);obs_data_set_int(settings,"source_height",H);
  obs_data_set_int(settings,"preset",-1);obs_data_set_int(settings,"preset_schema",2);
  auto*source=obs_source_create("hypershader_source","Twigl native render",settings,nullptr);obs_data_release(settings);if(!source)return 6;
  obs_source_inc_showing(source);obs_set_output_source(0,source);
  auto*priv=obs_source_get_private_settings(source);obs_data_set_string(priv,"hypershader_builder_compile_path",path.c_str());
  obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
  settings=obs_source_get_settings(source);obs_data_set_string(settings,"shader_file",path.c_str());obs_source_update(source,settings);obs_data_release(settings);
  std::string state,detail;Frame frame;int first=-1,last=-1;
  for(int i=0;i<65;i++){
   frame=capture(source);priv=obs_source_get_private_settings(source);
   state=obs_data_get_string(priv,"hypershader_builder_compile_state");detail=obs_data_get_string(priv,"hypershader_builder_compile_error");obs_data_release(priv);
   if(state=="failed")break;
   if(state=="succeeded"&&frame.size()==W*H*4){
    const int red=at(frame,W/2,H/2,0);
    if(mode&&red>0){if(first<0)first=red;last=red;if(last>=90&&last>first+25)break;}
    if(!mode&&i>=10)break;
   }
   std::this_thread::sleep_for(40ms);
  }
  bool pass=state=="succeeded"&&frame.size()==W*H*4;
  if(pass&&!mode){
   const unsigned x=16,y=12;
   pass=approx(at(frame,x,y,0),unsigned(std::lround((x+.5)*255/W)))&&
        approx(at(frame,x,y,1),unsigned(std::lround((1-(y+.5)/H)*255)))&&approx(at(frame,x,y,2),64)&&at(frame,x,y,3)==255;
   printf("TWIGL_NATIVE_ORIENTATION pixel=%u,%u,%u,%u PASS=%d\n",at(frame,x,y,0),at(frame,x,y,1),at(frame,x,y,2),at(frame,x,y,3),pass);
  }else if(mode){
   pass=pass&&first>=0&&last>=90&&last>first+25;
   printf("TWIGL_NATIVE_FEEDBACK first=%d last=%d PASS=%d\n",first,last,pass);
  }
  if(!pass)fprintf(stderr,"compile=%s %s\n",state.c_str(),detail.c_str());
  all&=pass;obs_set_output_source(0,nullptr);obs_source_dec_showing(source);obs_source_release(source);
 }
 obs_shutdown();return all?0:1;
}
