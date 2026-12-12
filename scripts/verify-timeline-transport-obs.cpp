#include "interop/musical-transport-v1.h"
#include "interop/music-intent-v1.h"
#include "ui/shader_performance_panel.hpp"
#include <QTemporaryFile>
#include <QElapsedTimer>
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
 // Real imported authored cue track: verify published ABI and shader pixels.
 auto readIntent=module?reinterpret_cast<synapse_music_intent_reader_v1>(os_dlsym(obs_get_module_lib(module),"timeline_music_intent_v1")):nullptr;
 QTemporaryFile cues;
 bool imported=false;
 if(cues.open()){
  cues.write(R"([{"id":"beat","type":"beat_pulse","timeMs":500,"strength":1},{"id":"lyric","type":"lyric_emphasis","timeMs":500,"durationMs":500,"strength":0.6}])");cues.flush();
  QMetaObject::invokeMethod(dock,"importMusicIntentFile",Qt::DirectConnection,Q_RETURN_ARG(bool,imported),Q_ARG(QString,cues.fileName()));
 }
 check("intent_import",readIntent&&imported);
 synapse_music_intent_v1 intent{};
 seek(500);settle();check("intent_paused_zero",readIntent&&readIntent(&intent,sizeof(intent))&&intent.levels[0]==0);
 control("start");QTest::qWait(85);
 auto cuePixel=pixel(source);
 blog(LOG_INFO,"TRANSPORTPIXELS authored=%d,%d,%d",cuePixel[0],cuePixel[1],cuePixel[2]);
 check("intent_shader_pulse",cuePixel[2]>135);
 check("intent_lyric_lane",readIntent&&readIntent(&intent,sizeof(intent))&&synapse_music_intent_valid(&intent,os_gettime_ns())&&intent.levels[3]>.25f);
 control("pause");settle();check("intent_pause_fallback",pixel(source)[2]<=80);
 seek(500);control("start");QTest::qWait(85);check("intent_backward_seek",pixel(source)[2]>135);
 control("pause");QMetaObject::invokeMethod(dock,"clearMusicIntent",Qt::DirectConnection);settle();
 check("intent_clear",readIntent&&!readIntent(&intent,sizeof(intent))&&pixel(source)[2]<=80);
 // Use the real OBS FFmpeg media source; don't start the scheduler.
 auto until=[](auto ready,int timeout=4000){QElapsedTimer t;t.start();while(t.elapsed()<timeout){if(ready())return true;QTest::qWait(25);}return ready();};
 auto *mediaSettings=obs_data_create();
 obs_data_set_bool(mediaSettings,"is_local_file",true);
 obs_data_set_string(mediaSettings,"local_file",qgetenv("SYNAPSE_TEST_WAV").constData());
 obs_data_set_bool(mediaSettings,"restart_on_activate",false);
 auto *media=obs_source_create("ffmpeg_source","Music clock fixture",mediaSettings,nullptr);
 obs_data_release(mediaSettings);
 bool loaded=false,bound=false;
 QTemporaryFile mediaCues;
 if(mediaCues.open()){
  mediaCues.write(R"([{"id":"lyric","type":"lyric_emphasis","timeMs":0,"durationMs":8000,"strength":1},{"id":"beat","type":"beat_pulse","timeMs":3000,"strength":1}])");mediaCues.flush();
  QMetaObject::invokeMethod(dock,"importMusicIntentFile",Qt::DirectConnection,Q_RETURN_ARG(bool,loaded),Q_ARG(QString,mediaCues.fileName()));
 }
 seek(750);
 if(media){
  obs_source_media_restart(media);
  until([&]{return obs_source_media_get_state(media)==OBS_MEDIA_STATE_PLAYING&&obs_source_media_get_duration(media)>7000;});
  QMetaObject::invokeMethod(dock,"bindMusicMediaSource",Qt::DirectConnection,Q_RETURN_ARG(bool,bound),Q_ARG(QString,QString::fromUtf8(obs_source_get_uuid(media))));
 }
 check("media_bind",media&&loaded&&bound);
 check("media_playback",media&&bound&&until([&]{
  return read(&s,sizeof(s))&&readIntent(&intent,sizeof(intent))&&s.playing&&s.position_ms>150&&
         std::abs(s.position_ms-obs_source_media_get_time(media))<150&&std::abs(intent.position_ms-s.position_ms)<1&&intent.levels[3]>.1f;
 }));
 if(media)obs_source_media_play_pause(media,true);
 check("media_pause",media&&bound&&until([&]{return read(&s,sizeof(s))&&!s.playing&&readIntent(&intent,sizeof(intent))&&intent.levels[3]==0;}));
 if(media){obs_source_media_play_pause(media,false);obs_source_media_set_time(media,3000);}
 check("media_seek",media&&bound&&until([&]{return read(&s,sizeof(s))&&s.playing&&s.position_ms>=2900&&s.position_ms<3900;}));
 if(media)obs_source_media_set_time(media,2800);
 check("media_shader_pulse",bound&&until([&]{
  if(!read(&s,sizeof(s))||s.position_ms<3000||s.position_ms>3200)return false;
  auto p=pixel(source);
  blog(LOG_INFO,"TRANSPORTPIXELS media_authored=%d,%d,%d",p[0],p[1],p[2]);
  return p[2]>130;
 }));
 if(media){obs_source_media_set_time(media,300);}
 check("media_backward_seek",media&&bound&&until([&]{return read(&s,sizeof(s))&&s.playing&&s.position_ms>=250&&s.position_ms<950;}));
 if(media){
  auto *d=obs_source_get_settings(media);
  obs_data_set_string(d,"local_file",qgetenv("SYNAPSE_TEST_WAV_ALT").constData());
  obs_source_update(media,d);obs_data_release(d);obs_source_media_restart(media);
 }
 check("media_changed_file_unavailable",bound&&until([&]{return !read(&s,sizeof(s))&&!readIntent(&intent,sizeof(intent));}));
 bool rebound=false;
 if(media)QMetaObject::invokeMethod(dock,"bindMusicMediaSource",Qt::DirectConnection,Q_RETURN_ARG(bool,rebound),Q_ARG(QString,QString::fromUtf8(obs_source_get_uuid(media))));
 check("media_explicit_rebind",rebound&&until([&]{return read(&s,sizeof(s))&&s.playing;}));
 if(media){
  auto*d=obs_source_get_settings(media);obs_data_set_int(d,"speed_percent",150);obs_source_update(media,d);obs_data_release(d);
 }
 bool speedAccepted=false;
 if(media)QMetaObject::invokeMethod(dock,"bindMusicMediaSource",Qt::DirectConnection,Q_RETURN_ARG(bool,speedAccepted),Q_ARG(QString,QString::fromUtf8(obs_source_get_uuid(media))));
 check("media_reject_nonunit_speed",!speedAccepted&&until([&]{return !read(&s,sizeof(s));}));
 if(media){
  auto*d=obs_source_get_settings(media);obs_data_set_int(d,"speed_percent",100);obs_source_update(media,d);obs_data_release(d);obs_source_media_restart(media);
 }
 check("media_clock_recovered",bound&&until([&]{return read(&s,sizeof(s))&&s.playing;}));
 if(media)obs_source_media_stop(media);
 check("media_stop_unavailable",bound&&until([&]{return !read(&s,sizeof(s))&&!readIntent(&intent,sizeof(intent));}));
 if(media){obs_source_remove(media);obs_source_release(media);}
 settle();check("media_removed_no_scheduler_fallback",bound&&!read(&s,sizeof(s))&&!readIntent(&intent,sizeof(intent)));
 QMetaObject::invokeMethod(dock,"clearMusicIntent",Qt::DirectConnection);settle();
 check("media_scheduler_untouched",read(&s,sizeof(s))&&s.position_ms==750&&!s.playing);
 set(false);settle();expect("opt_out_restores",0,0,0);
 // Actual Spatial Studio on a real OBS source, using the same Timeline provider.
 auto *baseSettings=obs_data_create();
 obs_data_set_int(baseSettings,"width",128);obs_data_set_int(baseSettings,"height",128);
 obs_data_set_int(baseSettings,"color",0xffa040e0);
 auto *base=obs_source_create("color_source_v3","Spatial camera base",baseSettings,nullptr);
 obs_data_release(baseSettings);
 auto *pathSettings=obs_data_create();
 obs_data_set_int(pathSettings,"preset",-1);obs_data_set_int(pathSettings,"preset_schema",2);
 obs_data_set_string(pathSettings,"shader_file","shaders/root/filter.spatial_studio.effect");
 obs_data_set_bool(pathSettings,"timeline_music_clock",true);
 obs_data_set_bool(pathSettings,"param_path_enabled",true);
 obs_data_set_int(pathSettings,"param_path_clock",2);
 obs_data_set_int(pathSettings,"param_path_easing",0);
 obs_data_set_double(pathSettings,"param_path_x",2.2);
 obs_data_set_double(pathSettings,"param_path_yaw",0);
 obs_data_set_double(pathSettings,"param_path_progress",0);
 auto *pathFilter=obs_source_create("hypershader_filter","Spatial camera path",pathSettings,nullptr);
 obs_data_release(pathSettings);
 bool spatialReady=base&&pathFilter;
 check("spatial_modules",spatialReady);
 if(spatialReady){
   obs_source_filter_add(base,pathFilter);obs_source_inc_showing(base);
   QMetaObject::invokeMethod(dock,"onBpmChanged",Qt::DirectConnection,Q_ARG(double,120.0));
   seek(0);QTest::qWait(1600);
   for(int i=0;i<8;i++){pixel(base);QTest::qWait(35);}
   auto setting=[&](const char*key,int value){
     auto*d=obs_source_get_settings(pathFilter);
     obs_data_set_int(d,key,value);obs_source_update(pathFilter,d);obs_data_release(d);
   };
   auto manual=[&](double phase){
     auto*d=obs_source_get_settings(pathFilter);
     obs_data_set_int(d,"param_path_clock",0);obs_data_set_double(d,"param_path_progress",phase);
     obs_source_update(pathFilter,d);obs_data_release(d);settle();return pixel(base);
   };
   auto a=manual(0),b=manual(1);
   check("spatial_manual_distinct",a!=b&&a[0]>=0&&b[0]>=0);
   manual(0);setting("param_path_clock",2);seek(0);settle();check("spatial_bar_start",pixel(base)==a);
   seek(1000);settle();check("spatial_bar_end",pixel(base)==b);
   settle();check("spatial_pause",pixel(base)==b);
   seek(2000);settle();check("spatial_wrap",pixel(base)==a);
   seek(1000);settle();os_sleep_ms(160);check("spatial_stale_fallback",pixel(base)==a);
   settle();check("spatial_recover",pixel(base)==b);
   obs_source_dec_showing(base);obs_source_filter_remove(base,pathFilter);
 }else{
   for(const char*key:{"spatial_manual_distinct","spatial_bar_start","spatial_bar_end","spatial_pause","spatial_wrap","spatial_stale_fallback","spatial_recover"})check(key,false);
 }
 if(pathFilter)obs_source_release(pathFilter);
 if(base)obs_source_release(base);
 // Actual Pattern Studio: deterministic periodic motion from the native
 // beat/bar clock, with the manual time retained as the missing-clock fallback.
 auto*patternBaseCfg=obs_data_create();
 obs_data_set_int(patternBaseCfg,"width",128);obs_data_set_int(patternBaseCfg,"height",128);
 obs_data_set_int(patternBaseCfg,"color",0xff0000ff);
 auto*patternBase=obs_source_create("color_source_v3","Pattern clock base",patternBaseCfg,nullptr);
 obs_data_release(patternBaseCfg);
 auto*patternCfg=obs_data_create();
 obs_data_set_int(patternCfg,"preset",-1);obs_data_set_int(patternCfg,"preset_schema",2);
 obs_data_set_string(patternCfg,"shader_file","shaders/root/filter.pattern_studio.effect");
 obs_data_set_bool(patternCfg,"timeline_music_clock",true);
 obs_data_set_int(patternCfg,"param_motion_clock",1);
 obs_data_set_int(patternCfg,"param_a_source",2);
 obs_data_set_double(patternCfg,"param_a_scale",1);
 obs_data_set_double(patternCfg,"param_a_shading",0);
 obs_data_set_double(patternCfg,"param_a_travel_x",.5);
 obs_data_set_double(patternCfg,"param_a_travel_rate",1);
 obs_data_set_int(patternCfg,"param_a_easing",0);
 auto*patternFilter=obs_source_create("hypershader_filter","Pattern musical motion",patternCfg,nullptr);
 obs_data_release(patternCfg);
 bool patternReady=patternBase&&patternFilter;
 check("pattern_modules",patternReady);
 if(patternReady){
   obs_source_filter_add(patternBase,patternFilter);obs_source_inc_showing(patternBase);
   seek(0);QTest::qWait(1600);
   for(int i=0;i<8;i++){pixel(patternBase);QTest::qWait(35);}
   auto patternClock=[&](int mode,double time){
     auto*d=obs_source_get_settings(patternFilter);
     obs_data_set_int(d,"param_motion_clock",mode);obs_data_set_double(d,"param_manual_time",time);
     obs_source_update(patternFilter,d);obs_data_release(d);settle();return pixel(patternBase);
   };
   auto a=patternClock(1,0),b=patternClock(1,.5);
   check("pattern_manual_distinct",a!=b&&a[0]>=0&&b[0]>=0);
   patternClock(3,0);seek(0);settle();check("pattern_bar_start",pixel(patternBase)==a);
   seek(1000);settle();check("pattern_bar_half",pixel(patternBase)==b);
   settle();check("pattern_pause",pixel(patternBase)==b);
   seek(2000);settle();check("pattern_bar_wrap",pixel(patternBase)==a);
   seek(1000);settle();os_sleep_ms(160);check("pattern_stale_fallback",pixel(patternBase)==a);
   settle();check("pattern_recover",pixel(patternBase)==b);
   patternClock(2,0);seek(250);settle();check("pattern_beat_half",pixel(patternBase)==b);
   seek(500);settle();check("pattern_beat_wrap",pixel(patternBase)==a);
   obs_source_dec_showing(patternBase);obs_source_filter_remove(patternBase,patternFilter);
 }else{
   for(const char*key:{"pattern_manual_distinct","pattern_bar_start","pattern_bar_half","pattern_pause","pattern_bar_wrap","pattern_stale_fallback","pattern_recover","pattern_beat_half","pattern_beat_wrap"})check(key,false);
 }
 if(patternFilter)obs_source_release(patternFilter);
 if(patternBase)obs_source_release(patternBase);
 // Route authored structural intent into bounded shader parameters.
 // No clock-follow or PCM capture is needed for a semantic route.
 QTemporaryFile structural;
 bool structuralLoaded=false;
 if(structural.open()){
  structural.write(R"([{"id":"chorus","type":"chorus_power_moment","timeMs":0,"durationMs":8000,"strength":1},{"id":"breakdown","type":"breakdown_relief","timeMs":0,"durationMs":8000,"strength":0.5}])");structural.flush();
  QMetaObject::invokeMethod(dock,"importMusicIntentFile",Qt::DirectConnection,Q_RETURN_ARG(bool,structuralLoaded),Q_ARG(QString,structural.fileName()));
 }
 control("pause");seek(0);
 const char *semanticPath="shaders/tests/semantic_probe.effect";
 auto *semSettings=obs_data_create(); // migrate custom file to the correct preset
 obs_data_set_string(semSettings,"shader_file",semanticPath);obs_data_set_int(semSettings,"source_width",128);obs_data_set_int(semSettings,"source_height",128);
 obs_data_set_double(semSettings,"param_amount",.25);
 auto *sem=obs_source_create("hypershader_source","Semantic shader",semSettings,nullptr);
 obs_data_release(semSettings);
 check("semantic_source",sem&&structuralLoaded);
 if(sem){
  obs_source_inc_showing(sem);QTest::qWait(1300);for(int i=0;i<5;i++){pixel(sem);QTest::qWait(35);}
  auto baseline=pixel(sem);check("semantic_base",std::abs(baseline[0]-64)<=3);
  {
   ShaderPerformancePanel panel([&]{return QString::fromUtf8(obs_source_get_uuid(sem));});
   panel.resize(420,740);panel.show();panel.refresh(true);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTest::qWait(100);
   auto *scroll=panel.findChild<QScrollArea*>();auto *form=scroll?scroll->widget():nullptr;auto *param=form?form->findChild<QComboBox*>("hsModParameter"):nullptr;auto *driver=form?form->findChild<QComboBox*>("hsModDriver"):nullptr;auto *bind=form?form->findChild<QPushButton*>("hsModBind"):nullptr;auto *depth=form?form->findChild<QDoubleSpinBox*>("hsModDepth"):nullptr;
   bool ui=param&&driver&&bind&&depth&&driver->count()==HS_MOD_FORMULA+1&&driver->itemText(15).contains("chorus");
   if(ui){param->setCurrentIndex(param->findData("param_amount"));driver->setCurrentIndex(15);depth->setValue(50);ui=bind->isEnabled();if(ui)bind->click();}
   settle();auto *d=obs_source_get_settings(sem);
   check("semantic_ui_bind",ui&&obs_data_get_int(d,"perf_mod_source")==15&&!obs_data_get_bool(d,"timeline_music_clock")&&obs_data_get_double(d,"param_amount")==.25);obs_data_release(d);
   control("start");settle();auto p=pixel(sem);blog(LOG_INFO,"TRANSPORTPIXELS semantic_chorus=%d,%d,%d",p[0],p[1],p[2]);check("semantic_chorus_pixels",p[0]>165&&p[2]==0);
   control("pause");settle();check("semantic_pause",std::abs(pixel(sem)[0]-64)<=3);
   seek(0);panel.refresh(true);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTest::qWait(50);form=panel.findChild<QScrollArea*>()->widget();driver=form->findChild<QComboBox*>("hsModDriver");bind=form->findChild<QPushButton*>("hsModBind");
   if(driver&&bind){driver->setCurrentIndex(16);bind->click();}
   control("start");settle();p=pixel(sem);blog(LOG_INFO,"TRANSPORTPIXELS semantic_breakdown=%d,%d,%d",p[0],p[1],p[2]);check("semantic_breakdown_pixels",p[0]>110&&p[0]<135&&p[2]==0);
   os_sleep_ms(160);check("semantic_stale",std::abs(pixel(sem)[0]-64)<=3);
   settle();check("semantic_recovered",pixel(sem)[0]>105);
   QMetaObject::invokeMethod(dock,"clearMusicIntent",Qt::DirectConnection);settle();check("semantic_clear",std::abs(pixel(sem)[0]-64)<=3);
   d=obs_source_get_settings(sem);check("semantic_saved_base",obs_data_get_double(d,"param_amount")==.25&&obs_data_get_int(d,"perf_mod_source")==16);obs_data_release(d);
  }
  obs_source_dec_showing(sem);obs_source_remove(sem);obs_source_release(sem);
 }else for(const char *key:{"semantic_base","semantic_ui_bind","semantic_chorus_pixels","semantic_pause","semantic_breakdown_pixels","semantic_stale","semantic_recovered","semantic_clear","semantic_saved_base"})check(key,false);
 control("pause");
 QMetaObject::invokeMethod(dock,"importMusicIntentFile",Qt::DirectConnection,Q_RETURN_ARG(bool,structuralLoaded),Q_ARG(QString,structural.fileName()));
 seek(0);
 auto *color=obs_data_create();obs_data_set_int(color,"width",128);obs_data_set_int(color,"height",128);
 obs_data_set_int(color,"color",0xff0000ff);auto *ta=obs_source_create("color_source_v3","Semantic transition A",color,nullptr);
 obs_data_set_int(color,"color",0xffff0000);auto *tb=obs_source_create("color_source_v3","Semantic transition B",color,nullptr);obs_data_release(color);
 const char *trPath="shaders/tests/semantic_transition.effect";
 auto *tc=obs_data_create();obs_data_set_string(tc,"shader_file",trPath);obs_data_set_double(tc,"param_amount",.25);
 obs_data_set_string(tc,"perf_mod_shader",trPath);obs_data_set_string(tc,"perf_mod_param","param_amount");
 obs_data_set_int(tc,"perf_mod_source",15);obs_data_set_double(tc,"perf_mod_depth",.5);
 auto *tr=obs_source_create("hypershader_transition","Semantic transition",tc,nullptr);obs_data_release(tc);
 bool transitionReady=ta&&tb&&tr&&structuralLoaded;
 check("semantic_transition_created",transitionReady);
 if(transitionReady){
  auto *oldOutput=obs_get_output_source(0);
  obs_source_inc_showing(ta);obs_source_inc_showing(tb);obs_source_inc_showing(tr);
  obs_transition_set_size(tr,128,128);obs_transition_set(tr,ta);obs_set_output_source(0,tr);
  QTest::qWait(1400);for(int i=0;i<5;i++){pixel(tr);QTest::qWait(35);}
  bool started=obs_transition_start(tr,OBS_TRANSITION_MODE_MANUAL,5000,tb);
  obs_transition_set_manual_torque(tr,0,0);obs_transition_set_manual_time(tr,.5f);
  settle();auto before=pixel(tr);check("semantic_transition_baseline",started&&std::abs(before[0]-64)<=3&&std::abs(before[1]-128)<=4);
  control("start");settle();auto during=pixel(tr);blog(LOG_INFO,"TRANSPORTPIXELS semantic_transition=%d,%d,%d",during[0],during[1],during[2]);
  check("semantic_transition_live",during[0]>165&&std::abs(during[1]-before[1])<=2);
  control("pause");settle();check("semantic_transition_pause",pixel(tr)==before);
  auto *saved=obs_source_get_settings(tr);check("semantic_transition_base_preserved",obs_data_get_double(saved,"param_amount")==.25&&obs_data_get_int(saved,"perf_mod_source")==15);obs_data_release(saved);
  obs_set_output_source(0,oldOutput);if(oldOutput)obs_source_release(oldOutput);
  obs_transition_clear(tr);obs_source_dec_showing(tr);obs_source_dec_showing(ta);obs_source_dec_showing(tb);
 }else for(const char *key:{"semantic_transition_baseline","semantic_transition_live","semantic_transition_pause","semantic_transition_base_preserved"})check(key,false);
 if(tr){obs_source_remove(tr);obs_source_release(tr);}if(ta){obs_source_remove(ta);obs_source_release(ta);}if(tb){obs_source_remove(tb);obs_source_release(tb);}
 QMetaObject::invokeMethod(dock,"clearMusicIntent",Qt::DirectConnection);
 obs_source_dec_showing(source);obs_source_remove(source);obs_source_release(source);
 QTest::qWait(300);main->close();
}
static void event(obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(2300,qApp,run);}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){obs_frontend_remove_event_callback(event,nullptr);}
