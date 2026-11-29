// Qualification probe: use only exported libobs graphics APIs to reflect
// the compiled uniforms of individual techniques, including helper calls.
#include <obs.h>
#include <graphics/graphics.h>
#include <cstdio>
#include <set>
#include <string>
#include <initializer_list>
static const char shader[] = R"FX(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform texture2d hs_pass_static;
uniform texture2d hs_pass_state_previous;
uniform float amount;
uniform float hs_time;
uniform float vertex_offset;
sampler_state samplePoint { Filter=Point; AddressU=Clamp; AddressV=Clamp; };
struct VertData {float4 pos:POSITION;float2 uv:TEXCOORD0;};
VertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1),ViewProj);return v;}
VertData VSAnimated(VertData v){v.pos.x+=vertex_offset;return VS(v);}
float4 helper(float2 uv){return image.Sample(samplePoint,uv)*amount;}
float4 staticPS(VertData v):TARGET {return helper(v.uv);}
float4 statePS(VertData v):TARGET {
 return hs_pass_static.Sample(samplePoint,v.uv)+
        hs_pass_state_previous.Sample(samplePoint,v.uv)*frac(hs_time);
}
float4 finalPS(VertData v):TARGET {return hs_pass_static.Sample(samplePoint,v.uv);}
technique Pass_static {pass {vertex_shader=VS(v);pixel_shader=staticPS(v);}}
technique Pass_state {pass {vertex_shader=VSAnimated(v);pixel_shader=statePS(v);}}
technique Draw {pass {vertex_shader=VS(v);pixel_shader=finalPS(v);}}
)FX";
using Names=std::set<std::string>;
static bool collect(gs_shader_t*shader,Names&out){
    if(!shader)return false;
    const int count=gs_shader_get_num_params(shader);
    if(count<0||count>256)return false;
    for(int i=0;i<count;++i){
        auto*p=gs_shader_get_param_by_idx(shader,unsigned(i));
        if(!p)return false;
        gs_shader_param_info info{};gs_shader_get_param_info(p,&info);
        if(!info.name||!*info.name)return false;
        out.emplace(info.name);
    }
    return true;
}
static bool inspect(gs_effect_t*effect,const char*name,Names&out){
    if(gs_get_effect()||gs_get_vertex_shader()||gs_get_pixel_shader())return false;
    auto*technique=gs_effect_get_technique(effect,name);
    if(!technique)return false;
    const auto count=gs_technique_begin(technique);
    bool ok=count>0&&count<=16;
    for(size_t i=0;ok&&i<count;++i){
        if(!gs_technique_begin_pass(technique,i)){ok=false;break;}
        ok=collect(gs_get_vertex_shader(),out)&&collect(gs_get_pixel_shader(),out);
        gs_technique_end_pass(technique);
    }
    gs_technique_end(technique);
    return ok&&!gs_get_effect()&&!gs_get_vertex_shader()&&!gs_get_pixel_shader();
}
int main(){
    if(!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_video_info info{};info.graphics_module="libobs-opengl";info.fps_num=30;info.fps_den=1;
    info.base_width=64;info.base_height=64;info.output_width=64;info.output_height=64;
    info.output_format=VIDEO_FORMAT_RGBA;
    if(obs_reset_video(&info)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 3;}
    obs_enter_graphics();
    char*error=nullptr;auto*fx=gs_effect_create(shader,"pass-dependency-probe.effect",&error);
    bool ok=fx!=nullptr;
    if(fx){
        const struct {const char*name;Names expected;} tests[]={
            {"Pass_static",{"ViewProj","image","amount"}},
            {"Pass_state",{"ViewProj","vertex_offset","hs_pass_static","hs_pass_state_previous","hs_time"}},
            {"Draw",{"ViewProj","hs_pass_static"}}
        };
        for(const auto&test:tests){
            Names actual;
            bool match=inspect(fx,test.name,actual)&&actual==test.expected;
            std::printf("PASS_DEPENDENCIES technique=%s match=%d names=",test.name,int(match));
            for(const auto&name:actual)std::printf("%s,",name.c_str());
            std::puts("");ok &= match;
        }
        gs_effect_destroy(fx);
    }
    if(error){std::fprintf(stderr,"%s\n",error);bfree(error);}
    obs_leave_graphics();obs_shutdown();
    std::printf("PASS_DEPENDENCIES_OK=%d\n",int(ok));return ok?0:1;
}
