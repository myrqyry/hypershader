#include "interop/musical-transport-v1.h"
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <QApplication>
#include <QMainWindow>
#include <QWidget>
#include <QTest>
#include <QTimer>
#include <array>
#include <cmath>
OBS_DECLARE_MODULE()

static void check(const char *name,bool ok){blog(ok?LOG_INFO:LOG_ERROR,"TRANSPORTCHECK %s=%d",name,ok);}
static std::array<int,3> pixel(obs_source_t *source){
 std::array<int,3> result{-1,-1,-1};
 obs_enter_graphics();
 auto *target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto *stage=gs_stagesurface_create(128,128,GS_RGBA);
 if(target&&stage&&gs_texrender_begin(target,128,128)){
  struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);
  obs_source_video_render(source);
  gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
  gs_stage_texture(stage,gs_texrender_get_texture(target));
  uint8_t *data=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&data,&pitch)){
   auto *p=data+64*pitch+64*4;
   result={p[0],p[1],p[2]};gs_stagesurface_unmap(stage);
  }
 }
 if(stage)gs_stagesurface_destroy(stage);
 if(target)gs_texrender_destroy(target);
 obs_leave_graphics();return result;
}
static void run(){
 auto *main=static_cast<QMainWindow*>(obs_frontend_get_main_window());
 QWidget *dock=nullptr;
 for(auto *w:main->findChildren<QWidget*>())if(QString(w->metaObject()->className())=="TimelineDock"){dock=w;break;}
 QObject *scheduler=nullptr;
 if(dock)for(auto *o:dock->findChildren<QObject*>())if(QString(o->metaObject()->className())=="TimelineScheduler"){scheduler=o;break;}
 auto *module=obs_get_module("timeline");
 auto read=module?reinterpret_cast<mqr_musical_transport_v1_fn>(os_dlsym(obs_get_module_lib(module),"timeline_musical_transport_v1")):nullptr;
 check("real_modules",dock&&scheduler&&read&&obs_get_module("hypershader"));
 if(!dock||!scheduler||!read){main->close();return;}
 auto seek=[&](double ms){return QMetaObject::invokeMethod(scheduler,"seek",Qt::DirectConnection,Q_ARG(double,ms));};
 auto control=[&](const char *name){return QMetaObject::invokeMethod(scheduler,name,Qt::DirectConnection);};
 auto settle=[](){QTest::qWait(180);};
 auto *settings=obs_data_create();
 obs_data_set_string(settings,"shader_file","shaders/tests/transport_probe.effect");
 obs_data_set_int(settings,"source_width",128);obs_data_set_int(settings,"source_height",128);
 obs_data_set_bool(settings,"enable_sound",false);
 auto *source=obs_source_create("hypershader_source","Transport shader fixture",settings,nullptr);obs_data_release(settings);
 if(!source){check("shader_source",false);main->close();return;}
 check("shader_source",true);
 obs_source_inc_showing(source);
 auto set=[&](bool value){auto *d=obs_source_get_settings(source);obs_data_set_bool(d,"timeline_music_clock",value);obs_source_update(source,d);obs_data_release(d);};
 auto expect=[&](const char *name,int r,int g,int b,int tolerance=3){
  auto p=pixel(source);
  blog(LOG_INFO,"TRANSPORTPIXELS %s=%d,%d,%d",name,p[0],p[1],p[2]);
  check(name,std::abs(p[0]-r)<=tolerance&&std::abs(p[1]-g)<=tolerance&&std::abs(p[2]-b)<=tolerance);
 };
 control("restart");seek(750);
 QMetaObject::invokeMethod(dock,"onBpmChanged",Qt::DirectConnection,Q_ARG(double,120.0));
 // Allow the real async shader compile to finish.
 QTest::qWait(1600);for(int i=0;i<8;++i){pixel(source);QTest::qWait(35);}
 expect("opt_out",0,0,0);
 set(true);settle();
 mqr_musical_transport_v1 s{};
 check("abi_snapshot",read(&s,sizeof(s))&&s.bpm==120&&s.position_ms==750&&!s.playing&&!read(&s,sizeof(s)-1));
 expect("paused_beat",128,96,102); // 1.5 beats, 0.375 bar, 120/300 bpm
 // Actual scheduler playback and freeze semantics, then pause.
 control("start");QTest::qWait(110);
 auto moving=pixel(source);
 check("phase_advances",moving[0]>130&&moving[0]<250&&moving[1]>96&&moving[2]>=99&&moving[2]<=105);
 control("pause");settle();
 auto paused=pixel(source);settle();auto pausedAgain=pixel(source);
 check("pause_stable",paused==pausedAgain&&paused[2]>=99&&paused[2]<=105);
 seek(1000);settle();expect("seek_exact",0,128,102);
 QMetaObject::invokeMethod(dock,"onBpmChanged",Qt::DirectConnection,Q_ARG(double,90.0));
 settle();expect("tempo_edit",128,96,77);
 // Block GUI long enough to expire the producer heartbeat (no GUI events).
 os_sleep_ms(160);expect("stale_fallback",0,0,0);
 settle();expect("recovers",128,96,77);
 set(false);settle();expect("opt_out_restores",0,0,0);
 obs_source_dec_showing(source);obs_source_remove(source);obs_source_release(source);
 QTest::qWait(300);main->close();
}
static void event(obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(2300,qApp,run);}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){obs_frontend_remove_event_callback(event,nullptr);}
