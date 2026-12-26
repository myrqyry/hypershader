// Dedicated dimension-changing Anime4K SDR filter. Two GPU feature
// surfaces are reused between the four trained convolution stages.
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <util/bmem.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace {
constexpr uint64_t Budget = 256ull*1024*1024;
constexpr uint32_t MaxInputDimension = 1920;
constexpr uint64_t MaxInputPixels = 1920ull*1080;
std::atomic<uint64_t> reserved{0};
struct Filter {
    obs_source_t* context;
    gs_effect_t* effect=nullptr;
    gs_texrender_t* capture=nullptr;
    gs_texrender_t* feature[2]{};
    gs_texture_t* zero_features=nullptr;
    std::atomic<float> mix{1};
    uint64_t bytes=0;
    uint32_t width=0,height=0;
    bool warned=false;
};
enum class Eligibility {NoTarget, NoSize, TooLarge, NonSdr, Ready};
struct Extent {uint32_t w,h;Eligibility reason;bool allowed()const{return reason==Eligibility::Ready;}};
Extent extent(Filter* f){
    auto*target=obs_filter_get_target(f->context);
    if(!target)return {0,0,Eligibility::NoTarget};
    auto w=obs_source_get_base_width(target),h=obs_source_get_base_height(target);
    if(!w||!h)return {w,h,Eligibility::NoSize};
    if(w>MaxInputDimension||h>MaxInputDimension||uint64_t(w)*h>MaxInputPixels)
        return {w,h,Eligibility::TooLarge};
    const enum gs_color_space preferred=GS_CS_SRGB;
    if(obs_source_get_color_space(target,1,&preferred)!=GS_CS_SRGB)
        return {w,h,Eligibility::NonSdr};
    return {w,h,Eligibility::Ready};
}
uint32_t getWidth(void* data){auto e=extent(static_cast<Filter*>(data));return e.w*(e.allowed()?2:1);}
uint32_t getHeight(void* data){auto e=extent(static_cast<Filter*>(data));return e.h*(e.allowed()?2:1);}
enum gs_color_space colorSpace(void* data,size_t n,const enum gs_color_space* preferred){
    auto*target=obs_filter_get_target(static_cast<Filter*>(data)->context);
    return target?obs_source_get_color_space(target,n,preferred):GS_CS_SRGB;
}
void releaseTargets(Filter*f){
    if(f->capture)gs_texrender_destroy(f->capture);
    f->capture=nullptr;
    for(auto& t:f->feature){if(t)gs_texrender_destroy(t);t=nullptr;}
    reserved.fetch_sub(f->bytes);f->bytes=0;f->width=f->height=0;
}
bool prepare(Filter*f,uint32_t w,uint32_t h,bool neural){
    uint64_t need=uint64_t(w)*h*(neural?36:4);
    if(f->bytes==need&&f->width==w&&f->height==h&&f->capture)return true;
    releaseTargets(f);
    uint64_t before=reserved.load();
    do {if(before>Budget||need>Budget-before)return false;}
    while(!reserved.compare_exchange_weak(before,before+need));
    f->bytes=need;f->width=w;f->height=h;
    f->capture=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
    if(neural)for(auto& t:f->feature)t=gs_texrender_create(GS_RGBA32F,GS_ZS_NONE);
    if(!f->capture||(neural&&(!f->feature[0]||!f->feature[1]))){releaseTargets(f);return false;}
    return true;
}
void defaults(obs_data_t*d){obs_data_set_default_double(d,"mix",1);}
void update(void* data,obs_data_t*d){
    double value=obs_data_get_double(d,"mix");
    static_cast<Filter*>(data)->mix.store(std::isfinite(value)?float(std::clamp(value,0.,1.)):1.f);
}
obs_properties_t* props(void*data){
    auto*p=obs_properties_create();
    obs_properties_add_float_slider(p,"mix","Neural reconstruction mix",0,1,.01);
    char info[256];
    auto e=data?extent(static_cast<Filter*>(data)):Extent{0,0,Eligibility::NoTarget};
    switch(e.reason){
    case Eligibility::Ready:
        std::snprintf(info,sizeof(info),"Ready: %ux%u SDR sRGB input produces %ux%u output. Mix 0 uses bilinear scaling.",e.w,e.h,e.w*2,e.h*2);break;
    case Eligibility::TooLarge:
        std::snprintf(info,sizeof(info),"Bypassed: %ux%u exceeds the 2.07 MP or 1920-pixel-per-axis limit. Reduce source dimensions.",e.w,e.h);break;
    case Eligibility::NonSdr:
        std::snprintf(info,sizeof(info),"Bypassed: %ux%u requires SDR sRGB input; this source reports a different color space.",e.w,e.h);break;
    case Eligibility::NoSize:
        std::snprintf(info,sizeof(info),"Waiting for source dimensions (%ux%u). Reopen Properties after the source starts.",e.w,e.h);break;
    case Eligibility::NoTarget:
        std::snprintf(info,sizeof(info),"Attach this filter to a source, then reopen Properties to see its eligibility.");break;
    }
    obs_properties_add_text(p,"info",info,OBS_TEXT_INFO);
    return p;
}
void destroy(void* data){
    auto*f=static_cast<Filter*>(data);if(!f)return;
    obs_enter_graphics();releaseTargets(f);
    if(f->zero_features)gs_texture_destroy(f->zero_features);
    if(f->effect)gs_effect_destroy(f->effect);
    obs_leave_graphics();delete f;
}
void* create(obs_data_t*d,obs_source_t*source){
    auto*f=new Filter{source};
    char*path=obs_module_file("effects/anime4k_x2.effect"),*error=nullptr;
    obs_enter_graphics();
    if(path)f->effect=gs_effect_create_from_file(path,&error);
    const uint32_t black=0;const uint8_t*ptr=reinterpret_cast<const uint8_t*>(&black);
    f->zero_features=gs_texture_create(1,1,GS_RGBA,1,&ptr,0);
    obs_leave_graphics();bfree(path);
    if(!f->effect||!f->zero_features){
        blog(LOG_WARNING,"[hypershader] Anime4K x2 effect unavailable: %s",error?error:"texture allocation failed");
        bfree(error);destroy(f);return nullptr;
    }
    bfree(error);update(f,d);return f;
}
bool begin(gs_texrender_t* target,uint32_t w,uint32_t h){
    gs_texrender_reset(target);
    if(!gs_texrender_begin_with_color_space(target,w,h,GS_CS_SRGB))return false;
    gs_projection_push();gs_matrix_push();gs_matrix_identity();
    gs_ortho(0,float(w),0,float(h),-100,100);
    vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);return true;
}
void end(gs_texrender_t*t){gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);}
void scaledFallback(Filter*f,uint32_t w,uint32_t h){
    if(obs_source_process_filter_begin_with_color_space(f->context,GS_RGBA,GS_CS_SRGB,OBS_NO_DIRECT_RENDERING))
        obs_source_process_filter_end(f->context,obs_get_base_effect(OBS_EFFECT_DEFAULT),w*2,h*2);
    else obs_source_skip_video_filter(f->context);
}
void render(void* data,gs_effect_t*){
    auto*f=static_cast<Filter*>(data);auto e=extent(f);
    auto*target=obs_filter_get_target(f->context);
    if(!target||!e.allowed()){releaseTargets(f);obs_source_skip_video_filter(f->context);return;}
    float mix=f->mix.load();
    if(!prepare(f,e.w,e.h,mix>0)){
        mix=0;
        if(!f->warned){blog(LOG_WARNING,"[hypershader] Anime4K x2 GPU surface budget reached; using bilinear");f->warned=true;}
        if(!prepare(f,e.w,e.h,false)){scaledFallback(f,e.w,e.h);return;}
    }else f->warned=false;
    if(!begin(f->capture,e.w,e.h)){scaledFallback(f,e.w,e.h);return;}
    if(obs_source_get_type(target)==OBS_SOURCE_TYPE_FILTER||(obs_source_get_output_flags(target)&OBS_SOURCE_CUSTOM_DRAW))
        obs_source_video_render(target);
    else{
        auto*base=obs_get_base_effect(OBS_EFFECT_DEFAULT);
        while(gs_effect_loop(base,"Draw"))obs_source_video_render(target);
    }
    end(f->capture);
    auto*input=gs_texrender_get_texture(f->capture);
    if(!input){scaledFallback(f,e.w,e.h);return;}
    auto*fx=f->effect;
    auto param=[&](const char*name){return gs_effect_get_param_by_name(fx,name);};
    vec2 size;vec2_set(&size,float(e.w),float(e.h));
    auto*last=f->zero_features;
    const char*techniques[]={"Conv0","Conv1","Conv2","Conv3"};
    if(mix>0){
        for(int i=0;i<4;++i){
            auto*t=f->feature[i%2];
            if(!begin(t,e.w,e.h)){mix=0;break;}
            gs_effect_set_texture(param("image"),input);
            gs_effect_set_texture(param("features"),last);
            gs_effect_set_vec2(param("input_size"),&size);
            gs_blend_state_push();gs_enable_blending(false);
            while(gs_effect_loop(fx,techniques[i]))gs_draw_sprite(input,0,e.w,e.h);
            gs_blend_state_pop();end(t);
            last=gs_texrender_get_texture(t);
            if(!last){last=f->zero_features;mix=0;break;}
        }
    }
    gs_effect_set_texture(param("image"),input);
    gs_effect_set_texture(param("features"),last);
    gs_effect_set_vec2(param("input_size"),&size);
    gs_effect_set_float(param("effect_mix"),mix);
    gs_blend_state_push();gs_enable_blending(true);
    gs_blend_function_separate(GS_BLEND_SRCALPHA,GS_BLEND_INVSRCALPHA,GS_BLEND_ONE,GS_BLEND_INVSRCALPHA);
    while(gs_effect_loop(fx,"Draw"))gs_draw_sprite(input,0,e.w*2,e.h*2);
    gs_blend_state_pop();
}
}
extern "C" void hs_register_anime4k_x2(void){
    obs_source_info info{};
    info.id="hypershader_anime4k_x2";info.type=OBS_SOURCE_TYPE_FILTER;info.output_flags=OBS_SOURCE_VIDEO;
    info.get_name=[](void*){return "hypershader: Anime4K 2x (S)";};
    info.create=create;info.destroy=destroy;info.get_defaults=defaults;info.update=update;info.get_properties=props;
    info.get_width=getWidth;info.get_height=getHeight;info.video_get_color_space=colorSpace;info.video_render=render;
    obs_register_source(&info);
}
