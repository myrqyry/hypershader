// End-to-end native source, actual EnTT physics and shader replacement.
#include <obs.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <thread>
using Pixel = std::array<int,3>;
static Pixel render(obs_source_t *source)
{
    Pixel pixel{-1,-1,-1};
    obs_enter_graphics();
    auto *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    auto *stage = gs_stagesurface_create(128, 128, GS_RGBA);
    if (target && stage && gs_texrender_begin(target, 128, 128)) {
        struct vec4 clear{};
        gs_clear(GS_CLEAR_COLOR, &clear, 0, 0);
        gs_projection_push(); gs_matrix_push(); gs_matrix_identity();
        gs_ortho(0,128,0,128,-100,100);
        obs_source_video_render(source);
        gs_matrix_pop(); gs_projection_pop(); gs_texrender_end(target);
        gs_stage_texture(stage, gs_texrender_get_texture(target));
        uint8_t *bytes=nullptr; uint32_t pitch=0;
        if (gs_stagesurface_map(stage,&bytes,&pitch)) {
            const auto *p=bytes+64*pitch+64*4;
            pixel={p[0],p[1],p[2]};
            gs_stagesurface_unmap(stage);
        }
    }
    if(stage) gs_stagesurface_destroy(stage);
    if(target) gs_texrender_destroy(target);
    obs_leave_graphics();
    return pixel;
}
int main(int argc, char **argv)
{
    if(argc!=3 || !obs_startup("en-US",nullptr,nullptr)) return 2;
    obs_audio_info a{}; a.samples_per_sec=48000; a.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&a)) return 3;
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
    v.base_width=v.base_height=v.output_width=v.output_height=128;
    v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS) return 4;
    obs_module_t *module=nullptr;
    if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 5;
    auto *s=obs_data_create();
    obs_data_set_string(s,"shader_file","shaders/tests/entity-probe.effect");
    obs_data_set_int(s,"source_width",128);obs_data_set_int(s,"source_height",128);
    obs_data_set_bool(s,"enable_sound",false);
    auto *source=obs_source_create("hypershader_source","Entity probe",s,nullptr);
    obs_data_release(s);
    if(!source)return 6;
    obs_source_inc_showing(source);
    auto wait=[&](int blue){
        Pixel p{-1,-1,-1};
        for(int i=0;i<100;++i){
            p=render(source);
            if(p[1]>=26&&p[1]<=30&&p[2]>=blue-2&&p[2]<=blue+2)return p;
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        return p;
    };
    auto first=wait(255);
    bool bound=first[0]>=0&&first[1]>=26&&first[1]<=30&&first[2]>=253;
    bool motion=false;
    for(int i=0;i<45&&bound;++i){
        std::this_thread::sleep_for(std::chrono::milliseconds(35));
        auto p=render(source);
        if(p[1]>=26&&p[1]<=30&&p[2]>=253&&p[0]!=first[0])motion=true;
    }
    s=obs_source_get_settings(source);
    obs_data_set_string(s,"shader_file","shaders/tests/entity-reload.effect");
    obs_source_update(source,s);obs_data_release(s);
    auto second=wait(64);
    bool reload=second[0]>=0&&second[1]>=26&&second[1]<=30&&second[2]>=62&&second[2]<=66;
    obs_source_dec_showing(source);obs_source_remove(source);obs_source_release(source);
    obs_wait_for_destroy_queue();obs_shutdown();
    printf("ENTITY_SOURCE_GPU initial=%d,%d,%d reload=%d,%d,%d bound=%d motion=%d rebound=%d PASS=%d\n",
        first[0],first[1],first[2],second[0],second[1],second[2],bound,motion,reload,bound&&motion&&reload);
    return bound&&motion&&reload?0:1;
}
