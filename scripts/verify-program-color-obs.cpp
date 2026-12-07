#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include <QApplication>
#include <QMainWindow>
#include <QDockWidget>
#include <QTabWidget>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QAction>
#include <QTest>
#include <QMouseEvent>
#include <QTimer>
#include <QElapsedTimer>
#include <functional>
#include <cstdint>
OBS_DECLARE_MODULE()
static bool until(const std::function<bool()> &f,int ms=5000){
 QElapsedTimer t;t.start();while(t.elapsed()<ms){if(f())return true;QTest::qWait(25);}return f();
}
static int64_t color(obs_source_t*s,const char*k){
 if(!s)return -1;
 auto *d=obs_source_get_settings(s);auto v=obs_data_get_int(d,k);obs_data_release(d);return v;
}
static int32_t picked(){
 auto*m=obs_get_module("aftermarket");
 auto f=m?reinterpret_cast<int32_t(*)()>(os_dlsym(obs_get_module_lib(m),"aftermarket_program_color_v1")):nullptr;
 return f?f():-2;
}
static void run(){
 auto *main=static_cast<QMainWindow*>(obs_frontend_get_main_window());
 auto *preview=main->findChild<QWidget*>("preview");
 auto *pick=main->findChild<QToolButton*>("aftermarket-spatial-eyedropper");
 auto *toggle=main->findChild<QAction*>("toggleContextBar");
 auto *dock=main->findChild<QDockWidget*>("ShaderBuilderDock");
 auto *tabs=dock?dock->findChild<QTabWidget*>("shaderBuilderTabs"):nullptr;
 auto *list=dock?dock->findChild<QListWidget*>("activeShaderInstances"):nullptr;
 auto *refresh=dock?dock->findChild<QPushButton*>("shaderBuilderTargetRefresh"):nullptr;
 bool ready=preview&&pick&&toggle&&dock&&tabs&&list&&refresh;
 bool sampled=false,unchanged=false,applied=false,second=false,black=false;
 if(ready){
  main->activateWindow();toggle->setChecked(true);
  auto *scene=obs_frontend_get_current_scene();
  obs_video_info vi{};obs_get_video_info(&vi);
  auto *settings=obs_data_create();
  obs_data_set_int(settings,"color",0xff0000ffu);
  obs_data_set_int(settings,"width",vi.base_width);obs_data_set_int(settings,"height",vi.base_height);
  auto *parent=obs_source_create("color_source_v3","Program color fixture",settings,nullptr);
  obs_data_release(settings);
  auto make=[&](const char*n){
   auto*d=obs_data_create();obs_data_set_string(d,"shader_file","shaders/root/filter.sight_relight.effect");
   obs_data_set_bool(d,"sight_use_tracking",true);obs_data_set_int(d,"param_key_color",0xff808080u);
   obs_data_set_int(d,"param_fill_color",0xffabcdefu);
   auto*f=obs_source_create("hypershader_filter",n,d,nullptr);obs_data_release(d);
   if(f&&parent)obs_source_filter_add(parent,f);return f;
  };
  auto*a=make("Program color light A"),*b=make("Program color light B");
  if(scene&&parent&&a&&b){
   obs_scene_add(obs_scene_from_source(scene),parent);
   dock->hide();QTest::qWait(500);
   auto sample=[&](int32_t expected){
    if(!until([&]{return pick->isEnabled();}))return false;
    pick->click();
    QPointF p=preview->rect().center();
    QMouseEvent press(QEvent::MouseButtonPress,p,preview->mapToGlobal(p.toPoint()),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(preview,&press);
    QMouseEvent release(QEvent::MouseButtonRelease,p,preview->mapToGlobal(p.toPoint()),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(preview,&release);
    return until([&]{return picked()==expected;});
   };
   sampled=picked()==-1&&sample(0xff0000);
   unchanged=color(a,"param_key_color")==0xff808080u&&color(b,"param_key_color")==0xff808080u;
   dock->show();dock->setFloating(true);dock->resize(680,800);tabs->setCurrentIndex(0);refresh->click();
   auto uuid=QString::fromUtf8(obs_source_get_uuid(a));
   for(int i=0;i<list->count();++i)if(list->item(i)->data(Qt::UserRole).toString()==uuid){list->setCurrentRow(i);break;}
   auto button=[&](const QString&name)->QPushButton*{
    for(auto*w:dock->findChildren<QPushButton*>(name))if(w->isVisible()&&w->isEnabled())return w;
    return nullptr;
   };
   if(until([&]{return button("hsPicked_param_key_color");})){
    button("hsPicked_param_key_color")->click();
    applied=until([&]{return color(a,"param_key_color")==0xff0000ffu;})&&color(b,"param_key_color")==0xff808080u;
    if(until([&]{return button("hsPicked_param_fill_color");})){
     button("hsPicked_param_fill_color")->click();
     second=until([&]{return color(a,"param_fill_color")==0xff0000ffu;})&&color(b,"param_fill_color")==0xffabcdefu;
    }
   }
   dock->hide();main->activateWindow();
   auto*d=obs_source_get_settings(parent);obs_data_set_int(d,"color",0xff000000u);obs_source_update(parent,d);obs_data_release(d);
   QTest::qWait(400);
   if(sample(0)){
    dock->show();tabs->setCurrentIndex(0);
    if(until([&]{return button("hsPicked_param_rim_color");})){
     button("hsPicked_param_rim_color")->click();
     black=until([&]{return color(a,"param_rim_color")==0xff000000u;});
    }
   }
  }
  if(a){if(parent)obs_source_filter_remove(parent,a);obs_source_release(a);}
  if(b){if(parent)obs_source_filter_remove(parent,b);obs_source_release(b);}
  if(parent){obs_source_remove(parent);obs_source_release(parent);}
  if(scene)obs_source_release(scene);
  dock->hide();
 }
 blog(LOG_INFO,"PROGRAM_COLOR ready=%d sampled=%d unchanged=%d applied=%d reused=%d black=%d PASS=%d",ready,sampled,unchanged,applied,second,black,ready&&sampled&&unchanged&&applied&&second&&black);
 main->close();
}
static void event(obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(2000,qApp,run);}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){obs_frontend_remove_event_callback(event,nullptr);}
