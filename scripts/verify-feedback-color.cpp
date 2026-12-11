#define main old_graph_main
#include "verify-two-buffer-graph.cpp"
#undef main
#include <graphics/vec4.h>
#include <cstdlib>
#include <cmath>
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"FEEDBACK COLOR FAIL line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);} } while(0)
static gs_color_space native_space=GS_CS_SRGB;
static bool changed=false;
static bool associated=false;
static void hdr_render(void*,gs_effect_t*) {
    auto *e=obs_get_base_effect(OBS_EFFECT_SOLID);
    bool old=gs_framebuffer_srgb_enabled();gs_enable_framebuffer_srgb(false);
    gs_blend_state_push();gs_blend_function(GS_BLEND_ONE,GS_BLEND_ZERO);
    vec4 c;
    if(native_space==GS_CS_SRGB)vec4_set(&c,.4f,.4f,.4f,1.f);
    else if(native_space==GS_CS_709_SCRGB)vec4_set(&c,3.80625f,3.80625f,3.80625f,1.f);
    else if(native_space==GS_CS_709_EXTENDED)vec4_set(&c,1.5f,1.5f,1.5f,1.f);
    else vec4_set(&c,.75f,.75f,.75f,1.f);
    if(changed)c.x=.125f;
    if(associated){c.x*=.5f;c.y*=.5f;c.z*=.5f;c.w=.5f;}
    gs_effect_set_vec4(gs_effect_get_param_by_name(e,"color"),&c);
    while(gs_effect_loop(e,"Solid"))gs_draw_sprite(nullptr,0,W,H);
    if(native_space!=GS_CS_SRGB){
        vec4_set(&c,-.25f,.1f,.1f,1.f);
        if(associated){c.x*=.5f;c.y*=.5f;c.z*=.5f;c.w=.5f;}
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
    associated=std::getenv("HS_FEEDBACK_ASSOCIATED")!=nullptr;
    CHECK(argc==4);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
    v.base_width=v.output_width=W;v.base_height=v.output_height=H;
    v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);
    obs_set_video_levels(203,1000);
    obs_source_info i{};i.id="hs_feedback_color_fixture";i.type=OBS_SOURCE_TYPE_INPUT;
    i.output_flags=OBS_SOURCE_VIDEO|OBS_SOURCE_CUSTOM_DRAW|OBS_SOURCE_SRGB;
    i.get_name=+[](void*)->const char*{return "Feedback Color Fixture";};
    i.create=+[](obs_data_t*,obs_source_t *s)->void*{return s;};i.destroy=+[](void*){};
    i.get_width=+[](void*)->uint32_t{return W;};i.get_height=+[](void*)->uint32_t{return H;};
    i.video_get_color_space=+[](void*,size_t,const gs_color_space*){return native_space;};
    i.video_render=hdr_render;obs_register_source(&i);
    obs_module_t *m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
    auto *src=obs_source_create(i.id,"Feedback color source",nullptr,nullptr);CHECK(src);
    auto *reference=obs_source_create(i.id,"Direct reference",nullptr,nullptr);CHECK(reference);
    auto *cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);
    obs_data_set_double(cfg,"param_effect_mix",0);
    auto *f=obs_source_create("hypershader_filter","Feedback",cfg,nullptr);CHECK(f);
    obs_source_filter_add(src,f);obs_source_inc_showing(src);
    bool loaded=false;
    for(int j=0;j<150;++j){
        auto a=render(src);drain_ui();
        if(a.size()==W*H*4&&j%25==0)std::fprintf(stderr,"SDR sample %d %d %d %d\n",a[0],a[1],a[2],a[3]);
        if(a.size()==W*H*4&&abs(int(a[0])-(associated?51:102))<=1&&abs(int(a[1])-(associated?26:51))<=1){loaded=true;break;}
        std::this_thread::sleep_for(20ms);
    }
    CHECK(loaded);
    auto halfValue=[](uint16_t x){
        const unsigned exponent=(x>>10)&31, fraction=x&1023;
        const double value=exponent?std::ldexp(1.0+fraction/1024.0,int(exponent)-15):std::ldexp(fraction/1024.0,-14);
        return x&0x8000?-value:value;
    };
        // The shader halves green but retains red from the previous frame. On
    // a color-domain change the history must seed from the current input.
    for(auto space:{GS_CS_709_SCRGB,GS_CS_709_EXTENDED,GS_CS_SRGB_16F,GS_CS_SRGB,GS_CS_709_SCRGB}){
        obs_enter_graphics();native_space=space;obs_leave_graphics();
        auto expected=read_hdr(reference);auto actual=read_hdr(src);
        size_t errors=0,rounded=0;
        // One half-float ULP at a sampled edge is permissible; clipping,
        // stale history or cross-domain conversion are not.
        for(size_t p=0;p<actual.size();p+=4){
            for(unsigned k:{0u,2u,3u}){
                if(actual[p+k]!=expected[p+k])++rounded;
                // SDR history uses RGBA8, so 0.5 coverage is quantized.
                // FP16 history must still match within one half-float ULP.
                const bool different=associated&&space==GS_CS_SRGB
                    ? std::abs(halfValue(actual[p+k])-halfValue(expected[p+k]))>1.0/255.0
                    : abs(int(actual[p+k])-int(expected[p+k]))>1;
                if(different)++errors;
            }
        }
        const auto right=(W-1)*4;
        CHECK(actual[right+1]>0&&actual[right+1]<expected[right+1]);
        std::fprintf(stderr,"FEEDBACK_COLOR rounded_components=%zu\n",rounded);
        std::fprintf(stderr,"FEEDBACK_COLOR space=%d errors=%zu left=%04x/%04x right=%04x/%04x\n",int(space),errors,actual[0],expected[0],actual[(W-1)*4],expected[(W-1)*4]);
        CHECK(errors==0);
        obs_enter_graphics();changed=true;obs_leave_graphics();
        auto changedReference=read_hdr(reference),history=read_hdr(src);
        CHECK(changedReference[right]!=expected[right]);
        if(associated&&space==GS_CS_SRGB)CHECK(std::abs(halfValue(history[right])-halfValue(expected[right]))<=1.0/255.0);
        else CHECK(abs(int(history[right])-int(expected[right]))<=1);
        CHECK(history[right]!=changedReference[right]);
        obs_enter_graphics();changed=false;obs_leave_graphics();
    }
    if(associated){
        const std::string path="shaders/root/filter.afterimage_press.effect";
        auto* priv=obs_source_get_private_settings(f);
        obs_data_set_string(priv,"hypershader_builder_compile_path",path.c_str());
        obs_data_set_string(priv,"hypershader_builder_compile_state","pending");
        obs_data_release(priv);
        auto* settings=obs_source_get_settings(f);
        obs_data_set_string(settings,"shader_file",path.c_str());
        obs_data_set_double(settings,"param_effect_mix",0);
        obs_source_update(f,settings);obs_data_release(settings);
        bool ready=false;
        for(int j=0;j<150;++j){
            read_hdr(src);drain_ui();
            priv=obs_source_get_private_settings(f);
            ready=std::string(obs_data_get_string(priv,"hypershader_builder_compile_state"))=="succeeded";
            obs_data_release(priv);
            if(ready)break;
            std::this_thread::sleep_for(20ms);
        }
        CHECK(ready);
        for(auto space:{GS_CS_709_SCRGB,GS_CS_709_EXTENDED,GS_CS_SRGB_16F,GS_CS_SRGB,GS_CS_709_SCRGB}){
            obs_enter_graphics();native_space=space;obs_leave_graphics();
            auto setMix=[&](double mix){
                auto* opts=obs_source_get_settings(f);obs_data_set_double(opts,"param_effect_mix",mix);
                obs_source_update(f,opts);obs_data_release(opts);
                // OBS updates filter settings on video tick.
                for(int j=0;j<5;j++){std::this_thread::sleep_for(35ms);read_hdr(src);drain_ui();}
            };
            setMix(0);
            auto expected=read_hdr(reference),dry=read_hdr(src);
            setMix(1);auto wet=read_hdr(src);
            unsigned dryErrors=0,alphaErrors=0,changedPixels=0,edgeRounded=0;
            for(size_t i=0;i<dry.size();i+=4){
                auto equal=[&](uint16_t x,uint16_t y){return space==GS_CS_SRGB?std::abs(halfValue(x)-halfValue(y))<=1.0/255.0:abs(int(x)-int(y))<=1;};
                for(unsigned c=0;c<4;c++){
                    if(!equal(expected[i+c],dry[i+c])){
                        // At the discontinuity a second linear sampling pass
                        // can round by two FP16 codes on Mesa. Interior pixels
                        // and alpha keep the original one-ULP requirement.
                        const bool edge=space!=GS_CS_SRGB&&c<3&&((i/4)%W==W/2||(i/4)%W==W/2-1);
                        if(edge&&abs(int(expected[i+c])-int(dry[i+c]))<=2){++edgeRounded;continue;}
                        if(dryErrors<8)std::fprintf(stderr,"DRY_MISMATCH x=%zu y=%zu c=%u ref=%.8f dry=%.8f raw=%04x/%04x\n",(i/4)%W,(i/4)/W,c,halfValue(expected[i+c]),halfValue(dry[i+c]),expected[i+c],dry[i+c]);
                        ++dryErrors;
                    }
                }
                alphaErrors+=!equal(expected[i+3],wet[i+3]);
                bool different=false;
                for(unsigned c=0;c<3;c++){CHECK(((wet[i+c]>>10)&31)!=31);different|=std::abs(halfValue(expected[i+c])-halfValue(wet[i+c]))>.03;}
                changedPixels+=different;
            }
            std::fprintf(stderr,"AFTERIMAGE_COLOR space=%d dry_errors=%u alpha_errors=%u wet_changed=%u edge_rounded=%u\n",int(space),dryErrors,alphaErrors,changedPixels,edgeRounded);
            CHECK(dryErrors==0&&alphaErrors==0&&changedPixels>W*H/4);
        }
    }
    obs_source_release(reference);
    std::printf("FEEDBACK_COLOR_ASSOCIATED=%d\n",associated);
    std::puts("FEEDBACK_COLOR_PASS=1");
    obs_source_dec_showing(src);obs_source_filter_remove(src,f);obs_source_release(f);obs_source_release(src);obs_data_release(cfg);
    drain_ui();obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
