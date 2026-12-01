#include <array>
#include <atomic>
#include <cmath>
#include "interop/sight_flow_v1.h"
#include <dlfcn.h>
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/platform.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <chrono>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <set>
constexpr uint32_t W=320,H=180;
using namespace std::chrono_literals;
struct Stats {int red=-1,green=-1,blue=-1,available=-1;bool valid=false;};
Stats render(obs_source_t* source) {
    Stats st;
    obs_enter_graphics();
    gs_set_cull_mode(GS_NEITHER);
    auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
    auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
    if(target&&stage&&gs_texrender_begin(target,W,H)) {
        gs_projection_push();gs_matrix_push();gs_matrix_identity();
        gs_ortho(0,float(W),0,float(H),-100,100);
        obs_source_video_render(source);
        gs_matrix_pop();gs_projection_pop();
        gs_texrender_end(target);
        auto* tex=gs_texrender_get_texture(target);
        if(tex) {
            gs_stage_texture(stage,tex);
            uint8_t* pixels=nullptr;uint32_t pitch=0;
            if(gs_stagesurface_map(stage,&pixels,&pitch)) {
                uint8_t* sample=pixels+(H/2)*pitch+(W/2)*4;
                st.red=int(sample[0]);st.green=int(sample[1]);st.blue=int(sample[2]);
                st.available=int(pixels[(H/2)*pitch+(W/8)*4]);
                st.valid=true;
                gs_stagesurface_unmap(stage);
            }
        }
    }
    if(stage)gs_stagesurface_destroy(stage);
    if(target)gs_texrender_destroy(target);
    obs_leave_graphics();
    return st;
}






static bool load(const char* lib,const char* data){
 obs_module_t* mod=nullptr;return obs_open_module(&mod,lib,data)==MODULE_SUCCESS&&obs_init_module(mod);
}

int main(int argc,char**argv){
 if(argc!=9||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi={};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=W;vi.base_height=H;vi.output_width=W;vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 if(!load(argv[1],argv[2])||!load(argv[3],argv[4])||!load(argv[5],argv[6]))return 4;
 auto*d=obs_data_create();obs_data_set_string(d,"file",argv[7]);
 auto*source=obs_source_create("image_source","Motion fixture",d,nullptr);obs_data_release(d);
 d=obs_data_create();obs_data_set_int(d,"flow_view",0);
 auto*producer=obs_source_create("lll.sight.spatial_motion_filter","Real optical flow",d,nullptr);obs_data_release(d);
 d=obs_data_create();obs_data_set_string(d,"shader_file","shaders/tests/surface.effect");obs_data_set_bool(d,"sight_use_tracking",true);
 auto*filter=obs_source_create("hypershader_filter","Surface GPU fixture",d,nullptr);obs_data_release(d);
 if(!source||!producer||!filter)return 5;
 obs_source_filter_add(source,producer);obs_source_filter_add(source,filter);obs_source_inc_showing(source);obs_set_output_source(0,source);
 auto sample=[&](){std::this_thread::sleep_for(35ms);return render(source);};
 bool seeded=false;
 for(int i=0;i<120;i++){
  auto f=sample();if(f.valid&&f.available>250&&f.blue>64&&std::abs(f.red-128)<=3&&std::abs(f.green-128)<=3){seeded=true;break;}
 }
 auto*cfg=obs_source_get_settings(source);obs_data_set_string(cfg,"file",argv[8]);obs_source_update(source,cfg);obs_data_release(cfg);
 bool moved=false;int r=-1,g=-1,b=-1;
 for(int i=0;i<120;i++){
  auto f=sample();
  if(f.valid&&f.available>250&&f.blue>64&&f.red<124&&f.green>132){moved=true;r=f.red;g=f.green;b=f.blue;break;}
 }
 bool retained=false;
 for(int i=0;i<12;i++){
  auto f=sample();
  if(i>=4&&f.valid&&f.available>250&&f.blue>64&&f.red<124&&f.green>132)retained=true;
 }
 obs_source_filter_remove(source,producer);obs_source_release(producer);
 bool absent=false;for(int i=0;i<30;i++){auto f=sample();if(f.valid&&f.available<=2&&std::abs(f.red-128)<=2&&f.blue<=2){absent=true;break;}}
 bool ok=seeded&&moved&&retained&&absent;
 printf("SURFACE_REAL seed=%d moved=%d rgb=%d,%d,%d retained=%d removed=%d PASS=%d\n",seeded,moved,r,g,b,retained,absent,ok);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
