// Actual libobs shader draws tracked 3D accessory silhouettes and expression gates.
#include <obs.h>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
constexpr unsigned S=256;
using Frame=std::vector<uint8_t>;
using Points=std::array<float,468*4>;
static Points fixture(float roll=0,float yaw=0,bool opened=false,bool valid=true){
    Points pts{};
    auto put=[&](int i,float x,float y,float z=0){
        const float X=x*cos(yaw)+z*sin(yaw),Z=-x*sin(yaw)+z*cos(yaw);
        pts[i*4]=.5f+X*cos(roll)-y*sin(roll);pts[i*4+1]=.52f+X*sin(roll)+y*cos(roll);
        pts[i*4+2]=Z;pts[i*4+3]=valid?1:0;
    };
    put(33,-.15f,-.055f);put(263,.15f,-.055f);
    put(10,0,-.23f);put(152,0,.22f);
    put(61,-.075f,.09f);put(291,.075f,.09f);
    put(13,0,.09f-(opened?.04f:0));put(14,0,.09f+(opened?.04f:0));
    return pts;
}
static Frame render(gs_effect_t* fx,const Points& pts,bool present,int style,int trigger=0,float time=0,float strength=1,bool textureBound=true){
    Frame bg(S*S*4);
    for(size_t i=0;i<bg.size();i+=4){bg[i]=30;bg[i+1]=40;bg[i+2]=50;bg[i+3]=128;}
    const uint8_t*p=bg.data(),*l=(const uint8_t*)pts.data();
    std::array<uint8_t,16*16*4> sticker{};
    for(unsigned y=0;y<16;y++)for(unsigned x=0;x<16;x++){auto i=(y*16+x)*4;sticker[i]=240;sticker[i+1]=uint8_t(y*15);sticker[i+2]=10;sticker[i+3]=(x>=2&&x<14&&y>=2&&y<14)?180:0;}
    const uint8_t* art=sticker.data();auto*texture=gs_texture_create(16,16,GS_RGBA,1,&art,0);
    auto*input=gs_texture_create(S,S,GS_RGBA,1,&p,0);auto*landmarks=gs_texture_create(468,1,GS_RGBA32F,1,&l,0);
    auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(S,S,GS_RGBA);Frame out;
    if(input&&landmarks&&rt&&stage&&gs_texrender_begin(rt,S,S)){
        vec4 zero{};gs_clear(GS_CLEAR_COLOR,&zero,0,0);gs_blend_state_push();gs_enable_blending(false);gs_set_cull_mode(GS_NEITHER);
        gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,S,0,S,-100,100);
        auto tex=[&](const char*n,gs_texture_t*t){if(auto*q=gs_effect_get_param_by_name(fx,n))gs_effect_set_texture(q,t);};
        auto val=[&](const char*n,float v){if(auto*q=gs_effect_get_param_by_name(fx,n))gs_effect_set_float(q,v);};
        auto integer=[&](const char*n,int v){if(auto*q=gs_effect_get_param_by_name(fx,n))gs_effect_set_int(q,v);};
        tex("image",input);tex("hs_landmarks",landmarks);tex("accessory_texture",texture);
        vec4 texSize;vec4_set(&texSize,textureBound?16:0,textureBound?16:0,1,0);if(auto*q=gs_effect_get_param_by_name(fx,"accessory_texture_resolution"))gs_effect_set_vec4(q,&texSize);val("hs_face_present",present?1:0);val("hs_time",time);val("strength",strength);val("size",1);val("offset_y",0);val("offset_x",0);val("expression_threshold",.2f);integer("style",style);integer("trigger",trigger);
        vec3 res;vec3_set(&res,S,S,1);if(auto*q=gs_effect_get_param_by_name(fx,"hs_resolution"))gs_effect_set_vec3(q,&res);
        vec4 color;vec4_set(&color,.8,.3,1,1);if(auto*q=gs_effect_get_param_by_name(fx,"accessory_color"))gs_effect_set_vec4(q,&color);
        while(gs_effect_loop(fx,"Draw"))gs_draw_sprite(nullptr,0,S,S);
        gs_matrix_pop();gs_projection_pop();gs_blend_state_pop();gs_texrender_end(rt);
        gs_stage_texture(stage,gs_texrender_get_texture(rt));uint8_t*d=nullptr;uint32_t pitch=0;
        if(gs_stagesurface_map(stage,&d,&pitch)){out.resize(S*S*4);for(unsigned y=0;y<S;y++)memcpy(out.data()+y*S*4,d+y*pitch,S*4);gs_stagesurface_unmap(stage);}
    }
    if(texture)gs_texture_destroy(texture);if(input)gs_texture_destroy(input);if(landmarks)gs_texture_destroy(landmarks);if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);
    for(size_t i=0;i<out.size();i+=4)for(int c=0;c<3;c++)out[i+c]=(uint8_t)std::lround(out[i+c]*out[i+3]/255.f);
    return out;
}
static size_t diff(const Frame&a,const Frame&b){if(a.size()!=b.size()||a.empty())return 0;size_t k=0;for(size_t i=0;i<a.size();++i)k+=std::abs(int(a[i])-int(b[i]))>2;return k;}
int main(int argc,char**argv){
    if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.base_height=v.output_width=v.output_height=S;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
    obs_enter_graphics();char*err=nullptr;auto*fx=gs_effect_create_from_file(argv[1],&err);
    if(err){fprintf(stderr,"%s\n",err);bfree(err);}bool pass=false;
    if(fx){
        auto p=fixture();auto dry=render(fx,p,true,0,0,0,0),gone=render(fx,p,false,0),bad=render(fx,fixture(0,0,false,false),true,0);
        auto glasses=render(fx,p,true,0),horns=render(fx,p,true,1),halo=render(fx,p,true,2),sparks=render(fx,p,true,3),hat=render(fx,p,true,4);
        bool bypass=dry.size()==S*S*4&&dry==gone&&dry==bad&&dry[0]==30&&dry[3]==128;
        bool styles=diff(dry,glasses)>100&&diff(dry,horns)>100&&diff(dry,halo)>100&&diff(dry,sparks)>20&&diff(glasses,horns)>100&&diff(horns,halo)>100&&diff(dry,hat)>100&&diff(hat,sparks)>100;
        size_t distinctShape=0;if(hat.size()==sparks.size())for(size_t i=3;i<hat.size();i+=4)distinctShape+=(hat[i]>128)!=(sparks[i]>128);styles&=distinctShape>100;
        bool orientation=diff(glasses,render(fx,fixture(.45,0),true,0))>100&&diff(glasses,render(fx,fixture(0,.5),true,0))>100;
        bool expression=render(fx,p,true,3,1)==dry&&diff(dry,render(fx,fixture(0,0,true),true,3,1))>20;
        bool motion=diff(sparks,render(fx,p,true,3,0,.7f))>20;
        auto sticker=render(fx,p,true,5);
        bool custom=diff(dry,sticker)>100&&diff(sticker,render(fx,fixture(.45,.4),true,5))>100&&render(fx,p,true,5,0,0,1,false)==dry;
        bool alpha=styles,local=styles;
        for(auto*f:{&glasses,&horns,&halo,&sparks,&hat,&sticker})if(f->size()==dry.size()){
            for(size_t i=0;i<f->size();i+=4){alpha&=(*f)[i+3]>=128;for(int c=0;c<3;c++)alpha&=(*f)[i+c]<=(*f)[i+3];}
            for(int c=0;c<4;c++)local&=(*f)[c]==dry[c];
        }else alpha=local=false;
        pass=bypass&&styles&&orientation&&expression&&motion&&alpha&&local&&custom;
        printf("FACE_ACCESSORIES bypass=%d styles=%d roll_yaw=%d expression=%d animation=%d alpha=%d local=%d custom=%d PASS=%d\n",bypass,styles,orientation,expression,motion,alpha,local,custom,pass);
        gs_effect_destroy(fx);
    }
    obs_leave_graphics();obs_shutdown();return pass?0:1;
}
