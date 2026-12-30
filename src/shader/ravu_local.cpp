// SPDX-License-Identifier: GPL-2.0-or-later
// Generic native host for explicitly prepared local RAVU assets. No
// upstream shader/weights are compiled into or distributed with this module.
#include "hs_pressure_bus.h"
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec2.h>
#include <util/bmem.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <string>
#include <vector>

namespace {
struct Filter {
    obs_source_t *context;
    gs_effect_t *effect=nullptr;
    gs_texture_t *weights=nullptr,*antiring=nullptr;
    uint64_t lut_bytes=0;
    std::atomic<int> scale100{150};
    std::atomic<float> mix{1.f};
};
struct Extent{uint32_t w,h,outW,outH;bool allowed;};
Extent extent(Filter*f){
    auto *target=obs_filter_get_target(f->context);
    if(!target)return {0,0,0,0,false};
    const uint32_t w=obs_source_get_base_width(target),h=obs_source_get_base_height(target);
    const enum gs_color_space preferred=GS_CS_SRGB;
    const bool allowed=w&&h&&w<=1920&&h<=1080&&obs_source_get_color_space(target,1,&preferred)==GS_CS_SRGB;
    const auto scale=f->scale100.load();
    return {w,h,allowed?(w*scale+50)/100:w,allowed?(h*scale+50)/100:h,allowed};
}
uint32_t width(void*p){return extent(static_cast<Filter*>(p)).outW;}
uint32_t height(void*p){return extent(static_cast<Filter*>(p)).outH;}
enum gs_color_space colorSpace(void*p,size_t n,const enum gs_color_space*preferred){
    auto*target=obs_filter_get_target(static_cast<Filter*>(p)->context);
    return target?obs_source_get_color_space(target,n,preferred):GS_CS_SRGB;
}
void defaults(obs_data_t*d){obs_data_set_default_double(d,"scale",1.5);obs_data_set_default_double(d,"mix",1);}
void update(void*p,obs_data_t*d){
    auto*f=static_cast<Filter*>(p);
    double scale=obs_data_get_double(d,"scale"),mix=obs_data_get_double(d,"mix");
    f->scale100.store(std::isfinite(scale)?int(std::lround(std::clamp(scale,1.25,2.)*100)):150);
    f->mix.store(std::isfinite(mix)?float(std::clamp(mix,0.,1.)):1.f);
}
std::vector<uint8_t> readExact(const std::string&path,size_t size){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f||f.tellg()!=static_cast<std::streamoff>(size))return {};
    std::vector<uint8_t> bytes(size);
    f.seekg(0);if(!f.read(reinterpret_cast<char*>(bytes.data()),size))return {};
    return bytes;
}
void release(Filter*f){
    if(f->effect)gs_effect_destroy(f->effect);
    if(f->weights)gs_texture_destroy(f->weights);
    if(f->antiring)gs_texture_destroy(f->antiring);
    if(f->lut_bytes){
        hs_bus_reserve_sub(hs_pressure_bus_global(),f->lut_bytes);
        f->lut_bytes=0;
    }
    f->effect=nullptr;f->weights=f->antiring=nullptr;
}
void destroy(void*p){
    auto*f=static_cast<Filter*>(p);obs_enter_graphics();release(f);obs_leave_graphics();delete f;
}
void*create(obs_data_t*d,obs_source_t*source){
    auto*f=new Filter{source};update(f,d);
    char*config=obs_module_config_path("ravu-zoom-rgb");
    if(!config)return f;
    std::string dir(config);bfree(config);
    auto weights=readExact(dir+"/weights.rgba16f",45*2592*8);
    auto antiring=readExact(dir+"/antiring.rgba16f",18*2592*8);
    // Read only during source creation. Never perform file I/O on draws.
    std::ifstream shader(dir+"/ravu.effect",std::ios::binary|std::ios::ate);
    if(weights.empty()||antiring.empty()||!shader||shader.tellg()<=0||shader.tellg()>65536)return f;
    std::string code(static_cast<size_t>(shader.tellg()),'\0');
    shader.seekg(0);if(!shader.read(code.data(),code.size())||code.find('\0')!=std::string::npos)return f;
    char*error=nullptr;
    obs_enter_graphics();
    f->effect=gs_effect_create(code.c_str(),"local-ravu.effect",&error);
    if(f->effect){
        const uint8_t*w=weights.data(),*a=antiring.data();
        f->weights=gs_texture_create(45,2592,GS_RGBA16F,1,&w,0);
        f->antiring=gs_texture_create(18,2592,GS_RGBA16F,1,&a,0);
        for(const char*name:{"image","input_size","effect_mix","ravu_zoom_lut3","ravu_zoom_lut3_ar"})
            if(!gs_effect_get_param_by_name(f->effect,name)){release(f);break;}
    }
    if(!f->effect||!f->weights||!f->antiring){release(f);blog(LOG_WARNING,"[hypershader] Local RAVU unavailable; using bilinear: %s",error?error:"invalid assets");}
    else{
        const uint64_t bytes=uint64_t(weights.size()+antiring.size());
        hs_bus_reserve_add(hs_pressure_bus_global(),bytes);
        f->lut_bytes=bytes;
    }
    obs_leave_graphics();bfree(error);
    return f;
}
obs_properties_t*props(void*p){
    auto*f=static_cast<Filter*>(p);auto*r=obs_properties_create();
    obs_properties_add_float_slider(r,"scale","Scale",1.25,2.,.05);
    obs_properties_add_float_slider(r,"mix","RAVU reconstruction mix",0.,1.,.01);
    obs_properties_add_text(r,"status",f&&f->effect?"Local RAVU assets loaded. SDR input up to 1920 x 1080.":"Local RAVU assets unavailable; using bilinear. Prepare the local module config directory and recreate the filter.",OBS_TEXT_INFO);
    return r;
}
void render(void*p,gs_effect_t*){
    auto*f=static_cast<Filter*>(p);const auto e=extent(f);
    if(!e.allowed){obs_source_skip_video_filter(f->context);return;}
    if(!obs_source_process_filter_begin_with_color_space(f->context,GS_RGBA,GS_CS_SRGB,OBS_NO_DIRECT_RENDERING))return;
    auto*fx=f->effect;const float mix=f->mix.load();
    if(!fx){
        obs_source_process_filter_end(f->context,obs_get_base_effect(OBS_EFFECT_DEFAULT),e.outW,e.outH);
        return;
    }
    vec2 size;vec2_set(&size,float(e.w),float(e.h));
    gs_effect_set_vec2(gs_effect_get_param_by_name(fx,"input_size"),&size);
    gs_effect_set_float(gs_effect_get_param_by_name(fx,"effect_mix"),mix);
    gs_effect_set_texture(gs_effect_get_param_by_name(fx,"ravu_zoom_lut3"),f->weights);
    gs_effect_set_texture(gs_effect_get_param_by_name(fx,"ravu_zoom_lut3_ar"),f->antiring);
    obs_source_process_filter_end(f->context,fx,e.outW,e.outH);
}
}
extern "C" void hs_register_ravu_local(void){
    obs_source_info si{};
    si.id="hypershader_ravu_local";si.type=OBS_SOURCE_TYPE_FILTER;si.output_flags=OBS_SOURCE_VIDEO;
    si.get_name=[](void*){return "hypershader: Local RAVU-Zoom (RGB)";};
    si.create=create;si.destroy=destroy;si.get_defaults=defaults;si.update=update;si.get_properties=props;
    si.get_width=width;si.get_height=height;si.video_get_color_space=colorSpace;si.video_render=render;
    obs_register_source(&si);
}
