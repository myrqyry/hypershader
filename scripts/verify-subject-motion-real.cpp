#include <array>
#include <memory>
#include <atomic>
#include <cmath>
#include "interop/sight_matte_v1.h"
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
 auto*d=obs_data_create();obs_data_set_string(d,"file",argv[8]);
 auto*source=obs_source_create("image_source","Subject fixture",d,nullptr);obs_data_release(d);
 d=obs_data_create();obs_data_set_string(d,"model_path",argv[7]);obs_data_set_int(d,"matte_view",4);obs_data_set_int(d,"cutout_model_family",0);
 auto*producer=obs_source_create("lll.sight.u2net_filter","Subject inference",d,nullptr);obs_data_release(d);
 d=obs_data_create();obs_data_set_string(d,"shader_file","shaders/tests/subject.effect");obs_data_set_bool(d,"sight_use_tracking",true);
 auto*filter=obs_source_create("hypershader_filter","Subject velocity",d,nullptr);obs_data_release(d);
 if(!source||!producer||!filter)return 5;
 obs_source_filter_add(source,producer);obs_source_filter_add(source,filter);obs_source_inc_showing(source);obs_set_output_source(0,source);
 auto sample=[&](){std::this_thread::sleep_for(35ms);return render(source);};
 auto timing=[&](sight_matte_v1* snap,uint64_t known,long long& capture,long long& stream,long long& generation){
  snap->abi_version=SIGHT_MATTE_ABI_V1;snap->struct_size=sizeof(*snap);
  calldata_t cd;calldata_init(&cd);calldata_set_int(&cd,"max_age_ms",750);calldata_set_int(&cd,"known_sequence",known);calldata_set_ptr(&cd,"snapshot",snap);
  bool ok=proc_handler_call(obs_source_get_proc_handler(producer),"sight_matte_read_timed_v1",&cd)&&calldata_bool(&cd,"available")&&
   calldata_get_int(&cd,"capture_ns",&capture)&&capture>0&&calldata_get_int(&cd,"stream_id",&stream)&&stream>0&&calldata_get_int(&cd,"generation",&generation)&&generation>=0;
  calldata_free(&cd);return ok;
 };
 auto snap=std::make_unique<sight_matte_v1>();long long capture=0,stream=0,generation=0;
 bool baseline=false,timed=false,skipCopy=false;
 for(int i=0;i<250;i++){
  auto f=sample();
  if(f.valid&&f.available>250&&std::abs(f.red-128)<=3&&std::abs(f.blue-128)<=3&&timing(snap.get(),0,capture,stream,generation)){baseline=true;break;}
 }
 if(baseline){
  auto same=snap->sequence;auto oldcapture=capture,oldstream=stream,oldgen=generation;
  memset(snap->pixels,17,sizeof(snap->pixels));
  timed=timing(snap.get(),same,capture,stream,generation);
  skipCopy=timed&&snap->sequence==same&&capture==oldcapture&&stream==oldstream&&generation==oldgen&&snap->pixels[0]==17;
  // A new sequence may arrive between the two reads. Retry only the check.
  for(int i=0;i<20&&!skipCopy;i++){
   if(!timing(snap.get(),0,capture,stream,generation))continue;
   same=snap->sequence;oldcapture=capture;oldstream=stream;oldgen=generation;
   memset(snap->pixels,17,sizeof(snap->pixels));
   skipCopy=timing(snap.get(),same,capture,stream,generation)&&snap->sequence==same&&capture==oldcapture&&stream==oldstream&&generation==oldgen&&snap->pixels[0]==17;
  }
 }
 auto*d2=obs_source_get_settings(source);obs_data_set_string(d2,"file",argv[9]);obs_source_update(source,d2);obs_data_release(d2);
 bool moved=false;int red=-1,blue=-1;
 for(int i=0;i<180;i++){auto f=sample();if(f.valid&&f.available>250&&f.red>132&&f.blue<124){moved=true;red=f.red;blue=f.blue;break;}}
 obs_source_filter_remove(source,producer);obs_source_release(producer);
 bool absent=false;for(int i=0;i<60;i++){auto f=sample();if(f.valid&&f.available<=2&&std::abs(f.red-128)<=2&&std::abs(f.blue-128)<=2){absent=true;break;}}
 bool ok=baseline&&timed&&skipCopy&&moved&&absent;
 printf("SUBJECT_MOTION_REAL baseline=%d timing=%d no_copy=%d moved=%d red=%d blue=%d removed=%d PASS=%d\n",baseline,timed,skipCopy,moved,red,blue,absent,ok);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
