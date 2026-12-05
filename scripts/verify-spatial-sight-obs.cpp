// Direct libobs pixel test: controlled Sight depth and beat-phase uniforms.
// This does not exercise live depth inference or the Timeline producer.
#include <obs.h>
#include <graphics/graphics.h>
#include <graphics/vec3.h>
#include <graphics/vec4.h>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cmath>
constexpr unsigned W=160,H=96;
using Frame=std::vector<uint8_t>;
int main(int argc,char**argv){
    if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
    vi.base_width=W;vi.base_height=H;vi.output_width=W;vi.output_height=H;
    vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
    obs_enter_graphics();gs_set_cull_mode(GS_NEITHER);
    char*err=nullptr;auto*e=gs_effect_create_from_file(argv[1],&err);
    if(err){fprintf(stderr,"%s\n",err);bfree(err);}
    if(!e){obs_leave_graphics();obs_shutdown();return 4;}
    Frame src(W*H*4),depth(W*H*4),flat(W*H*4),step(W*H*4);
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
        size_t i=(y*W+x)*4;
        src[i]=uint8_t(40+x*175/(W-1));src[i+1]=100;src[i+2]=100;src[i+3]=255;
        depth[i]=uint8_t(x<W/2?40+x*2:40+(W-1-x)*2);depth[i+3]=255;
        flat[i]=220;flat[i+3]=255;
        step[i]=x<W/2?220:40;step[i+3]=255;
    }
    auto tex=[](const Frame&f){const uint8_t*p=f.data();return gs_texture_create(W,H,GS_RGBA,1,&p,GS_DYNAMIC);};
    auto*input=tex(src);auto*map=tex(depth);
    auto*target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
    int pathClock=0,pathEase=0;float pathProgress=0,seconds=0,bar=0,phaseOffset=0,baseRadius=3,endRadius=0,endFov=0,baseFov=65;bool pathOn=false,orbitMode=false;
    auto draw=[&](bool present,float relief,float parallax,float lx,float camX,float yaw,float beat=0,float confidence=0,float phase=0){
        Frame out;
        if(!input||!map||!stage||!target)return out;
        gs_texrender_reset(target);if(!gs_texrender_begin(target,W,H))return out;
        gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,float(W),0,float(H),-100,100);
        gs_blend_state_push();gs_enable_blending(false);
        auto p=[&](const char*n){return gs_effect_get_param_by_name(e,n);};
        auto f=[&](const char*n,float v){if(auto*a=p(n))gs_effect_set_float(a,v);};
        // Supply the production scalar defaults, including disabled branches.
        for(const char*name:{"camera_x","camera_y","camera_z","camera_yaw","camera_pitch","camera_roll",
          "panel_x","panel_y","panel_yaw","panel_pitch","panel_roll","panel_curve","second_x","second_y","second_z",
          "second_yaw","second_pitch","second_roll","second_curve","second_height","second_rounding","second_opacity",
          "third_x","third_y","third_z","third_yaw","third_pitch","third_roll","third_curve","third_height","third_rounding","third_opacity","fourth_x","fourth_y","fourth_z","fourth_yaw","fourth_pitch","fourth_roll","fourth_curve","fourth_height","fourth_rounding","fourth_opacity",
          "floor_reflection","room_ao","room_grid","environment_yaw","environment_spill","shadow_strength",
          "music_fov","audio_envelope","audio_beat"})f(name,0);
        f("orbit_distance",baseRadius);f("shadow_softness",.1f);
        for(const char*name:{"environment_mode","camera_mode","environment_alpha_mode","second_alpha_mode","third_alpha_mode","fourth_alpha_mode"})
          if(auto*a=p(name))gs_effect_set_int(a,0);
        for(const char*name:{"environment_transparent","second_enabled","third_enabled","fourth_enabled"})
          if(auto*a=p(name))gs_effect_set_bool(a,false);
        struct vec4 absentSize;vec4_set(&absentSize,0,0,1,0);
        for(const char*name:{"hs_input_resolution0","hs_input_resolution1","hs_input_resolution2","hs_input_resolution3"})
          if(auto*a=p(name))gs_effect_set_vec4(a,&absentSize);
        gs_effect_set_texture(p("hs_input0"),input);gs_effect_set_texture(p("hs_input1"),input);gs_effect_set_texture(p("hs_input2"),input);gs_effect_set_texture(p("hs_input3"),input);
        gs_effect_set_texture(p("image"),input);
        gs_effect_set_texture(p("hs_sight_depth"),map);
        struct vec3 size;vec3_set(&size,W,H,float(W)/H);gs_effect_set_vec3(p("hs_resolution"),&size);
        if(auto*a=p("camera_mode"))gs_effect_set_int(a,orbitMode?1:0);
        f("effect_mix",1);f("camera_fov",baseFov);f("camera_x",camX);f("camera_yaw",yaw);
        f("panel_z",-3);f("panel_height",2.4);f("panel_opacity",1);f("panel_rounding",0);
        f("hs_sight_depth_present",present?1:0);f("depth_relight",relief);f("depth_parallax",parallax);
        f("light_x",lx);f("light_y",.25f);f("light_z",.5f);
        f("music_orbit",beat);f("audio_beat_confidence",confidence);f("audio_beat_phase",phase);
        if(auto*a=p("path_enabled"))gs_effect_set_bool(a,pathOn);
        if(auto*a=p("path_clock"))gs_effect_set_int(a,pathClock);
        if(auto*a=p("path_easing"))gs_effect_set_int(a,pathEase);
        f("path_progress",pathProgress);f("path_duration",4);f("path_phase",phaseOffset);
        f("path_x",1.4f);f("path_y",0);f("path_z",0);
        f("path_yaw",25);f("path_pitch",0);f("path_roll",0);f("path_fov",endFov);f("path_radius",endRadius);
        f("hs_time",seconds);f("audio_bar_phase",bar);
        while(gs_effect_loop(e,"Draw"))gs_draw_sprite(input,0,W,H);
        gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
        gs_stage_texture(stage,gs_texrender_get_texture(target));
        uint8_t*ptr=nullptr;uint32_t pitch=0;
        if(gs_stagesurface_map(stage,&ptr,&pitch)){
            if(pitch>=W*4){out.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(out.data()+y*W*4,ptr+y*pitch,W*4);}
            gs_stagesurface_unmap(stage);
        }
        return out;
    };
    auto pix=[](const Frame&f,unsigned x,unsigned y,unsigned c){return f.size()==W*H*4?int(f[(y*W+x)*4+c]):-999;};
    auto neutral=draw(true,0,0,1,0,0),right=draw(true,1,0,1,0,0),left=draw(true,1,0,-1,0,0);
    bool relief=pix(right,64,48,1)+10<pix(left,64,48,1)&&pix(right,96,48,1)>pix(left,96,48,1)+10;
    bool absent=draw(false,1,0,1,0,0)==neutral;
    gs_texture_set_image(map,flat.data(),W*4,false);
    auto oblique=draw(true,0,0,1,1.4f,25),shifted=draw(true,0,1,1,1.4f,25);
    bool parallax=oblique.size()==W*H*4&&shifted.size()==oblique.size()&&
        std::abs(pix(shifted,80,48,0)-pix(oblique,80,48,0))>=3&&draw(false,0,1,1,1.4f,25)==oblique;
    bool exterior=pix(shifted,8,8,0)==pix(oblique,8,8,0)&&pix(shifted,80,48,3)==255;
    gs_texture_set_image(map,step.data(),W*4,false);
    auto stepped=draw(true,0,1,1,1.4f,25);
    // Both sides of the reversed depth step try to warp across it.
    // Check actual near-boundary samples, not just an untouched exterior pixel.
    unsigned edgeSamples=0;
    bool bounded=stepped.size()==oblique.size();
    for(unsigned x=72;x<=88;x++){
        int r=pix(oblique,x,48,0);
        if(r>=125&&r<=130){
            edgeSamples++;
            bounded&=std::abs(pix(stepped,x,48,0)-r)<=1;
        }
    }
    bounded&=edgeSamples>=2;
    bool phase=draw(true,0,0,1,0,0,30,0,.25f)==neutral&&draw(true,0,0,1,0,0,30,1,.25f)!=neutral&&draw(true,0,0,1,0,0,30,1,0)==neutral;
    auto shot=[&](float confidence=0){return draw(true,0,0,1,0,0,0,confidence,0);};
    pathOn=true;pathProgress=0;bool path=shot()==neutral;
    pathProgress=1;path&=shot()==oblique;
    pathProgress=.5f;auto half=shot();
    // Disable for the independent reference (no path transform applied).
    pathOn=false;auto manualHalf=draw(true,0,0,1,.7f,12.5f);
    pathOn=true;path&=half==manualHalf;
    pathEase=1;pathProgress=.25f;auto eased=shot();
    pathOn=false;auto expected=draw(true,0,0,1,1.4f*.15625f,25*.15625f);
    pathOn=true;bool ease=eased==expected&&eased!=half;
    pathEase=0;pathClock=1;seconds=2;bool timed=shot()==half;
    seconds=4;timed&=shot()==oblique;seconds=6;timed&=shot()==half;
    seconds=8;timed&=shot()==neutral;seconds=2;timed&=shot()==half;
    pathClock=2;pathProgress=.5f;bar=.25f;
    bool musical=shot(1)==half&&shot(0)==half;
    bar=.5f;musical&=shot(1)==oblique;bar=.75f;musical&=shot(1)==half;
    bar=0;musical&=shot(1)==neutral;
    phaseOffset=.25f;musical&=shot(1)==half;phaseOffset=0;
    pathClock=0;pathProgress=1;orbitMode=true;endRadius=1;endFov=-10;
    auto orbitEnd=shot();
    pathOn=false;baseRadius=4;baseFov=55;
    auto orbitReference=draw(true,0,0,1,0,25);
    bool orbitPath=orbitEnd==orbitReference&&orbitEnd!=neutral;
    printf("SPATIAL_PATH endpoints=%d easing=%d time=%d musical=%d orbit=%d\n",path,ease,timed,musical,orbitPath);
    gs_stagesurface_destroy(stage);gs_texrender_destroy(target);gs_texture_destroy(map);gs_texture_destroy(input);gs_effect_destroy(e);
    obs_leave_graphics();obs_shutdown();
    printf("SPATIAL_SIGHT relief=%d absent=%d parallax=%d exterior=%d bounded=%d phase=%d edge_samples=%u center=%d/%d\n",relief,absent,parallax,exterior,bounded,phase,edgeSamples,pix(oblique,80,48,0),pix(shifted,80,48,0));
    return !(relief&&absent&&parallax&&exterior&&bounded&&phase&&path&&ease&&timed&&musical&&orbitPath);
}
