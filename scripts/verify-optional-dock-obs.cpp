#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QApplication>
#include <QMainWindow>
#include <QDockWidget>
#include <QMenu>
#include <QAction>
#include <QTimer>
#include <QTabWidget>
#include <QTabBar>
#include <QToolButton>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTest>
OBS_DECLARE_MODULE()
static void check(const char *name,bool ok){blog(ok?LOG_INFO:LOG_ERROR,"DOCKCHECK %s=%d",name,ok);}
static void probe(){
 auto *w=static_cast<QMainWindow*>(obs_frontend_get_main_window());
 auto *dock=w->findChild<QDockWidget*>("ShaderBuilderDock");
 auto *menu=w->findChild<QMenu*>("menuDocks");
 QAction *action=nullptr;
 if(menu)for(auto *a:menu->actions())if(a->objectName()=="hypershader-dock-toggle")action=a;
 if(!action&&dock)action=dock->toggleViewAction();
 check("one_registered_dock",w->findChildren<QDockWidget*>("ShaderBuilderDock").size()==1);
 check("menu_toggle",action&&menu&&menu->actions().count(action)==1);
 if(!action){w->close();return;}
 const auto mode=qgetenv("HS_DOCK_PHASE");
 check("restored_visibility",dock->isHidden()==(mode!="open"));
 // Reproduce Aftermarket's suppression of native close/float chrome
 // without changing the real dock lock. The menu must remain useful.
 const auto original=dock->features();
 if(mode=="open")dock->setFeatures(QDockWidget::DockWidgetMovable);
 if(mode=="fresh"||mode=="closed"){
     if(dock->isHidden())action->trigger();
     check("can_reopen",!dock->isHidden());
     if(mode=="closed"){action->trigger();check("can_hide",dock->isHidden());}
     if(mode=="fresh"){
         auto *tabs=dock->findChild<QTabWidget*>("shaderBuilderTabs");
         auto *disclosure=dock->findChild<QToolButton*>("shaderBuilderAiDisclosure");
         auto *prompt=dock->findChild<QPlainTextEdit*>("shaderBuilderAiPrompt");
         auto *editor=dock->findChild<QPlainTextEdit*>("shaderBuilderCodeEditor");
         if(tabs)for(int i=0;i<tabs->count();++i)if(tabs->tabText(i)=="Builder")tabs->setCurrentIndex(i);
         dock->setFloating(true);dock->resize(360,700);QTest::qWait(100);
         bool labelled=true;
         for(const auto&entry:{std::pair<const char*,QString>{"shaderBuilderOpenButton","Open"},
               {"shaderBuilderSaveButton",QString::fromUtf8("Save As…")},{"shaderBuilderApplyButton","Apply"}}){
             auto*button=dock->findChild<QPushButton*>(entry.first);
             labelled &= button&&button->isVisible()&&button->text()==entry.second&&
                 button->width()>=button->minimumSizeHint().width()&&
                 dock->rect().contains(QRect(button->mapTo(dock,QPoint(0,0)),button->size()));
         }
         blog(LOG_INFO,"DOCK_ACTION_GEOMETRY requested=360 actual=%d",dock->width());
         check("labelled_builder_actions",labelled);
         check("compact_builder_width",dock->width()<=360);
         for(int i=0;i<tabs->count();++i)if(tabs->tabText(i)=="Pipeline")tabs->setCurrentIndex(i);
         QTest::qWait(100);dock->resize(360,700);QTest::qWait(100);
         bool pipelineFits=dock->width()<=360;
         for(const char*id:{"hsPipelineOpen","hsPipelineSave","hsPipelineConvert","hsPipelineBuild","hsPipelineInspect","hsPipelineVariant","hsPipelineEvaluate","hsPipelineDifferentiate"}){
             auto*button=dock->findChild<QPushButton*>(id);
             pipelineFits &= button&&button->isVisible()&&button->width()>=button->minimumSizeHint().width()&&
                 dock->rect().contains(QRect(button->mapTo(dock,QPoint(0,0)),button->size()));
         }
         check("compact_pipeline_width",pipelineFits);
         for(int i=0;i<tabs->count();++i)if(tabs->tabText(i)=="Builder")tabs->setCurrentIndex(i);
         QTest::qWait(100);
         check("scrollable_tabs",tabs&&tabs->tabBar()->usesScrollButtons()&&tabs->tabBar()->elideMode()==Qt::ElideRight);
         check("ai_collapsed_default",disclosure&&prompt&&!disclosure->isChecked()&&!prompt->isVisible());
         const int editorHeight=editor?editor->height():0;
         if(disclosure)disclosure->click();QTest::qWait(100);
         check("ai_reopens",disclosure&&prompt&&disclosure->isChecked()&&prompt->isVisible());
         if(disclosure)disclosure->click();QTest::qWait(100);
         check("editor_space_restored",disclosure&&editor&&editor->isVisible()&&editor->height()>=editorHeight);
         dock->setFloating(false);w->addDockWidget(Qt::RightDockWidgetArea,dock);
     }
 }else{
     if(!dock->isHidden())action->trigger();
     check("can_hide",dock->isHidden());
 }
 if(mode=="open"){
     dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
     check("respects_lock",!action->isEnabled());
     dock->setFeatures(original);
 }
 if(dock->isHidden()){
     auto *ss=obs_data_create(),*fs=obs_data_create();
     obs_data_set_string(ss,"shader_file","shaders/root/audio_demo.effect");
     obs_data_set_string(fs,"shader_file","shaders/root/filter.afterimage_press.effect");
     auto *source=obs_source_create_private("hypershader_source","Hidden dock source",ss);
     auto *filter=obs_source_create_private("hypershader_filter","Hidden dock filter",fs);
     obs_data_release(ss);obs_data_release(fs);
     auto *sp=source?obs_source_properties(source):nullptr;
     auto *fp=filter?obs_source_properties(filter):nullptr;
     check("source_filter_properties",source&&filter&&sp&&fp);
     if(sp)obs_properties_destroy(sp);if(fp)obs_properties_destroy(fp);
     QTimer::singleShot(700,w,[w,source,filter]{
         if(source)obs_source_release(source);
         if(filter)obs_source_release(filter);
         w->close();
     });
     return;
 }
 QTimer::singleShot(200,w,[w]{w->close();});
}
static void event(enum obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(1200,qApp,probe);}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){obs_frontend_remove_event_callback(event,nullptr);}
