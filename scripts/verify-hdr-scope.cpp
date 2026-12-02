#define main old_graph_main
#include "verify-two-buffer-graph.cpp"
#undef main
#include <graphics/vec4.h>
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"HDR SCOPE FAIL line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);} } while(0)
static gs_color_space native_space=GS_CS_SRGB;
static void hdr_render(void*,gs_effect_t*) {
    auto *e=obs_get_base_effect(OBS_EFFECT_SOLID);
    bool old=gs_framebuffer_srgb_enabled();gs_enable_framebuffer_srgb(false);
    gs_blend_state_push();gs_blend_function(GS_BLEND_ONE,GS_BLEND_ZERO);
    vec4 c;
    if(native_space==GS_CS_SRGB)vec4_set(&c,.4f,.4f,.4f,1.f);
    else vec4_set(&c,3.80625f,3.80625f,3.80625f,1.f);
    gs_effect_set_vec4(gs_effect_get_param_by_name(e,"color"),&c);
    while(gs_effect_loop(e,"Solid"))gs_draw_sprite(nullptr,0,W,H);
    if(native_space!=GS_CS_SRGB){
        vec4_set(&c,-.25f,.1f,.1f,1.f);
        gs_effect_set_vec4(gs_effect_get_param_by_name(e,"color"),&c);
        while(gs_effect_loop(e,"Solid"))gs_draw_sprite(nullptr,0,W/2,H);
    }
    gs_blend_state_pop();gs_enable_framebuffer_srgb(old);
}
static std::vector<uint16_t> read_hdr(obs_source_t *source) {
    std::vector<uint16_t> p(W*H*4);
    obs_enter_graphics();
    auto *t=gs_texrender_create(GS_RGBA16F,GS_ZS_NONE);
    auto *st=gs_stagesurface_create(W,H,GS_RGBA16F);
    CHECK(t&&st&&gs_texrender_begin_with_color_space(t,W,H,native_space));
    bool srgb=gs_framebuffer_srgb_enabled();gs_enable_framebuffer_srgb(false);
    vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
    gs_ortho(0,W,0,H,-100,100);obs_source_video_render(source);
    gs_enable_framebuffer_srgb(srgb);
    gs_texrender_end(t);gs_stage_texture(st,gs_texrender_get_texture(t));
    uint8_t *data=nullptr;uint32_t stride=0;
    CHECK(gs_stagesurface_map(st,&data,&stride)&&stride>=W*8);
    for(unsigned y=0;y<H;y++)std::memcpy(p.data()+y*W*4,data+y*stride,W*8);
    gs_stagesurface_unmap(st);gs_stagesurface_destroy(st);gs_texrender_destroy(t);obs_leave_graphics();return p;
}
int main(int argc,char **argv) {
    CHECK(argc==4);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
    v.base_width=v.output_width=W;v.base_height=v.output_height=H;
    v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);
    obs_set_video_levels(203,1000);
    obs_source_info i{};i.id="hs_hdr_scope_fixture";i.type=OBS_SOURCE_TYPE_INPUT;
    i.output_flags=OBS_SOURCE_VIDEO|OBS_SOURCE_CUSTOM_DRAW|OBS_SOURCE_SRGB;
    i.get_name=+[](void*)->const char*{return "HDR Scope Fixture";};
    i.create=+[](obs_data_t*,obs_source_t *s)->void*{return s;};i.destroy=+[](void*){};
    i.get_width=+[](void*)->uint32_t{return W;};i.get_height=+[](void*)->uint32_t{return H;};
    i.video_get_color_space=+[](void*,size_t,const gs_color_space*){return native_space;};
    i.video_render=hdr_render;obs_register_source(&i);
    obs_module_t *m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
    auto *src=obs_source_create(i.id,"Scope source",nullptr,nullptr);CHECK(src);
    auto *cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);
    auto *f=obs_source_create("hypershader_filter","Scope",cfg,nullptr);CHECK(f);
    obs_source_filter_add(src,f);obs_source_inc_showing(src);
    bool sdr=false;
    for(int j=0;j<150;++j){
        auto a=render(src);drain_ui();
        if(a.size()==W*H*4&&abs(int(a[0])-36)<=2&&abs(int(a[1])-90)<=2&&abs(int(a[2])-220)<=2){sdr=true;break;}
        std::this_thread::sleep_for(20ms);
    }
    CHECK(sdr);
    auto *props=obs_source_properties(f);CHECK(!obs_properties_get(props,"param_hs_color_info"));obs_properties_destroy(props);
    obs_enter_graphics();native_space=GS_CS_709_SCRGB;obs_leave_graphics();
    bool hdr=false;
    for(int j=0;j<100;++j){
        auto p=read_hdr(src);drain_ui();
        // Left: magenta, reference white 203/80=2.5375 (FP16 0x4113).
        // Right: yellow above-white palette, nonzero green, low blue.
        const auto n=(W-1)*4;
        if(p[0]>=0x4100&&p[0]<=0x4120&&p[1]==0&&p[2]==p[0]&&p[3]==0x3c00&&
           p[n]>=0x4000&&p[n]<0x4200&&p[n+1]>=0x3c00&&p[n+1]<0x4100&&p[n+2]<0x3600&&p[n+3]==0x3c00){hdr=true;break;}
        std::this_thread::sleep_for(20ms);
    }
    CHECK(hdr);
    // Mode 3 marks only negative RGB; positive highlights are untouched.
    obs_data_set_int(cfg,"param_scope_mode",3);obs_source_update(f,cfg);
    bool mask=false;
    for(int j=0;j<100;++j){auto p=read_hdr(src);drain_ui();auto n=(W-1)*4;
        if(p[1]==0&&p[0]==p[2]&&p[n]==p[n+1]&&p[n]==p[n+2]&&p[n]>=0x4390&&p[n]<=0x43b0){mask=true;break;}
        std::this_thread::sleep_for(20ms);}
    CHECK(mask);
    std::printf("HDR_SCOPE SDR=1 scRGB=1 negative_mask=1 read_only=1\n");
    obs_source_dec_showing(src);obs_source_filter_remove(src,f);obs_source_release(f);obs_source_release(src);obs_data_release(cfg);
    drain_ui();obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
