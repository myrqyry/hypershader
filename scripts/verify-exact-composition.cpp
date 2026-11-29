// Real HyperShaderFX async filter test: native shader loading, property
// controls, bright moving frames, halo generation and shader bypass.
// No plugin mocks or fabricated image results.
#include <obs.h>
#include "../src/interop/renderloom_revision_v1.h"
#include <atomic>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/platform.h>
#include <vector>
#include <cstdio>
#include <string>
#include <thread>
#include <chrono>
#include <iostream>
#include <cstring>
using namespace std::chrono_literals;
constexpr unsigned W=240,H=136;
using Frame=std::vector<uint8_t>;
struct TestSource {gs_texture_t* texture=nullptr;uint64_t revision=1;int x=10;};
std::atomic<int> requested{10};
std::atomic<bool> available{true};
std::atomic<unsigned> draws{0};
TestSource* active=nullptr;
Frame make_frame(int x) {
 Frame pixels(W*H*4,0);
 for(unsigned y=0;y<H;++y)for(unsigned z=0;z<W;++z) {
  size_t i=4*(y*W+z);
  bool bright=z>=unsigned(x)&&z<unsigned(x+15)&&y>=58&&y<73;
  pixels[i]=bright?250:12;
  pixels[i+1]=bright?244:12;
  pixels[i+2]=bright?222:12;
  pixels[i+3]=255;
 }
 return pixels;
}
const char* source_name(void*){return "Bright moving video fixture";}
uint32_t source_width(void*){return W;}
uint32_t source_height(void*){return H;}
void* source_create(obs_data_t*,obs_source_t* owner){
 auto* s=new TestSource;
 auto frame=make_frame(10);
 const uint8_t* pixels=frame.data();
 obs_enter_graphics();
 s->texture=gs_texture_create(W,H,GS_RGBA,1,&pixels,GS_DYNAMIC);
 obs_leave_graphics();
 proc_handler_add(obs_source_get_proc_handler(owner),RENDERLOOM_REVISION_DECL_V1,[](void* ctx,calldata_t*a){
  auto*p=(renderloom_revision_provider_v1*)calldata_ptr(a,"provider");
  if(p&&p->size==sizeof(*p)&&p->abi==RENDERLOOM_REVISION_ABI_V1){
   p->context=ctx;p->read=[](void*ctx,uint64_t*g,uint64_t*r)->int{
    if(!available)return 0;*g=1;*r=((TestSource*)ctx)->revision;return 1;
   };
  }
 },s);
 active=s;return s;
}
void source_destroy(void* data){
 auto* s=(TestSource*)data;
 obs_enter_graphics();
 if(s->texture)gs_texture_destroy(s->texture);
 obs_leave_graphics();active=nullptr;delete s;
}
void source_tick(void*data,float){
 auto*s=(TestSource*)data;int x=requested.load();if(x==s->x)return;
 auto frame=make_frame(x);
 obs_enter_graphics();
 gs_texture_set_image(s->texture,frame.data(),W*4,false);s->x=x;++s->revision;
 obs_leave_graphics();
}
void source_render(void* data,gs_effect_t*){
 ++draws;
 auto* s=(TestSource*)data;
 if(!s->texture)return;
 if(std::getenv("HYPER_EXACT_CUSTOM")){
  auto*base=obs_get_base_effect(OBS_EFFECT_DEFAULT);
  while(gs_effect_loop(base,"Draw"))obs_source_draw(s->texture,0,0,W,H,false);
 }else obs_source_draw(s->texture,0,0,W,H,false);
}
obs_source_info source_info{
 .id="hyper_halation_test_source",
 .type=OBS_SOURCE_TYPE_INPUT,
 .output_flags=OBS_SOURCE_VIDEO,
 .get_name=source_name,
 .create=source_create,
 .destroy=source_destroy,
 .get_width=source_width,
 .get_height=source_height,
 .video_tick=source_tick,
 .video_render=source_render,
};
Frame render(obs_source_t* source) {
 Frame frame;
 obs_enter_graphics();
 auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(target&&stage&&gs_texrender_begin(target,W,H)){
  gs_projection_push();gs_matrix_push();gs_matrix_identity();
  gs_ortho(0,float(W),0,float(H),-100,100);
  obs_source_video_render(source);
  gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
  if(auto* texture=gs_texrender_get_texture(target)){
   gs_stage_texture(stage,texture);
   uint8_t* data=nullptr;uint32_t pitch=0;
   if(gs_stagesurface_map(stage,&data,&pitch)){
    frame.resize(W*H*4);
    for(unsigned y=0;y<H;y++)std::memcpy(frame.data()+y*W*4,data+y*pitch,W*4);
    gs_stagesurface_unmap(stage);
   }
  }
 }
 if(stage)gs_stagesurface_destroy(stage);
 if(target)gs_texrender_destroy(target);
 obs_leave_graphics();
 return frame;
}
size_t diff(const Frame& a,const Frame& b) {
 if(a.size()!=b.size())return size_t(-1);
 size_t total=0;
 for(size_t i=0;i<a.size();i+=4)
  for(int k=0;k<3;k++)total+=(abs(int(a[i+k])-int(b[i+k]))>2);
 return total;
}

int main(int argc,char** argv) {
 if(argc!=4)return 2;
 if(!obs_startup("en-US",nullptr,nullptr))return 1;
 obs_video_info info{};
 info.graphics_module="libobs-opengl";
 info.fps_num=30;info.fps_den=1;
 info.base_width=W;info.base_height=H;
 info.output_width=W;info.output_height=H;
 info.output_format=VIDEO_FORMAT_RGBA;info.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&info)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 1;}
 if(std::getenv("HYPER_EXACT_CUSTOM"))source_info.output_flags|=OBS_SOURCE_CUSTOM_DRAW;
 obs_register_source(&source_info);
 obs_module_t* module=nullptr;
 int open=obs_open_module(&module,argv[1],argv[2]);
 if(open!=MODULE_SUCCESS||!obs_init_module(module)){obs_shutdown();return 1;}
 auto* source=obs_source_create("hyper_halation_test_source","Bright moving video",nullptr,nullptr);
 auto* data=obs_data_create();
 const bool disabled=std::getenv("HYPER_TEST_ZERO_HALATION")!=nullptr;
 obs_data_set_string(data,"shader_file",argv[3]);
 obs_data_set_double(data,"compose_effect_opacity",.65);
 obs_data_set_bool(data,"sight_use_tracking",true);
 obs_data_set_double(data,"param_bloom_intensity",disabled?0.0:1.5);
 obs_data_set_double(data,"param_gain",.5);
 obs_data_set_int(data,"param_levels",2);
 obs_data_set_bool(data,"param_invert",false);
 obs_data_set_double(data,"param_bloom_threshold",.72);
 obs_data_set_double(data,"param_bloom_knee",.18);
 obs_data_set_double(data,"param_bloom_radius",5.);
 obs_data_set_double(data,"param_halation_warmth",.80);
 obs_data_set_double(data,"param_halo_spread",3.);
 auto* effect=obs_source_create("hypershader_filter","Optical Halation",data,nullptr);
 obs_data_release(data);
 if(!source||!effect){std::cerr<<"Create failure\n";obs_shutdown();return 1;}
 obs_source_filter_add(source,effect);
 obs_source_inc_showing(source);
 auto setting=[&](const char*key,double val){
  auto* opts=obs_source_get_settings(effect);
  obs_data_set_double(opts,key,val);obs_source_update(effect,opts);obs_data_release(opts);
  std::this_thread::sleep_for(120ms);
 };
 auto enable=[&](bool on){
  auto*opts=obs_source_get_settings(effect);obs_data_set_bool(opts,"exact_static_composition",on);
  obs_source_update(effect,opts);obs_data_release(opts);std::this_thread::sleep_for(120ms);
 };
 auto settle=[&](){Frame out;for(int i=0;i<12;i++){out=render(source);std::this_thread::sleep_for(40ms);}return out;};
 auto stat=[&](const char*key){
  calldata_t a{};bool ok=proc_handler_call(obs_source_get_proc_handler(effect),"hypershader_exact_stats_v1",&a);
  auto n=ok?calldata_int(&a,key):-1;calldata_free(&a);return n;
 };
 if(std::getenv("HYPER_EXACT_GRAPH")){
  const bool reject=std::getenv("HYPER_EXACT_GRAPH_REJECT")!=nullptr;
  const bool dag=std::getenv("HYPER_EXACT_GRAPH_DAG")!=nullptr;
  const int passes=dag?5:std::getenv("HYPER_EXACT_GRAPH_ALIAS")?3:2;
  const int reusable=reject?0:dag&&!std::getenv("HYPER_EXACT_GRAPH_DAG_DYNAMIC")?3:1;
  auto graphstat=[&](const char*key){
   calldata_t a{};bool ok=proc_handler_call(obs_source_get_proc_handler(effect),"hypershader_exact_graph_stats_v1",&a);
   auto n=ok?calldata_int(&a,key):-1;calldata_free(&a);return n;
  };
  auto reset=[&](){calldata_t a{};proc_handler_call(obs_source_get_proc_handler(effect),"hypershader_reset_history",&a);calldata_free(&a);};
  settle();enable(false);reset();
  auto before=graphstat("pass_draws");
  std::vector<Frame> ordinary;for(int i=0;i<20;++i)ordinary.push_back(render(source));
  auto baseline=graphstat("pass_draws")-before;
  enable(true);reset();before=graphstat("pass_draws");auto hs=graphstat("cache_hits");
  bool equal=true;unsigned changing=0;
  for(int i=0;i<20;++i){auto f=render(source);equal &= !f.empty()&&f==ordinary[i];changing+=i>0&&f!=ordinary[0];}
  auto optimized=graphstat("pass_draws")-before;auto hits=graphstat("cache_hits")-hs;
  bool good=equal&&changing>=15&&baseline==20*passes&&optimized==20*passes-19*reusable&&hits==19*reusable;
  requested=90;std::this_thread::sleep_for(150ms);
  before=graphstat("pass_draws");render(source);good &= graphstat("pass_draws")-before==passes;
  available=false;before=graphstat("pass_draws");hs=graphstat("cache_hits");
  for(int i=0;i<5;++i)render(source);
  good &= graphstat("pass_draws")-before==5*passes&&graphstat("cache_hits")==hs;
  available=true;before=graphstat("pass_draws");render(source);
  good &= graphstat("pass_draws")-before==passes;
  if(std::getenv("HYPER_EXACT_GRAPH_SCALAR")){
   // Replay identical parameter changes from equal history. Each change
   // must invalidate exactly once, then admit the following frame.
   auto change=[&](int i){
    auto*d=obs_source_get_settings(effect);
    obs_data_set_double(d,"param_gain",i>=1?.8:.5);
    obs_data_set_int(d,"param_levels",i>=2?1:2);
    obs_data_set_bool(d,"param_invert",i>=3);
    obs_source_update(effect,d);obs_data_release(d);
    std::this_thread::sleep_for(120ms);
   };
   std::vector<Frame> reference;
   enable(false);change(0);reset();
   for(int i=0;i<4;++i){change(i);reference.push_back(render(source));reference.push_back(render(source));}
   enable(true);change(0);reset();
   bool controls=true;
   for(int i=0;i<4;++i){
    change(i);before=graphstat("pass_draws");auto a=render(source);auto b=render(source);
    controls &= a==reference[i*2]&&b==reference[i*2+1]&&graphstat("pass_draws")-before==2*passes-reusable;
   }
   good &= controls;
   std::cout<<"EXACT_GRAPH_SCALAR controls="<<controls<<std::endl;
  }
  std::cout<<"EXACT_GRAPH baseline="<<baseline<<" optimized="<<optimized<<" hits="<<hits<<" equal="<<equal<<" changing="<<changing<<" reject="<<reject<<" PASS="<<good<<std::endl;
  obs_source_dec_showing(source);obs_source_filter_remove(source,effect);obs_source_release(effect);obs_source_release(source);obs_shutdown();return good?0:1;
 }
 if(std::getenv("HYPER_EXACT_DYNAMIC")){
  enable(true);Frame first=settle();auto start=draws.load();auto hits=stat("cache_hits");unsigned changes=0;
  for(int i=0;i<20;++i){auto next=render(source);changes+=!next.empty()&&next!=first;std::this_thread::sleep_for(40ms);}
  bool good=draws.load()-start>=20&&changes>=15&&stat("cache_hits")==hits&&hits==0;
  std::cout<<"EXACT_HS_DYNAMIC draws="<<draws.load()-start<<" changing="<<changes<<" cache_hits="<<stat("cache_hits")<<" PASS="<<good<<std::endl;
  obs_source_dec_showing(source);obs_source_filter_remove(source,effect);obs_source_release(effect);obs_source_release(source);obs_shutdown();
  return good?0:1;
 }
 Frame ordinary=settle();auto start=draws.load();auto shader_start=stat("shader_draws");
 for(int i=0;i<20;i++){render(source);std::this_thread::sleep_for(40ms);}
 unsigned baseline=draws.load()-start;auto baseline_shaders=stat("shader_draws")-shader_start;
 enable(true);
 Frame cached=settle();start=draws.load();shader_start=stat("shader_draws");auto hits_start=stat("cache_hits");bool same=ordinary==cached&&!cached.empty()&&diff(cached,make_frame(10))>90;
 for(int i=0;i<20;i++){same &= render(source)==cached;std::this_thread::sleep_for(40ms);}
 unsigned reused=draws.load()-start;auto cached_shaders=stat("shader_draws")-shader_start;auto hits=stat("cache_hits")-hits_start;
 auto*props=obs_source_properties(effect);
 auto*group=props?obs_properties_get(props,"global_overrides_group"):nullptr;
 auto*section=group?obs_property_group_content(group):nullptr;
 bool property=section&&obs_properties_get(section,"exact_static_composition");
 if(props)obs_properties_destroy(props);
 std::cout<<"EXACT_HS baseline="<<baseline<<" cached="<<reused<<" equal="<<same<<" property="<<property<<" shader_baseline="<<baseline_shaders<<" shader_cached="<<cached_shaders<<" hits="<<hits<<std::endl;
 bool good=same&&baseline==20&&reused==0&&property&&baseline_shaders==20&&cached_shaders==0&&hits==20;
 requested=90;Frame moved=settle();good &= moved!=cached&&!moved.empty();
 setting("param_bloom_intensity",0.0);Frame zero=settle();good &= zero!=moved&&!zero.empty();
 enable(false);Frame control=settle();good &= control==zero;
 enable(true);settle();available=false;start=draws.load();
 for(int i=0;i<20;i++){render(source);std::this_thread::sleep_for(40ms);}
 bool resumed=draws.load()-start>=20;good &= resumed;
 std::cout<<"EXACT_HS changed="<<(moved!=cached)<<" control="<<(zero!=moved&&zero==control)<<" unknown_resumed="<<resumed<<std::endl;
 obs_source_dec_showing(source);obs_source_filter_remove(source,effect);obs_source_release(effect);obs_source_release(source);obs_shutdown();
 std::cout<<"EXACT_HS_PASS="<<good<<std::endl;return good?0:1;
}
