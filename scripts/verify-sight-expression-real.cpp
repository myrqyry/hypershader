#include <array>
#include <atomic>
#include <cmath>
#include "interop/sight_snapshot_v1.h"
#include "interop/sight_expression_v1.h"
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
 if(argc!=10||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi={};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=W;vi.base_height=H;vi.output_width=W;vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 if(!load(argv[1],argv[2])||!load(argv[3],argv[4])||!load(argv[5],argv[6]))return 4;
 auto*d=obs_data_create();obs_data_set_string(d,"file",argv[9]);
 auto*source=obs_source_create("image_source","Face fixture",d,nullptr);obs_data_release(d);
 d=obs_data_create();obs_data_set_string(d,"tracking_mode","face");
 obs_data_set_string(d,"face_model_path",argv[7]);obs_data_set_string(d,"face_mediapipe_runtime",argv[8]);
 obs_data_set_string(d,"face_signal_channel","expression/real");obs_data_set_bool(d,"face_draw_overlay",false);obs_data_set_int(d,"face_inference_cadence",1);
 auto*producer=obs_source_create("lll.sight.unified_tracking_filter","Face inference",d,nullptr);obs_data_release(d);
 d=obs_data_create();const char*path="shaders/tests/expression.effect";
 obs_data_set_string(d,"shader_file",path);obs_data_set_double(d,"param_amount",.1);
 obs_data_set_bool(d,"sight_use_tracking",true);obs_data_set_string(d,"sight_tracking_channel","expression/real");
 obs_data_set_string(d,"perf_mod_shader",path);obs_data_set_string(d,"perf_mod_param","param_amount");
 obs_data_set_int(d,"perf_mod_source",HS_DRIVER_EXPRESSION);obs_data_set_double(d,"perf_mod_depth",.5);
 auto*filter=obs_source_create("hypershader_filter","Expression shader",d,nullptr);obs_data_release(d);
 auto*reader=obs_source_create_private("lll.sight.tracking_receiver_filter","Expression reference",nullptr);
 if(!source||!producer||!filter||!reader)return 5;
 obs_source_filter_add(source,producer);obs_source_filter_add(source,filter);obs_source_inc_showing(source);obs_set_output_source(0,source);
 auto read=[&](){sight_snapshot_v1 s{};s.abi_version=SIGHT_SNAPSHOT_ABI_V1;s.struct_size=sizeof(s);
  sight_expression_v1 e{};e.abi_version=SIGHT_EXPRESSION_ABI_V1;e.struct_size=sizeof(e);
  calldata_t cd;calldata_init(&cd);calldata_set_string(&cd,"channel","expression/real");calldata_set_int(&cd,"max_age_ms",750);
  calldata_set_ptr(&cd,"snapshot",&s);calldata_set_ptr(&cd,"expression",&e);
  bool ok=proc_handler_call(obs_source_get_proc_handler(reader),"sight_tracking_read_named_v1",&cd)&&calldata_bool(&cd,"available");
  calldata_free(&cd);if(!ok||e.sequence!=s.sequence||s.point_count<468)e.valid_mask=0;return e;};
 sight_expression_v1 e{};
 for(int i=0;i<180;i++){render(source);std::this_thread::sleep_for(33ms);e=read();if(e.valid_mask)break;}
 unsigned best=1,count=0;for(unsigned i=0;i<HS_EXPR_COUNT;i++)if(e.valid_mask&(UINT64_C(1)<<i)){count++;if(i&&e.values[i]>e.values[best])best=i;}
 auto*c=obs_source_get_settings(filter);obs_data_set_int(c,"perf_mod_number",best);obs_source_update(filter,c);obs_data_release(c);
 bool matched=false;float value=0;int pixel=-1;
 for(int i=0;i<80;i++){auto f=render(source);std::this_thread::sleep_for(35ms);e=read();value=e.values[best];pixel=f.red;
  if(i>8&&f.valid&&(e.valid_mask&(UINT64_C(1)<<best))&&value>.05&&std::abs(pixel-int(std::lround((.1+.5*value)*255)))<=5){matched=true;break;}}
 obs_source_filter_remove(source,producer);obs_source_release(producer);
 bool absent=false;for(int i=0;i<60;i++){std::this_thread::sleep_for(35ms);auto f=render(source);if(f.valid&&std::abs(f.red-26)<=2&&!read().valid_mask){absent=true;break;}}
 bool ok=count>=50&&matched&&absent;
 printf("EXPRESSION_REAL names=%u name=%s value=%.3f pixel=%d matched=%d absent=%d PASS=%d\n",count,hs_expression_name(best),value,pixel,matched,absent,ok);
 obs_source_release(reader);obs_set_output_source(0,nullptr);obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
