#include <array>
#include <atomic>
#include <cmath>
#include "interop/sight_snapshot_v1.h"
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
constexpr uint32_t W=512,H=512;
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
 if(argc!=11||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi={};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=W;vi.base_height=H;vi.output_width=W;vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 if(!load(argv[1],argv[2])||!load(argv[3],argv[4])||!load(argv[5],argv[6]))return 4;
 auto*d=obs_data_create();obs_data_set_string(d,"file",argv[9]);
 auto* source=obs_source_create("image_source","Gesture fixture",d,nullptr);obs_data_release(d);
 d=obs_data_create();obs_data_set_string(d,"tracking_mode","hand");
 obs_data_set_string(d,"hand_model_path",argv[7]);obs_data_set_string(d,"hand_mediapipe_runtime",argv[8]);
 obs_data_set_string(d,"hand_signal_channel","gesture/real");obs_data_set_bool(d,"hand_draw_overlay",false);
 obs_data_set_int(d,"hand_inference_cadence",1);
 auto* producer=obs_source_create("lll.sight.unified_tracking_filter","Hand inference",d,nullptr);obs_data_release(d);
 d=obs_data_create();obs_data_set_string(d,"shader_file","shaders/tests/gesture.effect");
 obs_data_set_bool(d,"sight_use_tracking",true);obs_data_set_string(d,"sight_tracking_channel","gesture/real");
 auto* filter=obs_source_create("hypershader_filter","Gesture shader",d,nullptr);obs_data_release(d);
 if(!source||!producer||!filter)return 5;
 obs_source_filter_add(source,producer);obs_source_filter_add(source,filter);obs_source_inc_showing(source);obs_set_output_source(0,source);
 auto update=[&](const char* path){auto*s=obs_source_get_settings(source);obs_data_set_string(s,"file",path);obs_source_update(source,s);obs_data_release(s);};
 auto pump=[&](){std::this_thread::sleep_for(33ms);return render(source);};
 bool baseline=false;
 for(int i=0;i<100;i++){auto f=pump();if(f.valid&&f.available>250&&f.red==0){baseline=true;break;}}
 update(argv[10]);
 bool active=false,entered=false;
 for(int i=0;i<150;i++){auto f=pump();active|=f.valid&&(f.red&16);entered|=f.valid&&(f.green&16);if(active&&entered)break;}
 bool held=true;
 for(int i=0;i<20;i++){auto f=pump();if(i>10)held&=f.valid&&(f.red&16)&&!(f.green&16);}
 update(argv[9]);
 bool released=false,neutral=false;
 for(int i=0;i<150;i++){auto f=pump();released|=f.valid&&(f.blue&16);neutral|=f.valid&&f.available>250&&f.red==0;if(released&&neutral)break;}
 obs_source_filter_remove(source,producer);obs_source_release(producer);
 bool absent=false;
 for(int i=0;i<50;i++){auto f=pump();if(f.valid&&f.available<=2&&f.red==0&&f.green==0&&f.blue==0){absent=true;break;}}
 bool ok=baseline&&active&&entered&&held&&released&&neutral&&absent;
 printf("GESTURE_REAL baseline=%d active=%d entered=%d held=%d released=%d neutral=%d absent=%d PASS=%d\n",baseline,active,entered,held,released,neutral,absent,ok);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
