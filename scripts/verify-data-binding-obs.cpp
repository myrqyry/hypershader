#include "ui/shader_performance_panel.hpp"
#include <QApplication>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <util/platform.h>
#include <array>
#include <cmath>
#include <thread>
#include <chrono>
#include <mutex>
#include <vector>
#include <cassert>
#include <iostream>
using namespace std::chrono_literals;
static std::mutex mutex;
static std::vector<std::pair<obs_task_t,void*>> tasks;
static void queue(obs_task_t task,void*arg,bool wait){if(wait)std::abort();std::lock_guard<std::mutex> lock(mutex);tasks.emplace_back(task,arg);}
static void drain(){std::vector<std::pair<obs_task_t,void*>> q;{std::lock_guard<std::mutex> lock(mutex);q.swap(tasks);}for(auto&t:q)t.first(t.second);QApplication::processEvents();}
static void render(obs_source_t*s){
 obs_enter_graphics();auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 if(gs_texrender_begin(t,128,128)){gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);}
 gs_texrender_destroy(t);obs_leave_graphics();
}
static std::array<int,3> pixel(obs_source_t*s){
 std::array<int,3> value{-1,-1,-1};obs_enter_graphics();auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(128,128,GS_RGBA);
 if(gs_texrender_begin(t,128,128)){struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
 gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
 gs_stage_texture(stage,gs_texrender_get_texture(t));uint8_t*p=nullptr;uint32_t pitch=0;if(gs_stagesurface_map(stage,&p,&pitch)){for(int i=0;i<3;i++)value[i]=p[64*pitch+64*4+i];gs_stagesurface_unmap(stage);}}
 gs_stagesurface_destroy(stage);gs_texrender_destroy(t);obs_leave_graphics();return value;
}
static int channel(obs_source_t*s,int i=0){return pixel(s)[i];}
static double get(obs_source_t*s,const char*k){auto*d=obs_source_get_settings(s);double v=obs_data_get_double(d,k);obs_data_release(d);return v;}
static QString text(obs_source_t*s,const char*k){auto*d=obs_source_get_settings(s);QString v=QString::fromUtf8(obs_data_get_string(d,k));obs_data_release(d);return v;}
int main(int argc,char**argv){
 if(argc!=6)return 2;QApplication app(argc,argv);
 if(!obs_startup("en-US",nullptr,nullptr))return 3;
 obs_set_ui_task_handler(queue);
 obs_audio_info audio{};audio.samples_per_sec=48000;audio.speakers=SPEAKERS_STEREO;
 if(!obs_reset_audio(&audio))return 4;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=128;v.base_height=v.output_height=128;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 5;
 obs_module_t *providerModule=nullptr,*shaderModule=nullptr;
 if(obs_open_module(&providerModule,argv[3],argv[4])!=MODULE_SUCCESS||!obs_init_module(providerModule))return 6;
 if(obs_open_module(&shaderModule,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(shaderModule))return 7;
 const std::string base=argv[5];
 auto providerSettings=[&](const char*path,bool share){
  auto*s=obs_data_create();
  std::string json=std::string(R"({"url":")")+base+path+R"(","url_or_file":"url","method":"GET","body":"","inputs":[],"headers":{},"output_type":"JSON","output_json_pointer":"/value","output_xpath":"","output_xquery":"","output_regex":"","output_regex_flags":"","output_regex_group":"0","fail_on_http_error":true})";
  obs_data_set_string(s,"request_data",json.c_str());obs_data_set_string(s,"output_mapping_data","[]");
  obs_data_set_bool(s,"share_parsed_data",share);obs_data_set_bool(s,"run_while_not_visible",true);
  obs_data_set_int(s,"update_timer",10000);return s;
 };
 auto*d=providerSettings("/high",true);auto*provider=obs_source_create("url_source","Test provider",d,nullptr);obs_data_release(d);
 if(!provider)return 8;
 d=providerSettings("/low",true);auto*provider2=obs_source_create("url_source","Second provider",d,nullptr);obs_data_release(d);
 if(!provider2)return 8;
 auto update=[&](const char*path,bool share){auto*s=providerSettings(path,share);obs_source_update(provider,s);obs_data_release(s);};
 const char*path="shaders/tests/data_binding_probe.effect";
 d=obs_data_create();obs_data_set_string(d,"shader_file",path);obs_data_set_int(d,"source_width",128);obs_data_set_int(d,"source_height",128);obs_data_set_double(d,"param_amount",.25);obs_data_set_double(d,"param_tint",.1);obs_data_set_double(d,"param_pulse",.2);obs_data_set_double(d,"speed",0);
 auto*shader=obs_source_create("hypershader_source","Data bound shader",d,nullptr);obs_data_release(d);
 if(!shader)return 9;obs_source_inc_showing(shader);
 auto settle=[&](int count){for(int i=0;i<count;i++){drain();render(shader);std::this_thread::sleep_for(20ms);}};
 bool ok=true;
 auto check=[&](const char*name,bool passed){std::cout<<"DATA_BINDING "<<name<<"="<<passed<<std::endl;ok&=passed;};
 {
 ShaderPerformancePanel panel([&]{return QString::fromUtf8(obs_source_get_uuid(shader));});panel.resize(420,750);panel.show();
 settle(65);panel.refresh(true);drain();
 int baseline=channel(shader);check("baseline",baseline>=62&&baseline<=66);
 auto*param=panel.findChild<QComboBox*>("hsModParameter");auto*driver=panel.findChild<QComboBox*>("hsModDriver");
 auto*pick=panel.findChild<QComboBox*>("hsModDataSource");auto*age=panel.findChild<QSpinBox*>("hsModDataAge");
 auto*bind=panel.findChild<QPushButton*>("hsModBind");
 if(!param||!driver||!pick||!age||!bind){check("ui",false);return 10;}
 param->setCurrentIndex(param->findData("param_amount"));driver->setCurrentIndex(8);
 pick->setCurrentIndex(pick->findData(QString::fromUtf8(obs_source_get_uuid(provider))));age->setValue(5000);bind->click();drain();
 check("ui_binding",get(shader,"perf_mod_source")==8&&text(shader,"perf_mod_data_uuid")==QString::fromUtf8(obs_source_get_uuid(provider)));
 settle(35);int high=channel(shader);check("live_pixel",high>=189&&high<=193);
 std::cout<<"DATA_PIXELS baseline="<<baseline<<" live="<<high<<std::endl;
 // Bind a second real provider and an independent oscillator via the
 // actual Qt editor, then verify all three channels in the same draw.
 auto bindRoute=[&](const char*key,int mode,obs_source_t*source,double depth){
  panel.refresh(true);drain();
  auto*p=panel.findChild<QComboBox*>("hsModParameter");
  auto*m=panel.findChild<QComboBox*>("hsModDriver");
  auto*dp=panel.findChild<QDoubleSpinBox*>("hsModDepth");
  auto*pr=panel.findChild<QComboBox*>("hsModDataSource");
  auto*go=panel.findChild<QPushButton*>("hsModBind");
  if(!p||!m||!dp||!pr||!go)return false;
  p->setCurrentIndex(p->findData(key));m->setCurrentIndex(mode);dp->setValue(depth);
  if(source)pr->setCurrentIndex(pr->findData(QString::fromUtf8(obs_source_get_uuid(source))));
  if(!go->isEnabled())return false;
  go->click();drain();return true;
 };
 auto clearRoute=[&](const char*key){
  panel.refresh(true);drain();auto*p=panel.findChild<QComboBox*>("hsModParameter");
  auto*clear=panel.findChild<QPushButton*>("hsModClear");
  if(!p||!clear)return false;p->setCurrentIndex(p->findData(key));
  if(!clear->isEnabled())return false;clear->click();drain();return true;
 };
 bool bound2=bindRoute("param_tint",8,provider2,25);
 bool bound3=bindRoute("param_pulse",1,nullptr,40);settle(40);
 auto rgb=pixel(shader);int rr=rgb[0],gg=rgb[1],bb=rgb[2];
 check("multi_bind",bound2&&bound3&&abs(rr-191)<=2&&abs(gg-102)<=2&&abs(bb-153)<=2);
 std::cout<<"MULTI_PIXELS rgb="<<rr<<","<<gg<<","<<bb<<std::endl;
 auto liveSlider=[&](const char*key)->HSLiveSlider*{
  auto*row=panel.findChild<QWidget*>(QString("hsLive_")+key);
  return row?dynamic_cast<HSLiveSlider*>(row->findChild<QSlider*>()):nullptr;
 };
 auto matchesLive=[&](const char*key,double value){
  auto*slider=liveSlider(key);
  return slider&&slider->hasLiveValue()&&std::abs(slider->liveValue()-value)<.015;
 };
 check("multi_overlay",matchesLive("param_amount",.75)&&matchesLive("param_tint",.4)&&matchesLive("param_pulse",.6)&&
  liveSlider("param_amount")->value()==250&&liveSlider("param_tint")->value()==100&&liveSlider("param_pulse")->value()==200);
 auto*serialized=obs_save_source(shader);auto*decoded=obs_data_create_from_json(obs_data_get_json(serialized));
 auto*loaded=obs_data_get_obj(decoded,"settings");struct hs_mod_route routes[HS_MOD_MAX_ROUTES]{};
 check("serialized_routes",hs_mod_routes_read(loaded,routes)==3);
 obs_data_release(loaded);obs_data_release(decoded);obs_data_release(serialized);
 auto*d2=providerSettings("/string",true);obs_source_update(provider2,d2);obs_data_release(d2);
 settle(35);check("overlay_fallback",matchesLive("param_amount",.75)&&matchesLive("param_tint",.1)&&matchesLive("param_pulse",.6));check("independent_fallback",abs(channel(shader)-191)<=2&&abs(channel(shader,1)-26)<=2&&abs(channel(shader,2)-153)<=2);
 d2=providerSettings("/low",true);obs_source_update(provider2,d2);obs_data_release(d2);
 settle(35);check("second_recovers",abs(channel(shader,1)-102)<=2);
 check("clear_only_oscillator",clearRoute("param_pulse"));settle(10);
 check("overlay_clear",liveSlider("param_pulse")&&!liveSlider("param_pulse")->hasLiveValue()&&matchesLive("param_tint",.4));
 check("remaining_routes",abs(channel(shader)-191)<=2&&abs(channel(shader,1)-102)<=2&&abs(channel(shader,2)-51)<=2);
 panel.refresh(true);drain();
 obs_source_set_name(provider,"Renamed test provider");settle(15);check("rename",channel(shader)>=189&&channel(shader)<=193);
 update("/over",true);settle(40);int clamped=channel(shader);check("clamp",clamped>=253);
 std::cout<<"DATA_PIXELS clamped="<<clamped<<std::endl;
 update("/string",true);settle(40);check("wrong_type",std::abs(channel(shader)-baseline)<=2);
 update("/high",true);settle(35);check("recover",channel(shader)>=189&&channel(shader)<=193);
 update("/high",false);settle(35);check("opt_out",std::abs(channel(shader)-baseline)<=2);
 update("/bool",true);settle(35);check("bool",channel(shader)>=253);
 d=obs_source_get_settings(shader);obs_data_set_int(d,"perf_mod_data_age_ms",100);obs_source_update(shader,d);obs_data_release(d);
 settle(25);int stale=channel(shader);check("stale",std::abs(stale-baseline)<=2);
 std::cout<<"DATA_PIXELS stale="<<stale<<std::endl;
 d=obs_source_get_settings(shader);obs_data_set_int(d,"perf_mod_data_age_ms",5000);obs_source_update(shader,d);obs_data_release(d);
 update("/high",true);settle(35);check("fresh_again",channel(shader)>=189&&channel(shader)<=193);
 obs_source_remove(provider);settle(30);check("removed",std::abs(channel(shader)-baseline)<=2);
 check("base_unchanged",get(shader,"param_amount")==.25);
 check("clear",clearRoute("param_amount")&&get(shader,"perf_mod_source")==0);
 d2=providerSettings("/bool",true);obs_source_update(provider2,d2);obs_data_release(d2);
 settle(35);
 auto*remaining=obs_source_get_settings(shader);
 const bool extraSaved=hs_mod_routes_read(remaining,routes)==1&&!strcmp(routes[0].param,"param_tint");
 obs_data_release(remaining);
 const int afterClear=channel(shader,1);std::cout<<"MULTI_PIXELS after_clear saved="<<extraSaved<<" green="<<afterClear<<std::endl;
 check("extra_survives_primary_clear",extraSaved&&afterClear>=253);
 check("clear_last",clearRoute("param_tint"));settle(12);
 check("all_cleared",abs(channel(shader,1)-26)<=2);
 }
 obs_source_remove(provider2);obs_source_release(provider2);obs_source_release(provider);obs_source_dec_showing(shader);obs_source_remove(shader);obs_source_release(shader);drain();obs_wait_for_destroy_queue();drain();obs_shutdown();
 return ok?0:1;
}
