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







static std::atomic<unsigned> packet{0};
static void read_flow(void*,calldata_t* args){
 auto* snap=static_cast<sight_flow_v1*>(calldata_ptr(args,"snapshot"));
 const unsigned m=packet.load();
 calldata_set_bool(args,"available",false);
 if(!m)return;
 snap->abi_version=SIGHT_FLOW_ABI_V1;snap->struct_size=sizeof(*snap);
 snap->source_width=W;snap->source_height=H;snap->sequence=m;
 snap->interval_seconds=.033f;snap->coverage=1;
 for(auto& cell:snap->cells)cell={-.03125f,0,m==6?.12f:1.f,0};
 calldata_set_int(args,"previous_sequence",m==1?0:m-1);
 calldata_set_bool(args,"available",true);
}
static const char* reader_name(void*){return "Linked flow contract fixture";}
static void* reader_create(obs_data_t*,obs_source_t* src){
 auto*h=obs_source_get_proc_handler(src);
 proc_handler_add(h,"void sight_flow_read_v1(int max_age_ms, ptr snapshot, out bool available)",read_flow,nullptr);
 if(!std::getenv("HS_SURFACE_LEGACY"))proc_handler_add(h,"void sight_flow_linked_v1(int max_age_ms, ptr snapshot, out int previous_sequence, out bool available)",read_flow,nullptr);
 return new int(1);
}
static void reader_destroy(void* d){delete static_cast<int*>(d);}
static obs_source_info reader_info={.id="lll.sight.spatial_motion_filter",.type=OBS_SOURCE_TYPE_FILTER,.output_flags=OBS_SOURCE_VIDEO,.get_name=reader_name,.create=reader_create,.destroy=reader_destroy};
int main(int argc,char**argv){
 if(argc!=4||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi={};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=W;vi.base_height=H;vi.output_width=W;vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_register_source(&fixture_info);obs_register_source(&reader_info);
 obs_module_t* module=nullptr;if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 4;
 const bool graph=!strcmp(argv[3],"graph"),legacy=std::getenv("HS_SURFACE_LEGACY");
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"flow_view",0);
 auto*producer=obs_source_create("lll.sight.spatial_motion_filter","Flow fixture",cfg,nullptr);obs_data_release(cfg);
 cfg=obs_data_create();obs_data_set_bool(cfg,"sight_use_tracking",true);
 obs_data_set_string(cfg,"shader_file",graph?"shaders/tests/surface_graph.effect":"shaders/tests/surface.effect");
 auto*effect=obs_source_create("hypershader_filter","Surface GPU test",cfg,nullptr);obs_data_release(cfg);
 auto*source=obs_source_create("hs_transient_fixture","Input",nullptr,nullptr);
 if(!effect||!source||!producer)return 5;
 obs_source_filter_add(source,producer);obs_source_filter_add(source,effect);
 obs_source_inc_showing(source);obs_set_output_source(0,source);
 auto pump=[&](unsigned m,int n=8){packet.store(m);Stats s;for(int i=0;i<n;i++){std::this_thread::sleep_for(35ms);s=render(source);}return s;};
 auto eq=[](Stats s,int r,int b,int valid){return s.valid&&std::abs(s.red-r)<=2&&std::abs(s.green-128)<=2&&std::abs(s.blue-b)<=2&&std::abs(s.available-valid)<=2;};
 auto seed=pump(1,35);bool initial=eq(seed,128,legacy?0:255,legacy?0:255);
 auto step=pump(2);bool moved=eq(step,legacy?128:96,legacy?0:255,legacy?0:255);
 bool duplicate=eq(pump(2),step.red,step.blue,step.available);
 bool accumulated=eq(pump(3),legacy?128:64,legacy?0:255,legacy?0:255);
 bool gap=eq(pump(5),128,legacy?0:255,legacy?0:255);
 bool weak=eq(pump(6),128,0,legacy?0:255);
 bool lost=eq(pump(0),128,0,0);
 bool rejoin=eq(pump(7),legacy?128:96,legacy?0:255,legacy?0:255);
 calldata_t cd;calldata_init(&cd);bool reset=proc_handler_call(obs_source_get_proc_handler(effect),"hypershader_reset_history",&cd);calldata_free(&cd);
 reset&=eq(pump(7),128,legacy?0:255,legacy?0:255);
 bool resumed=eq(pump(8),legacy?128:96,legacy?0:255,legacy?0:255);
 obs_source_set_enabled(producer,false);bool removed=eq(pump(9),128,0,0);
 bool ok=initial&&moved&&duplicate&&accumulated&&gap&&weak&&lost&&rejoin&&reset&&resumed&&removed;
 printf("SURFACE_NATIVE %s seed=%d moved=%d pixel=%d duplicate=%d accumulated=%d gap=%d weak=%d lost=%d rejoin=%d reset=%d resumed=%d removed=%d PASS=%d\n",argv[3],initial,moved,step.red,duplicate,accumulated,gap,weak,lost,rejoin,reset,resumed,removed,ok);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(source);
 obs_source_filter_remove(source,effect);obs_source_remove(effect);obs_source_release(effect);
 obs_source_filter_remove(source,producer);obs_source_remove(producer);obs_source_release(producer);
 obs_source_remove(source);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
