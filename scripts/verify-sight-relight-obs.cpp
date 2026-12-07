#include <obs.h>
#include <graphics/graphics.h>
#include <vector>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <string>
#include <fstream>
constexpr unsigned W=64,H=48;
using Frame=std::vector<uint8_t>;
static gs_texture_t* texture(const Frame& f){
    const uint8_t* p=f.data();return gs_texture_create(W,H,GS_RGBA,1,&p,GS_DYNAMIC);
}
int main(int argc,char** argv){
    if((argc!=2&&argc!=3)||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
    vi.base_width=W;vi.base_height=H;vi.output_width=W;vi.output_height=H;
    vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 3;}
    obs_enter_graphics();gs_set_cull_mode(GS_NEITHER);
    char* err=nullptr;auto* e=gs_effect_create_from_file(argv[1],&err);
    if(err){fprintf(stderr,"%s\n",err);bfree(err);}
    Frame source(W*H*4),depth(W*H*4),matte(W*H*4);
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
        size_t i=4*(y*W+x);
        source[i]=source[i+1]=source[i+2]=100;source[i+3]=y<4?128:255;
        depth[i]=uint8_t(x<W/2?70+x*4:70+(W-1-x)*4);depth[i+3]=255;
        matte[i]=x>=W/2?255:0;matte[i+3]=255;
    }
    auto* input=texture(source);auto* map=texture(depth);auto* mask=texture(matte);
    auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
    auto draw=[&](bool present=true,float x=1.0f,int mode=0,int region=0,bool matte_present=true,float mix=1.f,int debug=0,float gain=1.f,float radius=.8f,float ambient=.4f,float height=.35f,int color=0,float band_center=.5f,float band_width=1.f,float specular=0.f,float fill=0.f,float rim=0.f,float shadow=0.f,float ao=0.f,float bounce=0.f,float reflection=0.f,float roughness=0.f,float reach=32.f,int fillMode=0,float fillX=.8f,float fillRadius=.8f,float fillShadow=0.f,float fillHeight=.35f){
        Frame result;if(!e||!input||!map||!mask||!stage||!target)return result;
        gs_texrender_reset(target);if(!gs_texrender_begin(target,W,H))return result;
        gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,float(W),0,float(H),-100,100);
        gs_blend_state_push();gs_enable_blending(false);
        auto p=[&](const char* name){return gs_effect_get_param_by_name(e,name);};
        auto f=[&](const char* name,float v){if(auto* a=p(name))gs_effect_set_float(a,v);};
        gs_effect_set_texture(p("image"),input);
        if(auto* a=p("hs_sight_depth"))gs_effect_set_texture(a,map);
        if(auto* a=p("hs_segmentation"))gs_effect_set_texture(a,mask);
        struct vec3 size;vec3_set(&size,W,H,float(W)/H);
        if(auto* a=p("hs_resolution"))gs_effect_set_vec3(a,&size);
        f("hs_sight_depth_present",present);f("hs_sight_matte_present",matte_present);
        auto i=[&](const char* name,int v){if(auto* a=p(name))gs_effect_set_int(a,v);};
        auto rgb=[&](const char* name,float r,float g,float b){if(auto* a=p(name)){struct vec3 c;vec3_set(&c,r,g,b);gs_effect_set_vec3(a,&c);}};
        i("reflection_quality",0);i("light_mode",mode);f("light_x",x);f("light_y",.5f);f("light_height",height);
        f("light_radius",radius);f("key_strength",gain);f("ambient",ambient);
        rgb("key_color",1,color?0.15f:1.0f,color?0.1f:1.0f);rgb("fill_color",1,1,1);rgb("rim_color",1,1,1);
        f("fill_strength",fill);i("fill_mode",fillMode);f("fill_x",fillX);f("fill_y",.5f);f("fill_height",fillHeight);f("fill_shadow_strength",fillShadow);f("fill_radius",fillRadius);f("rim_strength",rim);f("specular_strength",specular);f("specular_power",24);
        f("shadow_strength",shadow);f("shadow_radius",24);f("shadow_softness",.035f);f("shadow_bias",.015f);
        f("reflection_strength",reflection);f("reflection_roughness",roughness);f("reflection_reach",reach);f("reflection_thickness",.06f);f("bounce_strength",bounce);f("ao_strength",ao);f("ao_radius",12);f("ao_bias",.015f);
        f("relief",.55f);f("normal_radius",2);f("edge_tolerance",.10f);
        i("region",region);f("depth_center",band_center);f("depth_width",band_width);
        f("effect_mix",mix);i("debug_view",debug);
        while(gs_effect_loop(e,"Draw"))gs_draw_sprite(input,0,W,H);
        gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
        gs_stage_texture(stage,gs_texrender_get_texture(target));
        uint8_t* data=nullptr;uint32_t pitch=0;
        if(gs_stagesurface_map(stage,&data,&pitch)){
            if(pitch>=W*4){result.resize(W*H*4);for(unsigned y=0;y<H;++y)memcpy(result.data()+y*W*4,data+y*pitch,W*4);}
            gs_stagesurface_unmap(stage);
        }return result;
    };
    auto equal=[](const Frame& a,const Frame& b,unsigned x,unsigned y){
        if(a.size()!=W*H*4||b.size()!=a.size())return false;
        size_t i=4*(y*W+x);for(unsigned c=0;c<4;++c)if(std::abs(int(a[i+c])-int(b[i+c]))>1)return false;return true;
    };
    auto pixel=[](const Frame& f,unsigned x,unsigned y,unsigned c=0){
        return f.size()==W*H*4?int(f[(y*W+x)*4+c]):-999;
    };
    auto right=draw(true,1),left=draw(true,0);
    bool direction=pixel(right,48,24)>pixel(right,16,24)+12 &&
        pixel(left,16,24)>pixel(left,48,24)+12;
    bool alpha=true;for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x)
        alpha&=pixel(right,x,y,3)==pixel(source,x,y,3);
    bool absent=draw(false)==source, dry=draw(true,1,0,0,true,0)==source;
    auto normal=draw(true,1,0,0,true,1,1);
    bool normals=pixel(normal,16,24)<115&&pixel(normal,48,24)>140;
    auto colored=draw(true,1,0,0,true,1,0,1,.8f,.4f,.35f,1);
    bool tint=pixel(colored,48,24,0)>pixel(colored,48,24,1)+25 &&
        pixel(colored,48,24,0)>pixel(colored,48,24,2)+25;
    auto filled=draw(true,1,0,0,true,1,0,1,.8f,.4f,.35f,0,.5f,1,0,.7f);
    bool fill=pixel(filled,16,24)>pixel(right,16,24)+20;
    auto independentFill=[&](float x,int mode,float strength,float radius=.8f,float key=0.f){
        return draw(true,1,0,0,true,1,0,key,.8f,.2f,.35f,0,.5f,1,0,strength,0,0,0,0,0,0,32,mode,x,radius);
    };
    auto fillLeft=independentFill(0,1,1),fillRight=independentFill(1,1,1);
    bool independent_direction=pixel(fillLeft,16,24)>pixel(fillRight,16,24)+15&&pixel(fillRight,48,24)>pixel(fillLeft,48,24)+15;
    bool legacy_fill=independentFill(0,0,1)==independentFill(1,0,1);
    bool disabled_fill=independentFill(0,1,0)==independentFill(1,2,0);
    bool independent_alpha=fillLeft.size()==source.size()&&fillRight.size()==source.size();
    if(independent_alpha)for(size_t i=3;i<source.size();i+=4)independent_alpha&=fillLeft[i]==source[i]&&fillRight[i]==source[i];
    auto rimmed=draw(true,1,0,0,true,1,0,1,.8f,.4f,.35f,0,.5f,1,0,0,1);
    bool rim=pixel(rimmed,16,24)>pixel(right,16,24)+2;
    Frame flat=depth;for(size_t j=0;j<flat.size();j+=4)flat[j]=128;
    gs_texture_set_image(map,flat.data(),W*4,false);
    auto pointFill=independentFill(.25f,2,1,.35f);
    bool independent_falloff=pixel(pointFill,16,24)>pixel(pointFill,52,24)+15;
    bool independent_checks=independent_direction&&legacy_fill&&disabled_fill&&independent_alpha&&independent_falloff;
    printf("SIGHT_RELIGHT_FILL direction=%d legacy=%d disabled=%d alpha=%d falloff=%d PASS=%d\n",independent_direction,legacy_fill,disabled_fill,independent_alpha,independent_falloff,independent_checks);
    auto point=draw(true,.25f,1,0,true,1,0,1,.35f);
    bool falloff=pixel(point,16,24)>pixel(point,52,24)+15;
    auto highlight=draw(true,.5f,0,0,true,1,0,1,.8f,.4f,.35f,0,.5f,1,.2f);
    auto no_highlight=draw(true,.5f);
    bool spec=pixel(highlight,32,24)>pixel(no_highlight,32,24)+25;
    auto subject=draw(true,1,0,1);
    auto background=draw(true,1,0,2);
    bool regions=equal(subject,source,12,24)&&!equal(subject,source,52,24)&&
        equal(background,source,52,24)&&!equal(background,source,12,24);
    bool missing_matte=draw(true,1,0,1,false)==source;
    Frame step=depth;for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x)
        step[(y*W+x)*4]=x<W/2?40:220;
    gs_texture_set_image(map,step.data(),W*4,false);
    auto selected=draw(true,.5f,0,0,true,1,0,1,.8f,.4f,.35f,0,.16f,.1f);
    bool band=!equal(selected,source,10,24)&&equal(selected,source,54,24);
    auto edge=draw(true,1,0,0,true,1,1);
    bool edge_protected=std::abs(pixel(edge,31,24)-128)<8&&std::abs(pixel(edge,32,24)-128)<8;
    // Thin foreground bar, otherwise flat far receiver. Light direction
    // must determine the shadow side, not just the distance to the bar.
    Frame bar=depth;
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x)
        bar[(y*W+x)*4]=x>=30&&x<=33?220:40;
    gs_texture_set_image(map,bar.data(),W*4,false);
    auto cast=[&](float x,float shadow,float ao,int debug=0,int mode=0){
        return draw(true,x,mode,0,true,1,debug,1,.8f,.4f,.15f,0,.5f,1,0,0,0,shadow,ao);
    };
    auto right_dry=cast(1,0,0), right_shadow=cast(1,1,0);
    auto left_dry=cast(0,0,0), left_shadow=cast(0,1,0);
    bool shadow_direction=pixel(right_dry,23,24)-pixel(right_shadow,23,24)>20 &&
        equal(right_dry,right_shadow,41,24) &&
        pixel(left_dry,41,24)-pixel(left_shadow,41,24)>20 &&
        equal(left_dry,left_shadow,23,24);
    bool shadow_receiver=equal(right_dry,right_shadow,31,24)&&equal(right_dry,right_shadow,4,24);
    auto point_dry=cast(.42f,0,0,0,1),point_shadow=cast(.42f,1,0,0,1);
    bool point_limit=equal(point_dry,point_shadow,23,24);
    // Separate fill trace: key remains dark, opposing fill remains compatible,
    // and the point trace cannot shadow a receiver from beyond its light.
    auto fillCast=[&](float x,int mode,float shadow,float strength=1.f,int debug=0,float key=0.f){
        return draw(true,.5f,0,0,true,1,debug,key,.8f,.2f,.15f,0,.5f,1,0,strength,0,0,0,0,0,0,32,mode,x,1.1f,shadow,.15f);
    };
    auto fillRDry=fillCast(1,1,0),fillRShadow=fillCast(1,1,1);
    auto fillLDry=fillCast(0,1,0),fillLShadow=fillCast(0,1,1);
    bool fillShadowDirection=pixel(fillRDry,23,24)-pixel(fillRShadow,23,24)>20 &&
        equal(fillRDry,fillRShadow,41,24) &&
        pixel(fillLDry,41,24)-pixel(fillLShadow,41,24)>20 &&
        equal(fillLDry,fillLShadow,23,24);
    bool fillPointLimit=equal(fillCast(.42f,2,0),fillCast(.42f,2,1),23,24);
    bool fillLegacy=fillCast(1,0,0)==fillCast(1,0,1);
    bool fillDisabled=fillCast(1,1,0,0,0,1)==fillCast(1,1,1,0,0,1);
    auto fillPreview=fillCast(1,1,0,0,8);
    bool fillPreviewValid=pixel(fillPreview,23,24)<200&&pixel(fillPreview,41,24)>245;
    bool fillShadowAlpha=fillRShadow.size()==source.size();
    if(fillShadowAlpha)for(size_t j=3;j<source.size();j+=4)fillShadowAlpha&=fillRShadow[j]==source[j];
    bool fillShadowChecks=fillShadowDirection&&fillPointLimit&&fillLegacy&&fillDisabled&&fillPreviewValid&&fillShadowAlpha;
    printf("SIGHT_RELIGHT_FILL_SHADOW direction=%d point_limit=%d legacy=%d disabled=%d preview=%d alpha=%d PASS=%d\n",fillShadowDirection,fillPointLimit,fillLegacy,fillDisabled,fillPreviewValid,fillShadowAlpha,fillShadowChecks);
    auto ao_only=cast(.5f,0,1),ao_dry=cast(.5f,0,0);
    bool ao_local=pixel(ao_dry,26,24)-pixel(ao_only,26,24)>5 &&
        pixel(ao_dry,37,24)-pixel(ao_only,37,24)>5 &&
        equal(ao_dry,ao_only,5,24)&&equal(ao_dry,ao_only,31,24);
    auto shadow_preview=cast(1,1,0,4),ao_preview=cast(.5f,0,1,5);
    bool visibility_previews=pixel(shadow_preview,23,24)<200&&pixel(shadow_preview,41,24)>245 &&
        pixel(ao_preview,26,24)<230&&pixel(ao_preview,5,24)>245;
    bool shadows_alpha=true;
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x)
        shadows_alpha&=pixel(right_shadow,x,y,3)==pixel(source,x,y,3)&&pixel(ao_only,x,y,3)==pixel(source,x,y,3);
    gs_texture_set_image(map,flat.data(),W*4,false);
    bool flat_safe=cast(1,1,1)==cast(1,0,0);
    // A uniformly sloped plane should not self-occlude.
    Frame ramp=depth;
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x)ramp[(y*W+x)*4]=40+x*2;
    gs_texture_set_image(map,ramp.data(),W*4,false);
    auto ramp_dry=cast(1,0,0),ramp_ao=cast(1,0,1);
    bool plane_safe=equal(ramp_dry,ramp_ao,24,24)&&equal(ramp_dry,ramp_ao,40,24);
    bool shadow_checks=shadow_direction&&shadow_receiver&&point_limit&&ao_local&&visibility_previews&&shadows_alpha&&flat_safe&&plane_safe;
    printf("SIGHT_RELIGHT_OCCLUSION direction=%d receiver=%d point_limit=%d ao_local=%d previews=%d alpha=%d flat=%d plane=%d PASS=%d\n",
        shadow_direction,shadow_receiver,point_limit,ao_local,visibility_previews,shadows_alpha,flat_safe,plane_safe,shadow_checks);
    // A raised saturated surface should contribute nearby colored light,
    // not tint a flat plane, a distant pixel, or the back of its own surface.
    Frame emitter=source;
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
        const size_t j=4*(y*W+x);
        if(x>=30&&x<=33){emitter[j]=255;emitter[j+1]=0;emitter[j+2]=0;emitter[j+3]=255;}
    }
    auto bounce_draw=[&](float strength,int preview=0,int region=0,bool present=true,float mix=1.f){
        return draw(present,.5f,0,region,true,mix,preview,0,.8f,.6f,.35f,0,.5f,1,0,0,0,0,0,strength);
    };
    gs_texture_set_image(input,emitter.data(),W*4,false);
    gs_texture_set_image(map,bar.data(),W*4,false);
    auto no_bounce=bounce_draw(0), red_bounce=bounce_draw(1);
    bool bounce_color=pixel(red_bounce,26,24,0)>pixel(no_bounce,26,24,0)+3 &&
        pixel(red_bounce,26,24,1)==pixel(no_bounce,26,24,1);
    bool bounce_local=equal(red_bounce,no_bounce,5,24)&&equal(red_bounce,no_bounce,31,24);
    auto half_bounce=bounce_draw(.5f);
    bool bounce_scale=pixel(half_bounce,26,24,0)>pixel(no_bounce,26,24,0)&&
        pixel(half_bounce,26,24,0)<pixel(red_bounce,26,24,0);
    auto preview_bounce=bounce_draw(0,6);
    bool bounce_preview=pixel(preview_bounce,26,24,0)>pixel(preview_bounce,26,24,1)+3&&
        pixel(preview_bounce,5,24,0)==0;
    bool bounce_region=equal(bounce_draw(1,0,1),bounce_draw(0,0,1),26,24);
    bool bounce_bypass=bounce_draw(1,0,0,false)==emitter&&bounce_draw(1,0,0,true,0)==emitter;
    bool bounce_alpha=red_bounce.size()==emitter.size();
    if(bounce_alpha)for(size_t j=3;j<emitter.size();j+=4)bounce_alpha&=red_bounce[j]==emitter[j];
    gs_texture_set_image(map,flat.data(),W*4,false);
    bool bounce_flat=bounce_draw(1)==bounce_draw(0);
    gs_texture_set_image(map,bar.data(),W*4,false);
    for(unsigned y=0;y<H;++y)for(unsigned x=30;x<=33;++x)emitter[4*(y*W+x)+3]=0;
    gs_texture_set_image(input,emitter.data(),W*4,false);
    auto transparent_dry=bounce_draw(0),transparent_lit=bounce_draw(1);
    // Depth interpolation may still select adjacent opaque neutral pixels.
    // Changing hidden donor RGB must not change any added light, and the
    // exact receiver whose tap lands inside the transparent bar is dry.
    for(unsigned y=0;y<H;++y)for(unsigned x=30;x<=33;++x){
        const size_t j=4*(y*W+x);emitter[j]=0;emitter[j+2]=255;
    }
    gs_texture_set_image(input,emitter.data(),W*4,false);
    auto hidden_blue_dry=bounce_draw(0),hidden_blue_lit=bounce_draw(1);
    bool bounce_transparent=equal(transparent_dry,transparent_lit,26,24)&&
        transparent_lit.size()==hidden_blue_lit.size()&&transparent_lit.size()==transparent_dry.size()&&
        transparent_lit.size()==hidden_blue_dry.size()&&transparent_lit.size()==source.size();
    if(bounce_transparent)for(size_t j=0;j<transparent_lit.size();++j)
        bounce_transparent &= (int(transparent_lit[j])-int(transparent_dry[j]))==
            (int(hidden_blue_lit[j])-int(hidden_blue_dry[j]));
    bool bounce_checks=bounce_color&&bounce_local&&bounce_scale&&bounce_preview&&bounce_region&&bounce_bypass&&bounce_alpha&&bounce_flat&&bounce_transparent;
    printf("SIGHT_RELIGHT_BOUNCE color=%d local=%d scale=%d preview=%d region=%d bypass=%d alpha=%d flat=%d transparent=%d PASS=%d\n",
        bounce_color,bounce_local,bounce_scale,bounce_preview,bounce_region,bounce_bypass,bounce_alpha,bounce_flat,bounce_transparent,bounce_checks);
    Frame mirror=source,geometry=flat;
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
        size_t j=4*(y*W+x);
        mirror[j]=mirror[j+1]=mirror[j+2]=uint8_t(70+(y*13+x*7)%21);mirror[j+3]=255;
        geometry[j]=uint8_t(x<16?110:x<=24?110-(x-16)*7:54);
        if(x>=30&&x<=36){geometry[j]=220;mirror[j]=uint8_t(210+(y*11)%41);mirror[j+1]=10;mirror[j+2]=10;}
    }
    gs_texture_set_image(input,mirror.data(),W*4,false);
    gs_texture_set_image(map,geometry.data(),W*4,false);
    auto reflect_draw=[&](float strength,float rough=0.f,float reach=32.f,int preview=0,bool present=true,float mix=1.f){
        return draw(present,.5f,0,0,true,mix,preview,0,.8f,1.f,.35f,0,.5f,1,0,0,0,0,0,0,strength,rough,reach);
    };
    auto reflect_dry=reflect_draw(0),reflected=reflect_draw(1);
    bool reflection_hit=pixel(reflected,20,24,0)>pixel(reflect_dry,20,24,0)+5&&
        pixel(reflected,20,24,1)<pixel(reflect_dry,20,24,1);
    bool reflection_miss=equal(reflected,reflect_dry,5,24)&&equal(reflected,reflect_dry,49,24);
    bool reflection_range=equal(reflect_draw(1,0,4),reflect_dry,20,24);
    auto rough=reflect_draw(1,1);
    bool reflection_rough=pixel(rough,20,24,0)<pixel(reflected,20,24,0);
    auto confidence=reflect_draw(0,0,32,7);
    bool reflection_preview=pixel(confidence,20,24)>10&&pixel(confidence,5,24)==0;
    bool reflection_bypass=reflect_draw(1,0,32,0,false)==mirror&&reflect_draw(1,0,32,0,true,0)==mirror;
    bool reflection_alpha=reflected.size()==mirror.size();
    if(reflection_alpha)for(size_t j=3;j<mirror.size();j+=4)reflection_alpha &= reflected[j]==mirror[j];
    gs_texture_set_image(map,flat.data(),W*4,false);
    bool reflection_flat=reflect_draw(1)==reflect_draw(0);
    // Reverse the geometry and colour together; the reflected direction
    // must reverse, not stay attached to a fixed screen-space offset.
    Frame reversed=mirror,reversed_depth=geometry;
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
        size_t j=4*(y*W+x),k=4*(y*W+W-1-x);
        std::copy_n(mirror.data()+k,4,reversed.data()+j);
        std::copy_n(geometry.data()+k,4,reversed_depth.data()+j);
    }
    gs_texture_set_image(input,reversed.data(),W*4,false);
    gs_texture_set_image(map,reversed_depth.data(),W*4,false);
    auto reversed_dry=reflect_draw(0),reversed_hit=reflect_draw(1);
    bool reflection_direction=pixel(reversed_hit,W-1-20,24,0)>pixel(reversed_dry,W-1-20,24,0)+5;
    Frame hidden=mirror;
    for(unsigned y=0;y<H;++y)for(unsigned x=30;x<=36;++x)hidden[4*(y*W+x)+3]=0;
    gs_texture_set_image(input,hidden.data(),W*4,false);
    gs_texture_set_image(map,geometry.data(),W*4,false);
    bool reflection_transparent=equal(reflect_draw(1),reflect_draw(0),20,24);
    // Move the same hit toward and then beyond the screen boundary.
    auto shifted_confidence=[&](unsigned shift){
        Frame shifted=mirror,z=flat;
        for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
            size_t j=4*(y*W+x);
            if(x>=shift){
                size_t k=4*(y*W+x-shift);
                std::copy_n(mirror.data()+k,4,shifted.data()+j);
                std::copy_n(geometry.data()+k,4,z.data()+j);
            }
        }
        gs_texture_set_image(input,shifted.data(),W*4,false);
        gs_texture_set_image(map,z.data(),W*4,false);
        return reflect_draw(0,0,32,7);
    };
    auto boundary=shifted_confidence(32),outside=shifted_confidence(36);
    bool reflection_boundary=pixel(boundary,52,24)>0&&pixel(boundary,52,24)<pixel(confidence,20,24)&&pixel(outside,56,24)==0;
    printf("SIGHT_RELIGHT_REFLECT_BOUNDARY fade=%d interior=%d near=%d outside=%d\n",reflection_boundary,pixel(confidence,20,24),pixel(boundary,52,24),pixel(outside,56,24));
    bool reflection_checks=reflection_hit&&reflection_miss&&reflection_range&&reflection_rough&&reflection_preview&&reflection_bypass&&reflection_alpha&&reflection_flat&&reflection_direction&&reflection_transparent&&reflection_boundary;
    printf("SIGHT_RELIGHT_REFLECT_EXTRA direction=%d transparent=%d\n",reflection_direction,reflection_transparent);
    printf("SIGHT_RELIGHT_REFLECT hit=%d miss=%d range=%d rough=%d preview=%d bypass=%d alpha=%d flat=%d PASS=%d\n",
        reflection_hit,reflection_miss,reflection_range,reflection_rough,reflection_preview,reflection_bypass,reflection_alpha,reflection_flat,reflection_checks);
    bool sequence_ok=true;
    if(argc==3){
        // Optional offline measurement fixture. The same translated RGB/depth
        // inputs are used for both renders; only occlusion is toggled.
        auto save=[&](const Frame& f,const std::string& file){
            if(f.size()!=W*H*4)return false;
            std::ofstream out(file,std::ios::binary);
            out<<"P6\n"<<W<<" "<<H<<"\n255\n";
            for(size_t j=0;j<f.size();j+=4)
                out.write(reinterpret_cast<const char*>(f.data()+j),3);
            return bool(out);
        };
        const int offsets[]={0,2,4,4,2,0};
        const std::string bounce_dir=std::string(argv[2])+"/bounce";
        std::ofstream motion(std::string(argv[2])+"/offsets.json");
        motion<<"[";
        for(unsigned k=0;k<sizeof(offsets)/sizeof(offsets[0]);++k){
            Frame rgb=source,z=flat;
            for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
                const int sx=(int(x)-offsets[k]+int(W))%int(W);
                const size_t j=4*(y*W+x);
                const unsigned hash=(unsigned(sx)*73856093u)^(y*19349663u);
                rgb[j]=rgb[j+1]=rgb[j+2]=uint8_t(90+(hash%41));rgb[j+3]=255;
                z[j]=(sx>=29&&sx<=32&&y>=16&&y<=31)?220:40;
            }
            gs_texture_set_image(input,rgb.data(),W*4,false);
            gs_texture_set_image(map,z.data(),W*4,false);
            auto before=cast(1,0,0),after=cast(1,1,1);
            const std::string suffix="_"+std::to_string(k)+".ppm";
            sequence_ok &= save(before,std::string(argv[2])+"/before"+suffix);
            sequence_ok &= save(after,std::string(argv[2])+"/after"+suffix);
            for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
                const size_t j=4*(y*W+x);
                if(z[j]==220){rgb[j]=255;rgb[j+1]=rgb[j+2]=0;}
            }
            gs_texture_set_image(input,rgb.data(),W*4,false);
            sequence_ok &= save(bounce_draw(0),bounce_dir+"/before"+suffix);
            sequence_ok &= save(bounce_draw(1),bounce_dir+"/after"+suffix);
            Frame translated=mirror,translated_depth=geometry;
            for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
                size_t j=4*(y*W+x),src=4*(y*W+(x+W-offsets[k])%W);
                std::copy_n(mirror.data()+src,4,translated.data()+j);
                std::copy_n(geometry.data()+src,4,translated_depth.data()+j);
            }
            gs_texture_set_image(input,translated.data(),W*4,false);
            gs_texture_set_image(map,translated_depth.data(),W*4,false);
            const std::string reflection_dir=std::string(argv[2])+"/reflection";
            sequence_ok &= save(reflect_draw(0),reflection_dir+"/before"+suffix);
            sequence_ok &= save(reflect_draw(1),reflection_dir+"/after"+suffix);
            if(k)motion<<",";
            motion<<"[0,"<<offsets[k]<<"]";
        }
        motion<<"]\n";
        motion.close();
        sequence_ok &= bool(motion);
        printf("SIGHT_RELIGHT_PAIRED_SEQUENCE PASS=%d\n",sequence_ok);
    }
    gs_stagesurface_destroy(stage);gs_texrender_destroy(target);
    gs_texture_destroy(mask);gs_texture_destroy(map);gs_texture_destroy(input);if(e)gs_effect_destroy(e);
    obs_leave_graphics();obs_shutdown();
    bool pass=fillShadowChecks&&independent_checks&&direction&&alpha&&absent&&dry&&normals&&falloff&&regions&&missing_matte&&edge_protected&&tint&&fill&&rim&&spec&&band&&shadow_checks&&bounce_checks&&reflection_checks&&sequence_ok;
    printf("SIGHT_RELIGHT_GPU direction=%d alpha=%d absent=%d dry=%d normals=%d falloff=%d regions=%d missing_matte=%d edge=%d tint=%d fill=%d rim=%d spec=%d band=%d PASS=%d\n",
        direction,alpha,absent,dry,normals,falloff,regions,missing_matte,edge_protected,tint,fill,rim,spec,band,pass);
    return pass?0:1;
}
