// Real Sight local face inference -> HyperShader -> rendered pixels.
// The portrait is supplied externally; no photographs or model files are vendored.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include "interop/sight_client.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <string>
#include <mutex>
#include <utility>
#include <vector>
using namespace std::chrono_literals;
constexpr unsigned W=256,H=256;
using Frame=std::vector<uint8_t>;
struct Fixture {gs_texture_t* texture=nullptr;};
static Fixture* active=nullptr;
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
static const char* name(void*){return "Face art fixture";}
static void* create(obs_data_t*,obs_source_t*){
    auto* f=new Fixture;obs_enter_graphics();f->texture=gs_texture_create(W,H,GS_RGBA,1,nullptr,GS_DYNAMIC);obs_leave_graphics();active=f;return f;
}
static void destroy(void*p){auto*f=(Fixture*)p;obs_enter_graphics();gs_texture_destroy(f->texture);obs_leave_graphics();delete f;active=nullptr;}
static uint32_t width(void*){return W;}static uint32_t height(void*){return H;}
static void draw(void*p,gs_effect_t*){obs_source_draw(((Fixture*)p)->texture,0,0,W,H,false);}
static Frame render(obs_source_t* src){
    drainUI();Frame out;obs_enter_graphics();auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
    if(rt&&stage&&gs_texrender_begin(rt,W,H)){
        gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
        vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);gs_set_cull_mode(GS_NEITHER);
        gs_blend_state_push();gs_reset_blend_state();gs_enable_blending(true);
        obs_source_video_render(src);
        gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(rt);
        gs_stage_texture(stage,gs_texrender_get_texture(rt));uint8_t*p=nullptr;uint32_t pitch=0;
        if(gs_stagesurface_map(stage,&p,&pitch)){out.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(out.data()+y*W*4,p+y*pitch,W*4);gs_stagesurface_unmap(stage);}
    }
    if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);obs_leave_graphics();return out;
}
static size_t diff(const Frame&a,const Frame&b){
    if(a.size()!=W*H*4||b.size()!=a.size())return 0;
    size_t n=0;for(size_t i=0;i<a.size();++i)n+=std::abs(int(a[i])-int(b[i]))>2;return n;
}
static Frame settle(obs_source_t*s,int frames=15){Frame f;for(int i=0;i<frames;++i){f=render(s);std::this_thread::sleep_for(33ms);}return f;}
static void set(obs_source_t*f,int style,double strength,const char*texture=nullptr){
    auto*d=obs_source_get_settings(f);obs_data_set_int(d,"param_style",style);obs_data_set_double(d,"param_strength",strength);
    if(texture){obs_data_set_int(d,"channel0_type",*texture?1:0);obs_data_set_string(d,"channel0_file",texture);}
    obs_source_update(f,d);obs_data_release(d);
}
int main(int argc,char**argv){
    if(argc!=10)return 2;
    bool accessories=std::string(argv[7]).find("face_accessories")!=std::string::npos;
    Frame photo(W*H*4);std::ifstream in(argv[8],std::ios::binary);
    if(!in.read((char*)photo.data(),photo.size())||!obs_startup("en-US",nullptr,nullptr))return 3;
    obs_set_ui_task_handler(queueUI);
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 4;
    obs_source_info info{};info.id="face_art_test_fixture";info.type=OBS_SOURCE_TYPE_INPUT;info.output_flags=OBS_SOURCE_VIDEO;
    info.get_name=name;info.create=create;info.destroy=destroy;info.get_width=width;info.get_height=height;info.video_render=draw;obs_register_source(&info);
    obs_module_t*sight=nullptr,*hyper=nullptr;
    if(obs_open_module(&sight,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(sight)||obs_open_module(&hyper,argv[3],argv[4])!=MODULE_SUCCESS||!obs_init_module(hyper))return 5;
    auto* source=obs_source_create(info.id,"Face art portrait",nullptr,nullptr);
    obs_enter_graphics();gs_texture_set_image(active->texture,photo.data(),W*4,false);obs_leave_graphics();
    auto*d=obs_data_create();obs_data_set_string(d,"tracking_mode","face");obs_data_set_string(d,"face_model_path",argv[5]);obs_data_set_string(d,"face_mediapipe_runtime",argv[6]);
    obs_data_set_string(d,"face_signal_channel","face-art/test");obs_data_set_bool(d,"face_draw_overlay",false);obs_data_set_int(d,"face_inference_cadence",1);
    auto*tracker=obs_source_create("lll.sight.unified_tracking_filter","Real Face Landmarker",d,nullptr);obs_data_release(d);
    if(!source||!tracker)return 6;
    obs_source_filter_add(source,tracker);obs_source_inc_showing(source);obs_set_output_source(0,source);
    auto* reader=hs_sight_reader_create();sight_snapshot_v1 snap{};
    bool tracking=false;
    for(int i=0;i<150&&!tracking;++i){render(source);std::this_thread::sleep_for(33ms);tracking=hs_sight_reader_read(reader,"face-art/test",750,&snap)&&snap.point_count>=468;}
    auto base=settle(source,3);
    d=obs_data_create();obs_data_set_string(d,"shader_file",argv[7]);obs_data_set_bool(d,"sight_use_tracking",true);obs_data_set_string(d,"sight_tracking_channel","face-art/test");
    obs_data_set_int(d,"param_style",1);obs_data_set_double(d,"param_strength",0);obs_data_set_double(d,"param_lighting",0);
    auto*filter=obs_source_create("hypershader_filter","Face art filter",d,nullptr);obs_data_release(d);
    if(!filter)return 7;
    obs_source_filter_add(source,filter);
    const auto dry=settle(source);
    set(filter,1,1);const auto wet=settle(source,25);
    set(filter,0,1,accessories?nullptr:argv[9]);const auto custom=settle(source,25);
    set(filter,accessories?2:0,1,accessories?nullptr:"");const auto missing=settle(source,15);
    Frame orbit,hat,sticker,stickerMissing;
    if(accessories){
        set(filter,3,1);orbit=settle(source,15);set(filter,4,1);hat=settle(source,15);
        set(filter,5,1,argv[9]);sticker=settle(source,20);
        set(filter,5,1,"");stickerMissing=settle(source,15);
    }
    set(filter,1,1);settle(source,5);
    auto*props=obs_source_properties(filter);
    bool ui=props&&obs_properties_get(props,"sight_tracking_channel")&&obs_property_visible(obs_properties_get(props,"sight_tracking_channel"))&&
            obs_properties_get(props,"channel0_group")&&obs_property_visible(obs_properties_get(props,"channel0_group"))&&
            !obs_properties_get(props,"param_hs_face_uv")&&!obs_properties_get(props,"param_hs_face_uv_ready");
    if(props)obs_properties_destroy(props);
    obs_source_set_enabled(tracker,false);
    auto lost=settle(source,50);sight_snapshot_v1 empty{};
    bool expired=!hs_sight_reader_read(reader,"face-art/test",750,&empty);
    bool local=wet.size()==base.size()&&wet.size()==W*H*4;
    if(local&&accessories){
        const auto a=snap.points[33],b=snap.points[263];
        const double cx=(a.x+b.x)*W*0.5,cy=(a.y+b.y)*H*0.5;
        const double span=std::hypot(std::hypot((b.x-a.x)*W,(b.y-a.y)*H),(b.z-a.z)*W);
        size_t outside=0;
        for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x)if(std::hypot(x+.5-cx,y+.5-cy)>1.6*span){
            outside++;
            for(unsigned c=0;c<4;++c)local&=std::abs(int(wet[(y*W+x)*4+c])-int(base[(y*W+x)*4+c]))<=2;
        }
        local&=outside>100;
    }else if(local)for(unsigned y=0;y<8;++y)for(unsigned x=0;x<W;++x)for(unsigned c=0;c<4;++c)local&=std::abs(int(wet[(y*W+x)*4+c])-int(base[(y*W+x)*4+c]))<=2;
    bool stylePass=accessories?(diff(base,missing)>100&&diff(base,orbit)>20&&diff(missing,orbit)>100&&diff(base,hat)>100&&diff(hat,orbit)>100&&diff(base,sticker)>100&&diff(base,stickerMissing)==0):diff(base,missing)==0;
    bool pass=tracking&&ui&&expired&&local&&base.size()==W*H*4&&dry.size()==base.size()&&diff(base,dry)==0&&diff(base,wet)>100&&diff(base,custom)>100&&diff(wet,custom)>100&&stylePass&&diff(base,lost)==0;
    printf("FACE_ART_SIGHT accessories=%d points=%u dry_delta=%zu built_in_delta=%zu custom_delta=%zu missing_delta=%zu loss_delta=%zu orbit_delta=%zu hat_delta=%zu sticker_delta=%zu sticker_missing=%zu ui=%d local=%d expired=%d PASS=%d\n",accessories,snap.point_count,diff(base,dry),diff(base,wet),diff(base,custom),diff(base,missing),diff(base,lost),diff(base,orbit),diff(base,hat),diff(base,sticker),diff(base,stickerMissing),ui,local,expired,pass);
    obs_set_output_source(0,nullptr);obs_source_dec_showing(source);
    obs_source_filter_remove(source,filter);obs_source_remove(filter);obs_source_release(filter);drainUI();obs_wait_for_destroy_queue();
    obs_source_filter_remove(source,tracker);obs_source_remove(tracker);obs_source_release(tracker);drainUI();obs_wait_for_destroy_queue();
    obs_source_release(reader);obs_source_remove(source);obs_source_release(source);drainUI();obs_wait_for_destroy_queue();obs_shutdown();return pass?0:1;
}
