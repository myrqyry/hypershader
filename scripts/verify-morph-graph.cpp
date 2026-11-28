#include <dlfcn.h>
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <callback/calldata.h>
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
constexpr uint32_t W=96,H=72;
using namespace std::chrono_literals;
struct Stats {int red=-1,green=-1,blue=-1;bool valid=false;};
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




int main(int argc,char**argv){
 if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=W;vi.base_height=H;vi.output_width=W;vi.output_height=H;
 vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t* module=nullptr;
 if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 4;
 const char*path="shaders/root/morph.effect";
 auto*cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",path);
 obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);
 obs_data_set_double(cfg,"param_amount",.2);
 auto*src=obs_source_create("hypershader_source","Graph morph probe",cfg,nullptr);
 obs_data_release(cfg);if(!src)return 5;obs_source_inc_showing(src);
 Stats st{};bool initial=false;
 for(int i=0;i<100;i++){st=render(src);if(st.valid&&abs(st.red-51)<=2&&abs(st.green-51)<=2&&abs(st.blue-51)<=2){initial=true;break;}std::this_thread::sleep_for(20ms);}
 auto*priv=obs_source_get_private_settings(src);
 long long rev=obs_data_get_int(priv,"hypershader_live_revision");obs_data_release(priv);
 auto start=[&](long long revision,const char*json){
  calldata_t cd;calldata_init(&cd);
  calldata_set_string(&cd,"path",path);calldata_set_int(&cd,"revision",revision);
  calldata_set_string(&cd,"values",json);calldata_set_float(&cd,"seconds",.8);calldata_set_bool(&cd,"beat",false);
  bool called=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_morph_start",&cd);
  long long token=called?calldata_int(&cd,"token"):0;calldata_free(&cd);return token;
 };
 const char*values="{\"param_amount\":{\"a\":0.2,\"b\":0.8}}";
 bool invalid=!start(rev+1,values)&&!start(rev,"{\"speed\":{\"a\":0,\"b\":1}}");
 long long token=start(rev,values);bool started=token>0;
 invalid&=!start(rev,"{\"speed\":{\"a\":0,\"b\":1}}");
 int intermediate=0;bool consistent=true;
 for(int i=0;i<22;i++){
  st=render(src);
  if(st.valid&&st.red>57&&st.red<198)++intermediate;
  consistent&=st.valid&&abs(st.red-st.green)<=1&&abs(st.red-st.blue)<=1;
  std::this_thread::sleep_for(20ms);
 }
 int mid=st.red;
 for(int i=0;i<30;i++){st=render(src);std::this_thread::sleep_for(20ms);}
 bool final=st.valid&&abs(st.red-204)<=2&&abs(st.green-204)<=2&&abs(st.blue-204)<=2;
 // Acknowledged end followed by coalesced writes back to original base
 // must retire the overlay, even when no different base reached graphics.
 calldata_t cd;calldata_init(&cd);calldata_set_int(&cd,"token",token);
 calldata_set_bool(&cd,"cancel",false);calldata_set_bool(&cd,"finish",true);
 bool done=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_morph_status",&cd)&&calldata_int(&cd,"state")==3;
 calldata_free(&cd);
 cfg=obs_source_get_settings(src);obs_data_set_double(cfg,"param_amount",.8);obs_source_update(src,cfg);
 obs_data_set_double(cfg,"param_amount",.2);obs_source_update(src,cfg);obs_data_release(cfg);
 bool retired=false;
 for(int i=0;i<30;i++){st=render(src);if(st.valid&&abs(st.red-51)<=2&&abs(st.green-51)<=2&&abs(st.blue-51)<=2){retired=true;break;}std::this_thread::sleep_for(20ms);}
 bool pass=initial&&invalid&&started&&intermediate>=5&&consistent&&final&&done&&retired;
 printf("MORPH_GRAPH initial=%d invalid=%d started=%d intermediate=%d mid=%d consistent=%d final=%d done=%d coalesced=%d PASS=%d\n",initial,invalid,started,intermediate,mid,consistent,final,done,retired,pass);
 obs_source_dec_showing(src);obs_source_remove(src);obs_source_release(src);obs_wait_for_destroy_queue();obs_shutdown();return pass?0:1;
}
