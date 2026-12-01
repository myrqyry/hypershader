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
constexpr uint32_t W=96,H=72;
using namespace std::chrono_literals;
static const char* fixture_name(void*) {return "Transient input fixture";}
static uint32_t fixture_width(void*) {return W;}
static uint32_t fixture_height(void*) {return H;}
static void* fixture_create(obs_data_t*,obs_source_t*) {
    std::vector<uint8_t> pixels(W*H*4,0);for(size_t i=3;i<pixels.size();i+=4)pixels[i]=255;
    const uint8_t* data=pixels.data();
    obs_enter_graphics();
    auto* tex=gs_texture_create(W,H,GS_RGBA,1,&data,0);
    obs_leave_graphics();
    return tex;
}
static void fixture_destroy(void* p) {
    obs_enter_graphics();gs_texture_destroy(static_cast<gs_texture_t*>(p));obs_leave_graphics();
}
static void fixture_render(void* p,gs_effect_t*) {
    obs_source_draw(static_cast<gs_texture_t*>(p),0,0,W,H,false);
}
static obs_source_info fixture_info={
    .id="hs_transient_fixture",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_VIDEO,
    .get_name=fixture_name,.create=fixture_create,.destroy=fixture_destroy,
    .get_width=fixture_width,.get_height=fixture_height,.video_render=fixture_render
};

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






static std::atomic<unsigned> mode{0};
static void read_tracking(void*,calldata_t* args){
 auto* snap=static_cast<sight_snapshot_v1*>(calldata_ptr(args,"snapshot"));
 memset(snap,0,sizeof(*snap));
 const unsigned m=mode.load();
 calldata_set_bool(args,"available",false);
 if(!m||strcmp(calldata_string(args,"channel"),"expression/test"))return;
 snap->abi_version=SIGHT_SNAPSHOT_ABI_V1;snap->struct_size=sizeof(*snap);
 snap->kind=SIGHT_SNAPSHOT_FACE;snap->sequence=m;snap->source_width=W;snap->source_height=H;snap->point_count=478;
 snap->blendshape_count=2;snap->blendshapes[0]=.99f;snap->blendshapes[1]=.01f;
 if(auto*e=static_cast<sight_expression_v1*>(calldata_ptr(args,"expression"))){
  memset(e,0,sizeof(*e));e->abi_version=SIGHT_EXPRESSION_ABI_V1;e->struct_size=sizeof(*e);e->sequence=m;
  if(m!=3){e->valid_mask=(UINT64_C(1)<<HS_EXPR_JAW_OPEN)|(UINT64_C(1)<<HS_EXPR_SMILE_LEFT);e->values[HS_EXPR_JAW_OPEN]=m==2?0:.6f;e->values[HS_EXPR_SMILE_LEFT]=.8f;}
  if(m==4)e->sequence=999;
 }
 calldata_set_bool(args,"available",true);
}
static const char* reader_name(void*){return "Expression contract fixture";}
static void* reader_create(obs_data_t*,obs_source_t* src){
 auto*h=obs_source_get_proc_handler(src);
 proc_handler_add(h,"void sight_tracking_read_v1(string channel, int max_age_ms, ptr snapshot, out bool available)",read_tracking,nullptr);
 if(!std::getenv("HS_EXPR_LEGACY"))proc_handler_add(h,"void sight_tracking_read_named_v1(string channel, int max_age_ms, ptr snapshot, ptr expression, out bool available)",read_tracking,nullptr);
 return new int(1);
}
static void reader_destroy(void* d){delete static_cast<int*>(d);}
static obs_source_info reader_info={.id="lll.sight.tracking_receiver_filter",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,.get_name=reader_name,.create=reader_create,.destroy=reader_destroy};
int main(int argc,char**argv){
 if(argc!=4||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi={};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=W;vi.base_height=H;vi.output_width=W;vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_register_source(&fixture_info);obs_register_source(&reader_info);
 obs_module_t* module=nullptr;if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 4;
 const bool filterLane=!strcmp(argv[3],"filter"),graph=!strcmp(argv[3],"graph"),legacy=std::getenv("HS_EXPR_LEGACY");
 const char* path=graph?"shaders/tests/expression_graph.effect":"shaders/tests/expression.effect";
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);
 obs_data_set_bool(cfg,"sight_use_tracking",true);obs_data_set_string(cfg,"sight_tracking_channel","expression/test");
 obs_data_set_string(cfg,"shader_file",path);obs_data_set_double(cfg,"param_amount",.1);obs_data_set_double(cfg,"param_smile",.2);
 obs_data_set_string(cfg,"perf_mod_shader",path);obs_data_set_string(cfg,"perf_mod_param","param_amount");
 obs_data_set_int(cfg,"perf_mod_source",13);obs_data_set_int(cfg,"perf_mod_number",HS_EXPR_JAW_OPEN);obs_data_set_double(cfg,"perf_mod_depth",.5);
 auto*a=obs_data_array_create();auto*r=obs_data_create();obs_data_set_string(r,"shader",path);obs_data_set_string(r,"param","param_smile");
 obs_data_set_int(r,"driver",13);obs_data_set_int(r,"number",HS_EXPR_SMILE_LEFT);obs_data_set_double(r,"depth",.5);obs_data_array_push_back(a,r);obs_data_release(r);
 obs_data_set_array(cfg,"perf_mod_extra_routes",a);obs_data_array_release(a);
 auto*effect=obs_source_create(filterLane?"hypershader_filter":"hypershader_source","Expression test",cfg,nullptr);obs_data_release(cfg);
 if(!effect)return 5;auto*source=effect;
 if(filterLane){source=obs_source_create("hs_transient_fixture","Input",nullptr,nullptr);obs_source_filter_add(source,effect);}
 obs_source_inc_showing(source);obs_set_output_source(0,source);
 auto pump=[&](unsigned m,int n=10){mode.store(m);Stats s;for(int i=0;i<n;i++){std::this_thread::sleep_for(35ms);s=render(source);}return s;};
 auto eq=[](Stats s,int a,int b){return s.valid&&std::abs(s.red-a)<=2&&std::abs(s.green-b)<=2;};
 auto first=pump(1,35);bool named=eq(first,legacy?26:102,legacy?51:153);
 bool zero=eq(pump(2),26,legacy?51:153);
 bool missing=eq(pump(3),26,51),badSequence=eq(pump(4),26,51),lost=eq(pump(0),26,51);
 pump(1);cfg=obs_source_get_settings(effect);obs_data_set_string(cfg,"sight_tracking_channel","missing");obs_source_update(effect,cfg);obs_data_release(cfg);
 bool switched=eq(pump(1),26,51);
 bool ok=named&&zero&&missing&&badSequence&&lost&&switched;
 printf("EXPRESSION_OBS %s legacy=%d first=%d,%d named=%d zero=%d missing=%d mismatch=%d lost=%d switch=%d PASS=%d\n",argv[3],legacy,first.red,first.green,named,zero,missing,badSequence,lost,switched,ok);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(source);
 if(filterLane){obs_source_filter_remove(source,effect);obs_source_remove(effect);obs_source_release(effect);}
 obs_source_remove(source);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
