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
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <obs-nix-platform.h>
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
static int red(obs_source_t*s,int channel=0){
 int value=-1;obs_enter_graphics();auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(128,128,GS_RGBA);
 if(gs_texrender_begin(t,128,128)){struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
 gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
 gs_stage_texture(stage,gs_texrender_get_texture(t));uint8_t*p=nullptr;uint32_t pitch=0;if(gs_stagesurface_map(stage,&p,&pitch)){value=p[64*pitch+64*4+channel];gs_stagesurface_unmap(stage);}}
 gs_stagesurface_destroy(stage);gs_texrender_destroy(t);obs_leave_graphics();return value;
}
static double get(obs_source_t*s,const char*k){auto*d=obs_source_get_settings(s);double v=obs_data_get_double(d,k);obs_data_release(d);return v;}
static QString text(obs_source_t*s,const char*k){auto*d=obs_source_get_settings(s);QString v=QString::fromUtf8(obs_data_get_string(d,k));obs_data_release(d);return v;}
int main(int argc,char**argv){
 if(argc!=5)return 2;
 XInitThreads();QApplication app(argc,argv);
 obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
 if(!obs_startup("en-US",nullptr,nullptr))return 3;
 obs_set_ui_task_handler(queue);
 obs_audio_info audio{};audio.samples_per_sec=48000;audio.speakers=SPEAKERS_STEREO;
 if(!obs_reset_audio(&audio))return 4;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;v.base_width=v.output_width=128;v.base_height=v.output_height=128;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 5;
 obs_module_t *providerModule=nullptr,*shaderModule=nullptr;
 if(obs_open_module(&providerModule,argv[3],argv[4])!=MODULE_SUCCESS||!obs_init_module(providerModule))return 6;
 if(obs_open_module(&shaderModule,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(shaderModule))return 7;
 auto*d=obs_data_create();obs_data_set_bool(d,"gesture_panel",true);obs_data_set_bool(d,"show_keys",false);
 obs_data_set_bool(d,"stats",false);obs_data_set_int(d,"gesture_speed",0);
 auto*provider=obs_source_create("jkps.key-overlay","Gesture provider",d,nullptr);obs_data_release(d);
 if(!provider)return 8;obs_source_inc_showing(provider);
 const char*path="shaders/tests/gesture_binding_probe.effect";
 d=obs_data_create();obs_data_set_string(d,"shader_file",path);obs_data_set_int(d,"source_width",128);obs_data_set_int(d,"source_height",128);obs_data_set_double(d,"param_amount",.5);
 auto*shader=obs_source_create("hypershader_source","Gesture bound shader",d,nullptr);obs_data_release(d);
 if(!shader)return 9;obs_source_inc_showing(shader);
 auto settle=[&](int count){for(int i=0;i<count;i++){drain();render(shader);std::this_thread::sleep_for(20ms);}};
 bool ok=true;auto check=[&](const char*name,bool passed){std::cout<<"GESTURE_BINDING "<<name<<"="<<passed<<std::endl;ok&=passed;};
 auto prop=obs_source_properties(provider);
 auto press=[&](const char*key){auto*b=obs_properties_get(prop,key);if(!b){check("provider_button",false);return;}obs_property_button_clicked(b,provider);};
 auto*display=XOpenDisplay(nullptr);if(!display)return 11;
 const auto screen=DefaultScreen(display);
 const int sw=DisplayWidth(display,screen),sh=DisplayHeight(display,screen);
 auto pointer=[&](double x,double y){XTestFakeMotionEvent(display,-1,int((sw-1)*x+.5),int((sh-1)*y+.5),0);XSync(display,False);};
 auto share=[&](bool value){auto*d=obs_data_create();obs_data_set_bool(d,"gesture_share",value);obs_source_update(provider,d);obs_data_release(d);};
 auto record=[&](double x,double y){pointer(x,y);press("gesture_record");settle(10);press("gesture_record");settle(15);};
 {
 ShaderPerformancePanel panel([&]{return QString::fromUtf8(obs_source_get_uuid(shader));});panel.resize(420,750);panel.show();
 settle(65);panel.refresh(true);drain();
 int baseline=red(shader);check("baseline",std::abs(baseline-64)<=2);
 auto bindAxis=[&](int axis,const char*key="param_amount"){
  panel.refresh(true);drain();
  auto*param=panel.findChild<QComboBox*>("hsModParameter");auto*driver=panel.findChild<QComboBox*>("hsModDriver");
  auto*pick=panel.findChild<QComboBox*>("hsModGestureSource");auto*bind=panel.findChild<QPushButton*>("hsModBind");
  if(!param||!driver||!pick||!bind){check("ui",false);return;}
  param->setCurrentIndex(param->findData(key));driver->setCurrentIndex(axis);
  pick->setCurrentIndex(pick->findData(QString::fromUtf8(obs_source_get_uuid(provider))));bind->click();drain();
  auto*cfg=obs_source_get_settings(shader);auto matrix=hs_mod_read(cfg);obs_data_release(cfg);
  int idx=hs_mod_find(&matrix,key);
  check("ui_binding",idx>=0&&matrix.routes[idx].driver==axis&&!strcmp(matrix.routes[idx].uuid,obs_source_get_uuid(provider)));
 };
 bindAxis(9);record(.75,.2);check("unshared",std::abs(red(shader)-baseline)<=2);
 share(true);settle(20);int x=red(shader);check("x_pixel",std::abs(x-191)<=3);
 bindAxis(10);settle(20);int y=red(shader);check("y_pixel",std::abs(y-51)<=3);
 std::cout<<"GESTURE_PIXELS baseline="<<baseline<<" x="<<x<<" y="<<y<<std::endl;
 // Three controls in the same instance: X fan-out and simultaneous Y.
 bindAxis(9,"param_other");bindAxis(9,"param_third");settle(20);
 int r=red(shader),g=red(shader,1),b=red(shader,2);
 std::cout<<"MATRIX_PIXELS red="<<r<<" green="<<g<<" blue="<<b<<std::endl;
 check("matrix_three_routes",std::abs(r-51)<=3&&std::abs(g-191)<=3&&std::abs(b-191)<=3);
 share(false);settle(20);
 check("matrix_fallback",std::abs(red(shader)-64)<=2&&std::abs(red(shader,1)-51)<=2&&std::abs(red(shader,2)-77)<=2);
 share(true);settle(20);
 check("matrix_recover",std::abs(red(shader)-51)<=3&&std::abs(red(shader,1)-191)<=3&&std::abs(red(shader,2)-191)<=3);
 auto clearRoute=[&](const char*key){
  panel.refresh(true);drain();auto*param=panel.findChild<QComboBox*>("hsModParameter");auto*clear=panel.findChild<QPushButton*>("hsModClear");
  if(!param||!clear){check("clear_ui",false);return;}
  param->setCurrentIndex(param->findData(key));clear->click();drain();
 };
 // Rebind one route to an oscillator while two gesture axes stay live.
 panel.refresh(true);drain();
 auto*mp=panel.findChild<QComboBox*>("hsModParameter");auto*md=panel.findChild<QComboBox*>("hsModDriver");
 auto*mh=panel.findChild<QDoubleSpinBox*>("hsModDepth");auto*mb=panel.findChild<QPushButton*>("hsModBind");
 if(!mp||!md||!mh||!mb)return 12;
 mp->setCurrentIndex(mp->findData("param_third"));md->setCurrentIndex(1);mh->setValue(25);mb->click();drain();
 int oscMin=255,oscMax=0;bool axesStable=true;
 for(int i=0;i<40;++i){settle(3);int value=red(shader,2);oscMin=std::min(oscMin,value);oscMax=std::max(oscMax,value);axesStable&=std::abs(red(shader)-51)<=3&&std::abs(red(shader,1)-191)<=3;}
 std::cout<<"MATRIX_OSCILLATOR min="<<oscMin<<" max="<<oscMax<<std::endl;
 check("matrix_mixed_drivers",axesStable&&oscMax-oscMin>80);
 clearRoute("param_third");settle(15);
 check("matrix_independent_clear",std::abs(red(shader)-51)<=3&&std::abs(red(shader,1)-191)<=3&&std::abs(red(shader,2)-77)<=2);
 clearRoute("param_amount");settle(15);
 check("matrix_primary_promotion",std::abs(red(shader)-64)<=2&&std::abs(red(shader,1)-191)<=3&&text(shader,"perf_mod_param")=="param_other");
 clearRoute("param_other");settle(15);
 check("matrix_clear_all",std::abs(red(shader)-64)<=2&&std::abs(red(shader,1)-51)<=2&&get(shader,"perf_mod_source")==0);
 bindAxis(10);settle(15);check("matrix_restore_primary",std::abs(red(shader)-51)<=3);

 obs_source_set_name(provider,"Renamed gesture");settle(15);check("rename",std::abs(red(shader)-y)<=2);
 share(false);settle(20);check("opt_out",std::abs(red(shader)-baseline)<=2);
 share(true);settle(20);check("recovery",std::abs(red(shader)-y)<=2);
 pointer(.9,.9);press("gesture_record");settle(15);check("recording_private",std::abs(red(shader)-baseline)<=2);
 press("gesture_record");settle(20);check("new_loop",std::abs(red(shader)-230)<=3);
 press("gesture_clear");settle(20);check("clear_fallback",std::abs(red(shader)-baseline)<=2);
 record(.75,.2);check("rerecord",std::abs(red(shader)-y)<=2);
 obs_source_dec_showing(provider);settle(20);check("hidden",std::abs(red(shader)-baseline)<=2);
 obs_source_inc_showing(provider);settle(10);record(.75,.2);check("show_recovery",std::abs(red(shader)-y)<=2);
 // Capture a genuine changing path, then sample the rendered shader across
 // a full cycle. The observed range must span both recorded endpoints.
 auto speed=[&](int percent){auto*d=obs_data_create();obs_data_set_int(d,"gesture_speed",percent);obs_source_update(provider,d);obs_data_release(d);};
 speed(100);pointer(.5,.12);press("gesture_record");
 settle(7);
 for(int i=1;i<=8;++i){pointer(.5,.12+.095*i);settle(5);}
 settle(7);press("gesture_record");settle(5);
 int low=255,high=0;
 for(int i=0;i<22;++i){settle(3);int p=red(shader);if(p>=0){low=std::min(low,p);high=std::max(high,p);}}
 std::cout<<"GESTURE_MOVING min="<<low<<" max="<<high<<std::endl;
 check("moving_path",low<60&&high>190);
 speed(-100);low=255;high=0;
 for(int i=0;i<22;++i){settle(3);int p=red(shader);if(p>=0){low=std::min(low,p);high=std::max(high,p);}}
 check("reverse_path",low<60&&high>190);
 obs_source_remove(provider);settle(20);check("removed",std::abs(red(shader)-baseline)<=2);
 check("base_unchanged",get(shader,"param_amount")==.5);
 }
 obs_properties_destroy(prop);XCloseDisplay(display);obs_source_dec_showing(provider);obs_source_release(provider);
 obs_source_dec_showing(shader);obs_source_remove(shader);obs_source_release(shader);drain();obs_wait_for_destroy_queue();drain();obs_shutdown();
 return ok?0:1;
}
