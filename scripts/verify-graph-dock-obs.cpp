#include <QMenu>
// Test-only OBS module. Exercise the actual loaded dock and actual runtime.
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <QApplication>
#include <QMainWindow>
#include <QDockWidget>
#include <QTabWidget>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QGraphicsView>
#include <QGraphicsProxyWidget>
#include <QDoubleSpinBox>
#include <QTimer>
#include <QTest>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QScreen>
#include <QPixmap>
#include <QImage>
#include <QTemporaryFile>
#include <functional>
#include <array>
#include <cmath>
OBS_DECLARE_MODULE()
static void check(const char *name,bool ok){blog(ok?LOG_INFO:LOG_ERROR,"GRAPH_DOCK_CHECK %s=%d",name,ok);}
static bool until(const std::function<bool()> &ready,int ms=8000){
 QElapsedTimer time;time.start();
 while(time.elapsed()<ms){if(ready())return true;QTest::qWait(25);}
 return ready();
}
static QString shaderPath(obs_source_t *source){auto*d=obs_source_get_settings(source);QString v=QString::fromUtf8(obs_data_get_string(d,"shader_file"));obs_data_release(d);return v;}
static std::array<int,4> pixel(obs_source_t *source){
 std::array<int,4> result{-1,-1,-1,-1};
 obs_enter_graphics();
 auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*st=gs_stagesurface_create(128,128,GS_RGBA);
 if(t&&st&&gs_texrender_begin(t,128,128)){
  vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);
  obs_source_video_render(source);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
  gs_stage_texture(st,gs_texrender_get_texture(t));uint8_t*p=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(st,&p,&pitch)){auto*q=p+64*pitch+64*4;result={q[0],q[1],q[2],q[3]};gs_stagesurface_unmap(st);}
 }
 if(st)gs_stagesurface_destroy(st);if(t)gs_texrender_destroy(t);obs_leave_graphics();return result;
}
static void run(){
 auto*main=static_cast<QMainWindow*>(obs_frontend_get_main_window());
 auto*dock=main->findChild<QDockWidget*>("ShaderBuilderDock");
 auto*tabs=dock?dock->findChild<QTabWidget*>("shaderBuilderTabs"):nullptr;
 auto*panel=dock?dock->findChild<QWidget*>("hsNativeGraphPanel"):nullptr;
 check("registered",dock&&tabs&&panel);
 if(!dock||!tabs||!panel){main->close();return;}
 check("lazy_no_canvas",!panel->findChild<QGraphicsView*>("hsNativeGraphCanvas"));
 auto make=[](const char*name){
  auto*d=obs_data_create();obs_data_set_string(d,"shader_file","shaders/root/source.texture_channel_pack.effect");
  obs_data_set_int(d,"source_width",128);obs_data_set_int(d,"source_height",128);
  auto*s=obs_source_create("hypershader_source",name,d,nullptr);obs_data_release(d);
  if(s)obs_source_inc_showing(s);return s;
 };
 auto*a=make("Graph target A"),*b=make("Graph untouched B");
 if(!a||!b){check("fixture_sources",false);if(a)obs_source_release(a);if(b)obs_source_release(b);main->close();return;}
 check("fixture_sources",true);
 auto beforeA=shaderPath(a),beforeB=shaderPath(b);
 dock->show();tabs->setCurrentWidget(panel);
 auto*build=panel->findChild<QPushButton*>("hsNativeGraphBuild");
 auto*status=dock->findChild<QLabel*>("shaderBuilderCompileStatus");
 auto*editor=dock->findChild<QPlainTextEdit*>("shaderBuilderCodeEditor");
 auto*apply=dock->findChild<QPushButton*>("shaderBuilderApplyButton");
 auto*refresh=dock->findChild<QPushButton*>("shaderBuilderTargetRefresh");
 auto*list=dock->findChild<QListWidget*>("activeShaderInstances");
 bool ready=build&&status&&editor&&apply&&refresh&&list&&until([&]{return build->isEnabled()&&panel->findChild<QGraphicsView*>("hsNativeGraphCanvas");});
 check("catalog",ready);
 if(ready){
  auto*view=panel->findChild<QGraphicsView*>("hsNativeGraphCanvas");
  auto findValue=[&](const char*key)->QDoubleSpinBox*{
   for(auto*item:view->scene()->items())if(auto*proxy=qgraphicsitem_cast<QGraphicsProxyWidget*>(item)){
    if(proxy->widget())if(auto*s=proxy->widget()->findChild<QDoubleSpinBox*>(QString("hsGraphValue_")+key))return s;
   }return nullptr;
  };
  auto*r=findValue("r"),*g=findValue("g"),*blue=findValue("b"),*alpha=findValue("a");
  bool edits=r&&g&&blue&&alpha;check("native_controls",edits);
  auto replay=[&](const QString&label){for(auto*menu:panel->findChildren<QMenu*>())for(auto*action:menu->actions())if(action->text()==label){action->trigger();return true;}return false;};
  bool history=false;
  if(edits){auto old=r->value();r->setValue(.625);
   history=replay("Undo")&&r->value()==old&&replay("Redo")&&r->value()==.625;
   g->setValue(.25);blue->setValue(.125);alpha->setValue(1);}
  check("parameter_history",history);
  auto*previewButton=panel->findChild<QPushButton*>("hsNativeGraphPreview");
  auto*previewStatus=panel->findChild<QLabel*>("hsGraphPreviewStatus");
  bool previewReady=false,previewPixel=false,secondPixel=false,previewStopped=false;
  if(previewButton&&previewStatus){
   dock->setFloating(true);dock->resize(650,800);QTest::qWait(150);
   previewButton->click();
   previewReady=until([&]{return previewStatus->text().startsWith("Preview running");},12000);
   auto sample=[&](int red,int green,int blue){
    auto*surface=panel->findChild<QWidget*>("hsGraphPreviewSurface");
    if(!surface||!surface->isVisible()||!surface->screen())return false;
    auto img=surface->screen()->grabWindow(surface->winId()).toImage();
    if(img.isNull())return false;
    auto c=img.pixelColor(img.width()/2,img.height()/2);
    return std::abs(c.red()-red)<=6&&std::abs(c.green()-green)<=6&&std::abs(c.blue()-blue)<=6;
   };
   previewPixel=previewReady&&until([&]{return sample(159,64,32);},3000);
   if(edits&&previewReady){r->setValue(.125);g->setValue(.75);blue->setValue(.5);
    previewButton->click();
    secondPixel=until([&]{return previewStatus->text().startsWith("Preview running")&&sample(32,191,128);},12000);
    r->setValue(.625);g->setValue(.25);blue->setValue(.125);
   }
   dock->hide();QTest::qWait(150);dock->show();QTest::qWait(100);
   auto*surface=panel->findChild<QWidget*>("hsGraphPreviewSurface");
   previewStopped=surface&&!surface->isVisible()&&previewStatus->text().contains("stopped",Qt::CaseInsensitive);
  }
  check("preview_ready",previewReady);
  check("preview_window_pixels",previewPixel);
  check("preview_refresh_pixels",secondPixel);
  check("preview_released_on_hide",previewStopped);
  check("preview_no_live_mutation",shaderPath(a)==beforeA&&shaderPath(b)==beforeB);
  refresh->click();
  for(int i=0;i<list->count();++i)if(list->item(i)->data(Qt::UserRole).toString()==QString::fromUtf8(obs_source_get_uuid(a)))list->setCurrentRow(i);
  bool selected=list->currentItem()&&list->currentItem()->data(Qt::UserRole).toString()==QString::fromUtf8(obs_source_get_uuid(a));
  check("target_selected",selected);
  editor->setPlainText("// preexisting unsaved draft");
  int ticks=0;QTimer heartbeat;heartbeat.setInterval(1);QObject::connect(&heartbeat,&QTimer::timeout,[&]{++ticks;});heartbeat.start();
  QElapsedTimer click;click.start();build->click();bool returnsFast=click.elapsed()<100&&ticks==0&&!build->isEnabled();
  bool validated=until([&]{return status->text().startsWith("Native validation passed");},12000);
  heartbeat.stop();
  check("async_ui",returnsFast&&ticks>0);
  check("native_validation",validated&&tabs->tabText(tabs->currentIndex())=="Builder"&&editor->toPlainText().contains("0.625"));
  check("preflight_unchanged",shaderPath(a)==beforeA&&shaderPath(b)==beforeB);
  auto*m=obs_get_module("hypershader");char*path=m?obs_module_get_config_path(m,"shader-drafts"):nullptr;
  bool oldDraft=false,newDraft=false;
  if(path){QDir dir(QString::fromUtf8(path));bfree(path);for(auto f:dir.entryList({"*.json"},QDir::Files)){
   QFile file(dir.filePath(f));if(file.open(QIODevice::ReadOnly)){auto data=file.readAll();oldDraft|=data.contains("preexisting unsaved draft");newDraft|=data.contains("0.625");}
  }}
  check("draft_recovery",oldDraft&&newDraft);
  if(validated&&selected){
   apply->click();
   bool applied=until([&]{return status->text().startsWith("Submitted revision compiled successfully");},12000);
   check("explicit_apply",applied&&shaderPath(a).startsWith("managed/builder-applied/")&&shaderPath(b)==beforeB);
   std::array<int,4> p{};
   bool rendered=until([&]{p=pixel(a);return std::abs(p[0]-159)<=3&&std::abs(p[1]-64)<=3&&std::abs(p[2]-32)<=3&&p[3]>=250;},3000);
   blog(LOG_INFO,"GRAPH_DOCK_PIXEL %d,%d,%d,%d",p[0],p[1],p[2],p[3]);check("actual_pixels",rendered);
  }else{check("explicit_apply",false);check("actual_pixels",false);}
  tabs->setCurrentWidget(panel);QTest::qWait(150);dock->hide();QTest::qWait(100);
  check("optional_dock",!dock->isVisible());dock->show();
  check("reopen_graph",panel->findChild<QGraphicsView*>("hsNativeGraphCanvas")==view);
  // A second fixture drives time through a shader graph; check actual
  // changing display pixels without clicking Preview again.
  auto *module=obs_get_module("hypershader");
  auto countRevisions=[&](){
   char *p=module?obs_module_get_config_path(module,"builder-applied"):nullptr;
   int n=-1;if(p){n=QDir(QString::fromUtf8(p)).entryList({"*.effect"},QDir::Files).size();bfree(p);}return n;
  };
  const int revisionCount=countRevisions();
  QTemporaryFile animated(QDir::tempPath()+"/hs-animated-XXXXXX.hsgraph");
  bool loaded=false;
  if(animated.open()){
   animated.write(R"JSON({"version":1,"name":"Time preview","nodes":[{"id":"node_1","type":"input_time","position":{"x":0,"y":0},"values":{}},{"id":"node_2","type":"math_cos","position":{"x":220,"y":0},"values":{}},{"id":"node_3","type":"output_color","position":{"x":460,"y":0},"values":{}}],"edges":[{"from":{"nodeId":"node_1","port":"output"},"to":{"nodeId":"node_2","port":"x"}},{"from":{"nodeId":"node_2","port":"result"},"to":{"nodeId":"node_3","port":"color"}}]})JSON");
   animated.flush();
   bool requested=false;
   auto *graphStatus=panel->findChild<QLabel*>("hsNativeGraphStatus");
   const bool invoked=QMetaObject::invokeMethod(panel,"importConfirmedGraphFile",Qt::DirectConnection,
       Q_RETURN_ARG(bool,requested),Q_ARG(QString,animated.fileName()));
   loaded=invoked&&requested&&graphStatus&&until([&]{return graphStatus->text()=="Graph loaded";});

  }
  int lo=255,hi=0;
  if(loaded&&previewButton&&previewStatus){
   previewButton->click();
   if(until([&]{return previewStatus->text().startsWith("Preview running");},12000)){
    auto *surface=panel->findChild<QWidget*>("hsGraphPreviewSurface");
    for(int i=0;i<30;i++){
     if(surface&&surface->isVisible()&&surface->screen()){
      auto img=surface->screen()->grabWindow(surface->winId()).toImage();
      if(!img.isNull()){
       int r=img.pixelColor(img.width()/2,img.height()/2).red();
       lo=std::min(lo,r);hi=std::max(hi,r);
      }
     }
     QTest::qWait(90);
    }
   }
  }
  blog(LOG_INFO,"GRAPH_DOCK_ANIMATION_RANGE %d..%d",lo,hi);
  check("preview_time_animation",loaded&&hi-lo>30);
  tabs->setCurrentIndex(0);QTest::qWait(150);
  check("preview_revision_cleanup",revisionCount>=0&&countRevisions()==revisionCount);
  tabs->setCurrentWidget(panel);QTest::qWait(50);
  if(previewButton)previewButton->click();
  dock->hide();QTest::qWait(500);
  dock->show();QTest::qWait(150);
  auto *surface=panel->findChild<QWidget*>("hsGraphPreviewSurface");
  check("preview_cancel_pending",surface&&!surface->isVisible()&&countRevisions()==revisionCount);
  dock->hide();
 }
 // Native particle authoring: real QtNodes controls, native filtered preview,
 // managed revision validation and explicit application to an attached filter.
 auto*particles=dock->findChild<QWidget*>("hsNativeParticlePanel");
 check("particle_tab_registered",particles!=nullptr);
 check("particle_lazy",particles&&!particles->findChild<QGraphicsView*>("hsParticleGraphCanvas"));
 auto*particleBase=make("Particle target parent");
 auto*particleFilter=particleBase?obs_source_create("hypershader_filter","Particle target filter",nullptr,nullptr):nullptr;
 if(particleBase&&particleFilter)obs_source_filter_add(particleBase,particleFilter);
 bool particleControls=false,particlePreview=false,particleNoMutation=false,particleValidated=false,particleApplied=false,particlePixels=false,particleInvalid=false,particleExtended=false,particleCurve=false,particleSpritePreview=false;
 if(particles&&particleBase&&particleFilter){
  auto beforeA2=shaderPath(a),beforeB2=shaderPath(b),beforeFilter=shaderPath(particleFilter);
  dock->show();tabs->setCurrentWidget(particles);
  auto*canvas=particles->findChild<QGraphicsView*>("hsParticleGraphCanvas");
  auto*build=particles->findChild<QPushButton*>("hsParticleBuild");
  auto*previewButton=particles->findChild<QPushButton*>("hsParticlePreview");
  auto*previewStatus=particles->findChild<QLabel*>("hsParticlePreviewStatus");
  auto*previewSurface=particles->findChild<QWidget*>("hsGraphPreviewSurface");
  auto value=[&](const char*key)->QDoubleSpinBox*{
   if(canvas)for(auto*item:canvas->scene()->items())if(auto*proxy=qgraphicsitem_cast<QGraphicsProxyWidget*>(item)){
    if(proxy->widget())if(auto*s=proxy->widget()->findChild<QDoubleSpinBox*>(QString("hsGraphValue_")+key))return s;
   }
   return nullptr;
  };
  auto*rate=value("emission_rate"),*gravity=value("gravity_y"),*life=value("lifetime"),*radius=value("particle_size");
  particleControls=rate&&gravity&&life&&radius&&rate->maximum()==120&&gravity->minimum()==-2&&life->minimum()==.1&&radius->maximum()==.08;
  if(particleControls&&build&&previewButton&&previewStatus&&previewSurface){
   particleExtended=value("emitter2_rate")&&value("emitter2_shape")&&value("collision_mode")&&value("turbulence")&&value("audio_emit_gain")&&value("sprite_texture")&&value("alpha_curve_mid")&&value("size_curve_mid");
   auto widget=[&](const char*key)->QWidget*{
    if(canvas)for(auto*item:canvas->scene()->items())if(auto*proxy=qgraphicsitem_cast<QGraphicsProxyWidget*>(item)){
     if(proxy->widget())if(auto*w=proxy->widget()->findChild<QWidget*>(key))return w;
    }return nullptr;
   };
   auto *curve=widget("hsParticleCurve_alpha_curve");
   auto *sizeCurve=widget("hsParticleCurve_size_curve");
   if(curve&&sizeCurve&&value("alpha_curve_mid")&&value("size_curve_mid")){
    QTest::mouseClick(curve,Qt::LeftButton,Qt::NoModifier,QPoint(curve->width()/2,curve->height()-19));
    QTest::mouseClick(sizeCurve,Qt::LeftButton,Qt::NoModifier,QPoint(sizeCurve->width()/2,9));
    particleCurve=value("alpha_curve_mid")->value()<.1&&value("size_curve_mid")->value()>1.9;
    value("alpha_curve_mid")->setValue(1);value("size_curve_mid")->setValue(1);
   }

   auto replay=[&](const QString&label){for(auto*menu:particles->findChildren<QMenu*>())for(auto*action:menu->actions())if(action->text()==label){action->trigger();return true;}return false;};
   const auto oldRate=rate->value();rate->setValue(90);
   check("particle_parameter_history",replay("Undo")&&rate->value()==oldRate&&replay("Redo")&&rate->value()==90);
   gravity->setValue(0);life->setValue(2);radius->setValue(.04);
   for(auto key:{"color_r","color_b","end_r","end_b"})if(auto*s=value(key))s->setValue(0);else particleControls=false;
   for(auto key:{"color_g","end_g"})if(auto*s=value(key))s->setValue(1);else particleControls=false;
   QTemporaryFile invalid(QDir::tempPath()+"/hs-invalid-XXXXXX.hsparticles");
   if(invalid.open()){
    invalid.write(R"JSON({"domain":"hypershader-particles","version":1,"name":"Broken","nodes":[],"edges":[]})JSON");invalid.flush();
    bool accepted=true;
    bool invoked=QMetaObject::invokeMethod(particles,"importConfirmedParticleFile",Qt::DirectConnection,Q_RETURN_ARG(bool,accepted),Q_ARG(QString,invalid.fileName()));
    particleInvalid=invoked&&!accepted&&value("emission_rate")==rate&&rate->value()==90;
   }
   previewButton->click();
   auto greenWindow=[&]{
    if(!previewSurface->isVisible()||!previewSurface->screen())return false;
    auto img=previewSurface->screen()->grabWindow(previewSurface->winId()).toImage();
    if(img.isNull())return false;
    int count=0;
    for(int y=0;y<img.height();y+=2)for(int x=0;x<img.width();x+=2){
     auto c=img.pixelColor(x,y);count+=c.green()>60&&c.green()>c.red()+40&&c.green()>c.blue()+40;
    }
    return count>8;
   };
   particlePreview=until([&]{return previewStatus->text().startsWith("Preview running")&&greenWindow();},10000);
   if(particlePreview&&value("sprite_texture")){
    QTemporaryFile png(QDir::tempPath()+"/hs-preview-sprite-XXXXXX.png");
    if(png.open()){
     const QString path=png.fileName();png.close();
     QImage transparent(16,16,QImage::Format_RGBA8888);transparent.fill(Qt::transparent);
     bool accepted=false;
     const bool invoked=transparent.save(path)&&QMetaObject::invokeMethod(particles,"setPreviewSpriteFile",Qt::DirectConnection,Q_RETURN_ARG(bool,accepted),Q_ARG(QString,path));
     if(invoked&&accepted){
      value("sprite_texture")->setValue(1);previewButton->click();
      const bool ready=until([&]{return previewStatus->text().startsWith("Preview running");},10000);
      QTest::qWait(1100);bool masked=ready&&!greenWindow();
      bool cleared=false;
      QMetaObject::invokeMethod(particles,"setPreviewSpriteFile",Qt::DirectConnection,Q_RETURN_ARG(bool,cleared),Q_ARG(QString,QString()));
      previewButton->click();
      bool restored=until([&]{return previewStatus->text().startsWith("Preview running")&&greenWindow();},10000);
      particleSpritePreview=masked&&cleared&&restored;
      value("sprite_texture")->setValue(0);
     }
    }
   }

   particleNoMutation=shaderPath(a)==beforeA2&&shaderPath(b)==beforeB2&&shaderPath(particleFilter)==beforeFilter;
   auto*status=dock->findChild<QLabel*>("shaderBuilderCompileStatus");
   auto*editor=dock->findChild<QPlainTextEdit*>("shaderBuilderCodeEditor");
   auto*apply=dock->findChild<QPushButton*>("shaderBuilderApplyButton");
   auto*refresh=dock->findChild<QPushButton*>("shaderBuilderTargetRefresh");
   auto*list=dock->findChild<QListWidget*>("activeShaderInstances");
   if(status&&editor&&apply&&refresh&&list){
    refresh->click();
    for(int i=0;i<list->count();i++)if(list->item(i)->data(Qt::UserRole).toString()==QString::fromUtf8(obs_source_get_uuid(particleFilter)))list->setCurrentRow(i);
    const bool selected=list->currentItem()&&list->currentItem()->data(Qt::UserRole).toString()==QString::fromUtf8(obs_source_get_uuid(particleFilter));
    // A conflicting saved value must not override the baked recipe.
    auto*settings=obs_source_get_settings(particleFilter);obs_data_set_double(settings,"param_emission_rate",0);obs_source_update(particleFilter,settings);obs_data_release(settings);
    build->click();
    particleValidated=until([&]{return status->text().startsWith("Native validation passed");},12000)&&
      editor->toPlainText().contains("// @particle_value emission_rate 90.000000000")&&tabs->tabText(tabs->currentIndex())=="Builder";
    particleNoMutation=particleNoMutation&&shaderPath(particleFilter)==beforeFilter;
    if(particleValidated&&selected){
     apply->click();
     particleApplied=until([&]{return status->text().startsWith("Submitted revision compiled successfully");},12000)&&shaderPath(particleFilter).startsWith("managed/builder-applied/")&&shaderPath(a)==beforeA2&&shaderPath(b)==beforeB2;
     // Render actual filtered source into a stage surface. Scan all pixels
     // (the emitter moves, so a single center pixel is not an oracle).
     auto hasGreen=[&]{
      bool green=false;obs_enter_graphics();
      auto *target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto *stage=gs_stagesurface_create(128,128,GS_RGBA);
      if(target&&stage&&gs_texrender_begin(target,128,128)){
       vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);
       obs_source_video_render(particleBase);gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
       gs_stage_texture(stage,gs_texrender_get_texture(target));uint8_t*p=nullptr;uint32_t pitch=0;
       if(gs_stagesurface_map(stage,&p,&pitch)){int count=0;for(int y=0;y<128;y++)for(int x=0;x<128;x++){
        auto*q=p+y*pitch+4*x;count+=q[1]>60&&q[1]>q[0]+40&&q[1]>q[2]+40;
       }green=count>10;gs_stagesurface_unmap(stage);}
      }
      if(stage)gs_stagesurface_destroy(stage);if(target)gs_texrender_destroy(target);obs_leave_graphics();return green;
     };
     particlePixels=particleApplied&&until(hasGreen,5000);
    }
   }
  }
 }
 check("particle_controls",particleControls);
 check("particle_extended_controls",particleExtended);
 check("particle_curve_handle_edit",particleCurve);
 check("particle_sprite_preview",particleSpritePreview);
 check("particle_invalid_preserves_graph",particleInvalid);
 check("particle_native_preview",particlePreview);
 check("particle_no_live_mutation",particleNoMutation);
 check("particle_recipe_validation",particleValidated);
 check("particle_explicit_filter_apply",particleApplied);
 check("particle_applied_pixels",particlePixels);
 dock->hide();
 if(particleBase&&particleFilter)obs_source_filter_remove(particleBase,particleFilter);
 if(particleFilter)obs_source_release(particleFilter);
 if(particleBase){obs_source_dec_showing(particleBase);obs_source_remove(particleBase);obs_source_release(particleBase);}
 obs_source_dec_showing(a);obs_source_remove(a);obs_source_release(a);
 obs_source_dec_showing(b);obs_source_remove(b);obs_source_release(b);
 QTest::qWait(200);main->close();
}
static void event(obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(2200,qApp,run);}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){obs_frontend_remove_event_callback(event,nullptr);}
