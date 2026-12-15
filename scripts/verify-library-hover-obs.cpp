#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QApplication>
#include <QDockWidget>
#include <QMainWindow>
#include <QLabel>
#include <QTabWidget>
#include <QListWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QScreen>
#include <QTest>
#include <QTimer>
#include <QElapsedTimer>
#include <functional>
OBS_DECLARE_MODULE()
static bool until(const std::function<bool()> &f,int ms=5000){
 QElapsedTimer t;t.start();while(t.elapsed()<ms){if(f())return true;QTest::qWait(25);}return f();
}
static void run(){
 auto *main=static_cast<QMainWindow*>(obs_frontend_get_main_window());
 auto *dock=main->findChild<QDockWidget*>("ShaderBuilderDock");
 auto *tabs=dock?dock->findChild<QTabWidget*>("shaderBuilderTabs"):nullptr;
 auto *list=dock?dock->findChild<QListWidget*>("shaderLibraryFiles"):nullptr;
 auto *status=dock?dock->findChild<QLabel*>("shaderLibraryLivePreviewStatus"):nullptr;
 auto *surface=dock?dock->findChild<QWidget*>("shaderLibraryLivePreview"):nullptr;
 auto *search=dock?dock->findChild<QLineEdit*>("shaderLibrarySearch"):nullptr;
 auto *category=dock?dock->findChild<QComboBox*>("shaderLibraryCategory"):nullptr;
 bool ready=dock&&tabs&&list&&status&&surface&&search&&category;
 if(qEnvironmentVariableIsSet("HS_LIBRARY_INPUT_CATEGORY_ONLY")){
  bool inputCategory=false;
  if(ready){
   dock->show();tabs->setCurrentIndex(1);QTest::qWait(300);
   auto *plugins=dock->findChild<QComboBox*>("shaderLibraryPluginFilter");
   auto visibleCount=[&]{int n=0;for(int i=0;i<list->count();++i)n+=!list->item(i)->isHidden();return n;};
   const int filterIndex=category->findData("filter"),sourceIndex=category->findData("source"),transitionIndex=category->findData("transition");
   const int allIndex=category->findData(QString());
   if(plugins&&filterIndex>=0&&sourceIndex>=0&&transitionIndex>=0&&allIndex>=0){
    auto select=[&](const char*id){plugins->setCurrentIndex(plugins->findData(id));};
    category->setCurrentIndex(allIndex);select("all");const int all=visibleCount();
    select("required");const int required=visibleCount();
    select("none");const int normal=visibleCount();
    category->setCurrentIndex(filterIndex);select("sight");const int sight=visibleCount();
    search->setText("tessera_depth_dolly");const bool found=visibleCount()==1;
    select("none");const bool excluded=visibleCount()==0;search->clear();
    select("timeline");const bool timeline=visibleCount()==1;
    category->setCurrentIndex(sourceIndex);select("sight");const bool roleIsolated=visibleCount()==0;
    category->setCurrentIndex(transitionIndex);select("none");const bool maskIncluded=visibleCount()==42;
    inputCategory=required==32&&sight==31&&normal+required==all&&found&&excluded&&timeline&&roleIsolated&&maskIncluded;
    blog(LOG_INFO,"LIBRARY_INPUT_CATEGORY all=%d no_plugins=%d required=%d sight=%d found=%d excluded=%d timeline=%d role_isolated=%d mask=%d PASS=%d",all,normal,required,sight,found,excluded,timeline,roleIsolated,maskIncluded,inputCategory);
   }
  }
  if(!inputCategory)blog(LOG_INFO,"LIBRARY_INPUT_CATEGORY test failed PASS=0");
  main->close();return;
 }
 bool pixels=false,retired=false,timeout=false,unchanged=false,filterPixels=false,leave=false;
 if(ready){
  auto *settings=obs_data_create();obs_data_set_string(settings,"shader_file","shaders/root/source.texture_channel_pack.effect");
  obs_data_set_bool(settings,"sight_use_tracking",true);
  auto *target=obs_source_create("hypershader_source","Untouched target",settings,nullptr);obs_data_release(settings);
  dock->show();dock->setFloating(true);dock->resize(680,800);tabs->setCurrentIndex(1);QTest::qWait(300);
  search->setText("paper_tide");
  auto hover=[&]{
   for(int i=0;i<list->count();++i)if(!list->item(i)->isHidden()){
    auto *item=list->item(i);list->scrollToItem(item);QTest::qWait(80);
    // Enter actual item through Qt's mouse event path.
    QTest::mouseMove(list->viewport(),QPoint(1,1));QTest::mouseMove(list->viewport(),list->visualItemRect(item).center());return true;
   }return false;
  };
  ready=hover()&&until([&]{return status->text().startsWith("Preview running")&&surface->isVisible();});
  if(ready){
   pixels=until([&]{
    auto img=surface->screen()->grabWindow(surface->winId()).toImage();
    if(img.isNull()||img.width()<5||img.height()<5)return false;
    auto a=img.pixelColor(img.width()/2,img.height()/2),b=img.pixelColor(img.width()/3,img.height()/3);
    return a.red()>80&&a.green()>70&&(a!=b);
   },2000);
   tabs->setCurrentIndex(0);QTest::qWait(150);retired=!surface->isVisible()&&status->text().contains("stopped",Qt::CaseInsensitive);
   tabs->setCurrentIndex(1);QTest::qWait(150);
   QElapsedTimer cutoff;cutoff.start();
   timeout=hover()&&until([&]{return status->text().startsWith("Preview running");})&&until([&]{return !surface->isVisible()&&status->text().contains("6s limit")&&status->text().contains("re-hover");},7500);
   const auto elapsed=cutoff.elapsed();
   timeout &= elapsed>=5500&&elapsed<=8000;
   blog(LOG_INFO,"LIBRARY_HOVER_CUTOFF elapsed_ms=%lld PASS=%d",static_cast<long long>(elapsed),timeout);
  }
  search->setText("boiling_ink");
  if(hover()&&until([&]{return status->text().startsWith("Preview running")&&surface->isVisible();})){
   filterPixels=until([&]{
    auto img=surface->screen()->grabWindow(surface->winId()).toImage();
    if(img.isNull()||img.width()<5||img.height()<5)return false;
    auto a=img.pixelColor(img.width()/2,img.height()/2);
    return a.red()>80&&a.green()>70&&a.blue()>60&&a.red()>a.blue();
   },2000);
   QEvent e(QEvent::Leave);QApplication::sendEvent(list->viewport(),&e);
   leave=until([&]{return !surface->isVisible()&&status->text().contains("stopped",Qt::CaseInsensitive);},1000);
  }
  if(target){auto *current=obs_source_get_settings(target);unchanged=QString::fromUtf8(obs_data_get_string(current,"shader_file"))=="shaders/root/source.texture_channel_pack.effect";obs_data_release(current);obs_source_remove(target);obs_source_release(target);}
  dock->hide();
 }
 blog(LOG_INFO,"LIBRARY_HOVER ready=%d pixels=%d retired=%d timeout=%d unchanged=%d filter=%d leave=%d PASS=%d",ready,pixels,retired,timeout,unchanged,filterPixels,leave,ready&&pixels&&retired&&timeout&&unchanged&&filterPixels&&leave);
 if(status)blog(LOG_INFO,"LIBRARY_HOVER_STATUS %s",qPrintable(status->text()));
 main->close();
}
static void event(obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(2000,qApp,run);}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){obs_frontend_remove_event_callback(event,nullptr);}
