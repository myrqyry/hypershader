// Verify reference finishing through the real filter and named live-source inputs.
#include <QApplication>
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <filesystem>
#include <iostream>
#include <vector>
#include <array>
#include <algorithm>
#include <chrono>
#include <thread>
#include <mutex>
#include <cstring>
#include "shader/shader_display_name.h"
namespace fs=std::filesystem;
using namespace std::chrono_literals;
constexpr unsigned W=1024,H=256;
using Frame=std::vector<uint8_t>;
static std::mutex uiMutex;
static std::vector<std::pair<obs_task_t,void*>> uiTasks;
static void queueUI(obs_task_t task,void*arg,bool wait){
 if(wait)std::abort();
 std::lock_guard<std::mutex> lock(uiMutex);uiTasks.emplace_back(task,arg);
}
static void drainUI(){
 std::vector<std::pair<obs_task_t,void*>> tasks;
 {std::lock_guard<std::mutex> lock(uiMutex);tasks.swap(uiTasks);}
 for(auto&t:tasks)t.first(t.second);
}
static Frame capture(obs_source_t*source){
 Frame out;obs_enter_graphics();
 auto*target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(target&&stage&&gs_texrender_begin(target,W,H)){
 gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
 struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);obs_source_video_render(source);
 gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
 if(auto*tex=gs_texrender_get_texture(target)){
 gs_stage_texture(stage,tex);uint8_t*p=nullptr;uint32_t pitch=0;
 if(gs_stagesurface_map(stage,&p,&pitch)){out.resize(W*H*4);for(unsigned y=0;y<H;y++)std::memcpy(out.data()+y*W*4,p+y*pitch,W*4);gs_stagesurface_unmap(stage);}}}
 if(stage)gs_stagesurface_destroy(stage);if(target)gs_texrender_destroy(target);obs_leave_graphics();return out;
}

struct Video {gs_texture_t* texture=nullptr;};
static void* videoCreate(obs_data_t*,obs_source_t*){
 auto*v=new Video;
 Frame frame(W*H*4);
 for(size_t i=0;i<frame.size();i+=4){frame[i]=25;frame[i+1]=190;frame[i+2]=90;frame[i+3]=255;}
 const uint8_t* pixels=frame.data();
 obs_enter_graphics();v->texture=gs_texture_create(W,H,GS_RGBA,1,&pixels,0);obs_leave_graphics();
 return v;
}
static void videoDestroy(void*data){auto*v=static_cast<Video*>(data);obs_enter_graphics();gs_texture_destroy(v->texture);obs_leave_graphics();delete v;}
static void videoRender(void*data,gs_effect_t*){obs_source_draw(static_cast<Video*>(data)->texture,0,0,W,H,false);}
static void check(const char*label,bool value,bool&all){
 std::cout<<"TYPE_STUDIO "<<label<<"="<<value<<std::endl;all&=value;
}
int main(int argc,char**argv){
 if(argc!=3)return 2;
 QApplication app(argc,argv);
 if(!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 obs_source_info fixture{};fixture.id="hs_type_video_fixture";fixture.type=OBS_SOURCE_TYPE_INPUT;fixture.output_flags=OBS_SOURCE_VIDEO;
 fixture.get_name=[](void*){return "Type video";};fixture.create=videoCreate;fixture.destroy=videoDestroy;fixture.video_render=videoRender;
 fixture.get_width=[](void*){return uint32_t(W);};fixture.get_height=[](void*){return uint32_t(H);};obs_register_source(&fixture);
 auto*cfg=obs_data_create();obs_data_set_string(cfg,"text","Type Studio");
 auto*source=obs_source_create("hypershader_type_studio","Type Studio probe",cfg,nullptr);obs_data_release(cfg);
 if(!source){std::cout<<"TYPE_STUDIO missing_source=1"<<std::endl;obs_shutdown();return 5;}
 obs_source_inc_showing(source);obs_set_output_source(0,source);
 bool all=true;
 auto stats=[&](){calldata_t d{};bool ok=proc_handler_call(obs_source_get_proc_handler(source),"type_studio_stats_v1",&d);
 auto result=std::array<long long,3>{ok?calldata_int(&d,"requested"):-1,ok?calldata_int(&d,"built"):-1,ok?calldata_int(&d,"uploaded"):-1};calldata_free(&d);return result;};
 auto wait=[&](){Frame f;for(int i=0;i<240;i++){app.processEvents();drainUI();f=capture(source);
 auto n=stats();if(i>=4&&n[0]>0&&n[2]==n[0])return f;std::this_thread::sleep_for(10ms);}return Frame{};};
 auto update=[&](auto fn){auto*d=obs_source_get_settings(source);fn(d);obs_source_update(source,d);obs_data_release(d);};
 auto count=[](const Frame&f,int limit){size_t n=0;for(size_t i=3;i<f.size();i+=4)n+=f[i]>limit;return n;};
 auto first=wait();auto initial=stats();
 bool visible=first.size()==W*H*4&&count(first,200)>1000&&count(first,0)<W*H/2;
 check("actual_glyph_pixels",visible,all);
 auto*props=obs_source_properties(source);
 check("native_controls",props&&obs_properties_get(props,"text")&&obs_properties_get(props,"font")&&obs_properties_get(props,"material")&&obs_properties_get(props,"outline")&&obs_properties_get(props,"weight"),all);
 if(props)obs_properties_destroy(props);
 update([](obs_data_t*d){obs_data_set_int(d,"material",2);obs_data_set_double(d,"outline",8.);});
 auto metallic=wait();check("material_only_no_rebuild",metallic!=first&&stats()==initial&&count(metallic,0)>count(first,0),all);
 auto alphaMatches=[](const Frame&a,const Frame&b){if(a.empty()||a.size()!=b.size())return false;
  for(size_t i=3;i<a.size();i+=4)if(std::abs(int(a[i])-int(b[i]))>1)return false;return true;};
 bool allMaterials=true;
 std::vector<Frame> materials;
 for(int m=0;m<5;++m){
  update([&](obs_data_t*d){obs_data_set_int(d,"material",m);});
  auto f=wait();allMaterials&=alphaMatches(f,metallic)&&stats()==initial;
  for(const auto&old:materials)allMaterials&=old!=f;
  materials.push_back(std::move(f));
 }
 check("five_distinct_materials",allMaterials,all);
 update([](obs_data_t*d){obs_data_set_int(d,"material",4);obs_data_set_double(d,"speed",3.);});
 auto animatedA=wait();std::this_thread::sleep_for(150ms);auto animatedB=wait();
 check("animated_material_no_rebuild",animatedA!=animatedB&&alphaMatches(animatedA,animatedB)&&stats()==initial,all);
 update([](obs_data_t*d){obs_data_set_int(d,"material",2);obs_data_set_double(d,"speed",0.);obs_data_set_double(d,"weight",-4.);});
 auto thinner=wait();
 update([](obs_data_t*d){obs_data_set_double(d,"weight",4.);});
 auto thicker=wait();
 update([](obs_data_t*d){obs_data_set_double(d,"glow",10.);});
 auto halo=wait();
 check("weight_outline_glow_no_rebuild",count(thinner,200)<count(metallic,200)&&count(thicker,200)>count(metallic,200)&&count(halo,0)>count(thicker,0)&&stats()==initial,all);
 update([](obs_data_t*d){obs_data_set_double(d,"weight",0.);obs_data_set_double(d,"glow",0.);});
 for(const char*t:{"Queued one","Queued two","I"})update([&](obs_data_t*d){obs_data_set_string(d,"text",t);});
 auto last=wait();check("latest_text_wins",last.size()==first.size()&&count(last,200)>0&&count(last,200)<count(first,200)/2&&stats()[0]>initial[0],all);
 auto previous=stats();
 update([](obs_data_t*d){auto*f=obs_data_get_obj(d,"font");obs_data_set_int(f,"size",96);obs_data_set_int(f,"flags",OBS_FONT_BOLD);obs_data_set_obj(d,"font",f);obs_data_release(f);});
 auto bold=wait();check("font_change",bold!=last&&stats()[0]>previous[0],all);
 if(std::getenv("HS_TYPE_TEST_VIDEO")){
  auto*video=obs_source_create("hs_type_video_fixture","Type Studio video",nullptr,nullptr);
  auto*d=obs_data_create();obs_data_set_int(d,"preset",-1);obs_data_set_int(d,"preset_schema",2);
  auto*filter=obs_source_create("hypershader_filter","Text fill",d,nullptr);obs_data_release(d);
  if(video&&filter){
   obs_source_inc_showing(video);obs_source_filter_add(source,filter);
   auto*priv=obs_source_get_private_settings(filter);
   const char*path="shaders/root/filter.type_video_fill.effect";
   obs_data_set_string(priv,"hypershader_builder_compile_path",path);
   obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
   auto change=[&](auto fn){auto*f=obs_source_get_settings(filter);fn(f);obs_source_update(filter,f);obs_data_release(f);};
   auto pump=[&](){Frame f;for(int i=0;i<40;++i){app.processEvents();drainUI();f=capture(source);std::this_thread::sleep_for(20ms);}return f;};
   change([&](obs_data_t*f){obs_data_set_string(f,"shader_file",path);});
   auto absent=pump();
   change([&](obs_data_t*f){obs_data_set_int(f,"channel0_type",2);obs_data_set_string(f,"channel0_source",obs_source_get_name(video));});
   auto filled=pump();
   priv=obs_source_get_private_settings(filter);std::string compile=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);
   bool alpha=filled.size()==bold.size()&&!bold.empty(),dry=absent.size()==bold.size()&&!bold.empty();
   size_t green=0,opaque=0;
   for(size_t i=0;alpha&&i<bold.size();i+=4){
     alpha&=std::abs(int(filled[i+3])-int(bold[i+3]))<=1;
     if(bold[i+3]>250){++opaque;green+=filled[i+1]>filled[i]+100&&filled[i+1]>filled[i+2]+70;}
   }
   for(size_t i=0;dry&&i<bold.size();++i)dry&=std::abs(int(absent[i])-int(bold[i]))<=2;
   check("live_video_fill",compile=="succeeded"&&alpha&&opaque>0&&green==opaque&&dry,all);
   change([](obs_data_t*f){obs_data_set_double(f,"param_effect_mix",0);});
   auto bypass=pump();bool bypassOk=bypass.size()==bold.size()&&!bold.empty();
   for(size_t i=0;bypassOk&&i<bold.size();++i)bypassOk&=std::abs(int(bypass[i])-int(bold[i]))<=2;
   check("video_fill_dry",bypassOk,all);
   obs_source_filter_remove(source,filter);obs_source_release(filter);
   obs_source_dec_showing(video);obs_source_release(video);
  }else{check("video_fixture",false,all);if(filter)obs_source_release(filter);if(video)obs_source_release(video);}
 }
 if(std::getenv("HS_TYPE_TEST_LIVING")){
  auto*d=obs_data_create();obs_data_set_int(d,"preset",-1);obs_data_set_int(d,"preset_schema",2);
  auto*filter=obs_source_create("hypershader_filter","Living text",d,nullptr);obs_data_release(d);
  if(filter){
   obs_source_filter_add(source,filter);
   const char*path="shaders/root/filter.living_field.effect";
   auto*priv=obs_source_get_private_settings(filter);
   obs_data_set_string(priv,"hypershader_builder_compile_path",path);
   obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
   auto change=[&](auto fn){auto*f=obs_source_get_settings(filter);fn(f);obs_source_update(filter,f);obs_data_release(f);};
   change([&](obs_data_t*f){obs_data_set_string(f,"shader_file",path);obs_data_set_double(f,"param_effect_mix",1);});
   auto pump=[&](int n){Frame f;for(int i=0;i<n;++i){app.processEvents();drainUI();f=capture(source);std::this_thread::sleep_for(20ms);}return f;};
   auto growthA=pump(40),growthB=pump(50);
   priv=obs_source_get_private_settings(filter);std::string compile=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);
   check("living_glyphs",compile=="succeeded"&&alphaMatches(bold,growthA)&&alphaMatches(bold,growthB)&&growthA!=growthB,all);
   change([](obs_data_t*f){obs_data_set_double(f,"param_rate",0.);});
   auto freezeA=pump(12),freezeB=pump(12);
   check("living_freeze",freezeA==freezeB&&!freezeA.empty(),all);
   obs_source_filter_remove(source,filter);obs_source_release(filter);
  }else check("living_fixture",false,all);
 }
 update([](obs_data_t*d){obs_data_set_string(d,"text","");});
 auto empty=wait();check("empty_transparent",empty.size()==first.size()&&count(empty,0)==0,all);
 update([](obs_data_t*d){obs_data_set_string(d,"text","ABC");obs_data_set_int(d,"material",0);obs_data_set_double(d,"outline",0);
   obs_data_set_int(d,"canvas_width",800);obs_data_set_int(d,"canvas_height",220);obs_data_set_int(d,"alignment",0);});
 auto left=wait();bool dimensions=obs_source_get_width(source)==800&&obs_source_get_height(source)==220;
 auto centroid=[](const Frame&f){double xsum=0,n=0;for(size_t i=3;i<f.size();i+=4)if(f[i]>200){xsum+=((i/4)%W);++n;}return n>0?xsum/n:-1.;};
 update([](obs_data_t*d){obs_data_set_int(d,"alignment",2);});
 auto right=wait();check("canvas_and_alignment",dimensions&&centroid(left)>=0&&centroid(right)>centroid(left)+200,all);
 update([](obs_data_t*d){obs_data_set_int(d,"alignment",1);obs_data_set_int(d,"canvas_width",1024);obs_data_set_int(d,"canvas_height",256);
   obs_data_set_int(d,"animation",1);obs_data_set_double(d,"motion_amount",18);obs_data_set_double(d,"motion_rate",2);});
 auto waveA=wait();auto animatedRev=stats();std::this_thread::sleep_for(250ms);auto waveB=wait();
 check("glyph_animation",count(waveA,200)>0&&count(waveB,200)>0&&waveA!=waveB&&stats()==animatedRev,all);
 update([](obs_data_t*d){obs_data_set_double(d,"motion_amount",0);});
 auto stopA=wait();std::this_thread::sleep_for(150ms);auto stopB=wait();
 check("glyph_animation_pause",stopA==stopB&&count(stopA,200)>0&&stats()==animatedRev,all);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(source);obs_source_release(source);
 drainUI();obs_wait_for_destroy_queue();obs_shutdown();return all?0:1;
}
