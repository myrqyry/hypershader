// Real GPU face atlas, deforming mesh and overlay blend regression.
#include <obs.h>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include "mediapipe/face_surface.h"
#include "mediapipe/face_atlas_uv.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
constexpr unsigned S=256;
using Frame=std::vector<uint8_t>;
using Points=std::array<float,468*4>;
static void point(Points& p,int i,float x,float y){p[i*4]=x;p[i*4+1]=y;p[i*4+3]=1;}
static Frame render(gs_effect_t* fx,hs_face_surface* surface,gs_texture_t* input,gs_texture_t* decal,bool present,float mix,int preset,int bound=1){
    Frame out;
    auto* rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
    auto* stage=gs_stagesurface_create(S,S,GS_RGBA);
    if(rt&&stage&&gs_texrender_begin(rt,S,S)){
        vec4 zero{};gs_clear(GS_CLEAR_COLOR,&zero,0,0);
        gs_blend_state_push();gs_enable_blending(false);gs_set_cull_mode(GS_NEITHER);
        gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,S,0,S,-100,100);
        auto tex=[&](const char*n,gs_texture_t*t){if(auto*q=gs_effect_get_param_by_name(fx,n))gs_effect_set_texture(q,t);};
        auto val=[&](const char*n,float v){if(auto*q=gs_effect_get_param_by_name(fx,n))gs_effect_set_float(q,v);};
        tex("image",input);tex("hs_face_surface",hs_face_surface_texture(surface));tex("hs_face_triangles",hs_face_surface_triangles(surface));tex("hs_face_uv",hs_face_surface_uv(surface));tex("decal",decal);
        val("hs_face_present",present?1:0);val("hs_face_uv_ready",1);val("strength",mix);val("lighting",0);
        if(auto*q=gs_effect_get_param_by_name(fx,"style"))gs_effect_set_int(q,preset);
        vec4 size{};vec4_set(&size,bound?S:0,bound?S:0,1,0);
        if(auto*q=gs_effect_get_param_by_name(fx,"decal_resolution"))gs_effect_set_vec4(q,&size);
        vec4 color{};vec4_set(&color,1,.3f,.1f,1);
        if(auto*q=gs_effect_get_param_by_name(fx,"paint_color"))gs_effect_set_vec4(q,&color);
        while(gs_effect_loop(fx,"Draw"))gs_draw_sprite(nullptr,0,S,S);
        gs_matrix_pop();gs_projection_pop();gs_blend_state_pop();gs_texrender_end(rt);
        gs_stage_texture(stage,gs_texrender_get_texture(rt));uint8_t*p=nullptr;uint32_t stride=0;
        if(gs_stagesurface_map(stage,&p,&stride)){out.resize(S*S*4);for(unsigned y=0;y<S;y++)memcpy(out.data()+y*S*4,p+y*stride,S*4);gs_stagesurface_unmap(stage);}
    }
    if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);
    for(size_t i=0;i<out.size();i+=4)for(int c=0;c<3;c++)
        out[i+c]=uint8_t(std::lround(out[i+c]*out[i+3]/255.f));
    return out;
}
static int channel(const Frame& f,unsigned x,unsigned y,unsigned c){return f[(y*S+x)*4+c];}
int main(int argc,char**argv){
    if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.base_height=v.output_width=v.output_height=S;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
    obs_enter_graphics();char*err=nullptr;auto*fx=gs_effect_create_from_file(argv[2],&err);
    if(err){fprintf(stderr,"%s\n",err);bfree(err);}
    auto* surface=hs_face_surface_create(argv[1]);bool pass=false;
    if(fx&&surface){
        Frame bg(S*S*4),gradient(S*S*4);
        for(unsigned y=0;y<S;y++)for(unsigned x=0;x<S;x++){
            size_t i=(y*S+x)*4;bg[i]=30;bg[i+1]=40;bg[i+2]=50;bg[i+3]=128;
            gradient[i]=x;gradient[i+1]=y;gradient[i+2]=200;gradient[i+3]=255;
        }
        const uint8_t*p=bg.data(),*g=gradient.data();
        auto* input=gs_texture_create(S,S,GS_RGBA,1,&p,0);auto* decal=gs_texture_create(S,S,GS_RGBA,1,&g,0);
        Points pts{};point(pts,0,.20f,.20f);point(pts,11,.70f,.20f);point(pts,302,.45f,.70f);
        bool first=hs_face_surface_render(surface,pts.data(),468)&&hs_face_surface_uv(surface);
        auto dry=render(fx,surface,input,decal,true,0,0),wet=render(fx,surface,input,decal,true,1,0);
        auto missing=render(fx,surface,input,decal,true,1,0,0),lost=render(fx,surface,input,decal,false,1,0);
        bool shape=first&&wet.size()==bg.size()&&dry==bg&&missing==bg&&lost==bg&&wet!=bg;
        bool alpha=shape,local=shape,move=shape,styles=shape;
        if(shape){
            for(size_t i=0;i<wet.size();i+=4){alpha&=wet[i+3]==128;for(int c=0;c<3;c++)alpha&=wet[i+c]<=128;}
            for(unsigned c=0;c<4;c++)local&=channel(wet,8,8,c)==channel(bg,8,8,c);
            // Original triangle centroid at approximately (115,94). Translate 32 pixels and stretch vertically.
            point(pts,0,.325f,.20f);point(pts,11,.825f,.20f);point(pts,302,.575f,.85f);
            move&=hs_face_surface_render(surface,pts.data(),468);
            auto moved=render(fx,surface,input,decal,true,1,0);
            move&=moved.size()==bg.size()&&moved!=wet;
            if(moved.size()==bg.size())for(unsigned c=0;c<3;c++)move&=std::abs(channel(wet,115,94,c)-channel(moved,147,107,c))<=2;
            move&=hs_face_surface_render(surface,nullptr,0)&&render(fx,surface,input,decal,true,1,0)==bg;
            for(int i=0;i<468;i++)point(pts,i,hs_face_atlas_uv[i][0],hs_face_atlas_uv[i][1]);
            styles&=hs_face_surface_render(surface,pts.data(),468);
            auto one=render(fx,surface,input,decal,true,1,1),two=render(fx,surface,input,decal,true,1,2),three=render(fx,surface,input,decal,true,1,3);
            styles&=one!=bg&&two!=bg&&three!=bg&&one!=two&&two!=three&&one!=three;
            for(size_t i=0;i<gradient.size();i+=4)gradient[i+3]=0;
            gs_texture_destroy(decal);g=gradient.data();decal=gs_texture_create(S,S,GS_RGBA,1,&g,0);
            styles&=render(fx,surface,input,decal,true,1,0)==bg;
        }
        printf("FACE_PAINT shape=%d alpha=%d local=%d deformation=%d styles=%d PASS=%d\n",shape,alpha,local,move,styles,shape&&alpha&&local&&move&&styles);
        pass=shape&&alpha&&local&&move&&styles;gs_texture_destroy(input);gs_texture_destroy(decal);
    }
    if(surface)hs_face_surface_destroy(surface);if(fx)gs_effect_destroy(fx);
    obs_leave_graphics();obs_shutdown();return pass?0:1;
}
