#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QApplication>
#include <QMainWindow>
#include <QDockWidget>
#include <QTabWidget>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QToolButton>
#include <QLineEdit>
#include <QTimer>
#include <QTest>
#include <QElapsedTimer>
#include <QTemporaryFile>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QDir>
#include <QThread>
#include <atomic>
#include <functional>
OBS_DECLARE_MODULE()
static void check(const char *name,bool ok){blog(ok?LOG_INFO:LOG_ERROR,"COLD_DOCK %s=%d",name,ok);}
static bool until(const std::function<bool()> &f,int ms=10000){
 QElapsedTimer t;t.start();while(t.elapsed()<ms){if(f())return true;QTest::qWait(30);}return f();
}
static void probe(){
 auto*w=static_cast<QMainWindow*>(obs_frontend_get_main_window());
 auto*d=w->findChild<QDockWidget*>("ShaderBuilderDock");
 if(!d){check("dock",false);w->close();return;}
 d->show();
 auto*t=d->findChild<QTabWidget*>("shaderBuilderTabs");
 auto*list=d->findChild<QListWidget*>("activeShaderInstances");
 auto*refresh=d->findChild<QPushButton*>("shaderBuilderTargetRefresh");
 auto*hint=d->findChild<QLabel*>("shaderBuilderEmptyTargetHint");
 auto*files=d->findChild<QListWidget*>("shaderLibraryFiles");
 auto*load=d->findChild<QPushButton*>("shaderLibraryApplyNative");
 auto*status=d->findChild<QLabel*>("shaderLibraryApplyStatus");
 if(!t||!list||!refresh||!files||!load){check("widgets",false);w->close();return;}
 refresh->click();check("empty",list->count()==0&&list->isHidden()&&hint&&hint->isVisible());
 auto*a=obs_source_create("hypershader_filter","Cold start filter",nullptr,nullptr);
 if(!a){check("fixture",false);w->close();return;}
 auto *props=obs_source_properties(a);
 auto *global=props?obs_properties_get(props,"global_overrides_group"):nullptr;
 auto *output=props?obs_properties_get(props,"output_test_group"):nullptr;
 check("initial_properties",global&&output&&!obs_property_visible(global)&&!obs_property_visible(output));
 if(props)obs_properties_destroy(props);
 // A filter which is not attached or rendered must still notify an
 // existing properties view of its completed load result.
 struct Notice {
   obs_source_t* source;
   std::atomic<bool> failed{false},ready{false},wrongThread{false};
 } notice{a};
 auto onProperties=[](void*opaque,calldata_t*){
   auto*n=static_cast<Notice*>(opaque);
   if(QThread::currentThread()!=qApp->thread()){n->wrongThread=true;return;}
   auto*receipt=obs_source_get_private_settings(n->source);
   const QString state=QString::fromUtf8(obs_data_get_string(receipt,"hypershader_live_state"));
   obs_data_release(receipt);
   auto*p=obs_source_properties(n->source);
   if(!p)return;
   auto*error=obs_properties_get(p,"shader_load_error");
   if(state=="failed"&&error&&obs_property_text_info_type(error)==OBS_TEXT_INFO_ERROR)n->failed=true;
   if(state=="ready"&&!error)n->ready=true;
   obs_properties_destroy(p);
 };
 auto*propertySignals=obs_source_get_signal_handler(a);
 signal_handler_connect(propertySignals,"update_properties",onProperties,&notice);
 QTemporaryFile outside;
 bool rejected=false,cleared=false,notifiedFailure=false,notifiedRecovery=false;
 if(outside.open()){
   outside.write("invalid effect");outside.flush();
   auto *cfg=obs_source_get_settings(a);
   obs_data_set_int(cfg,"preset",1);
   obs_data_set_int(cfg,"preset_schema",2);
   obs_data_set_string(cfg,"shader_file",outside.fileName().toUtf8().constData());
   obs_source_update(a,cfg);obs_data_release(cfg);
   rejected=until([&]{
      auto *p=obs_source_properties(a);
      auto *error=p?obs_properties_get(p,"shader_load_error"):nullptr;
      bool ok=error&&obs_property_text_type(error)==OBS_TEXT_INFO&&
         obs_property_text_info_type(error)==OBS_TEXT_INFO_ERROR;
      if(p)obs_properties_destroy(p);return ok;
   },5000);
   notifiedFailure=until([&]{return notice.failed.load();},2500);
   notice.ready=false;
   cfg=obs_source_get_settings(a);
   obs_data_set_string(cfg,"shader_file","shaders/root/filter.pixel_art.effect");
   obs_source_update(a,cfg);obs_data_release(cfg);
   cleared=until([&]{
      auto *priv=obs_source_get_private_settings(a);
      const bool ready=QString::fromUtf8(obs_data_get_string(priv,"hypershader_live_state"))=="ready";
      obs_data_release(priv);
      auto*p=obs_source_properties(a);
      bool ok=ready&&p&&!obs_properties_get(p,"shader_load_error");
      if(p)obs_properties_destroy(p);return ok;
   },8000);
   notifiedRecovery=until([&]{return notice.ready.load();},2500);
 }
 signal_handler_disconnect(propertySignals,"update_properties",onProperties,&notice);
 check("inactive_failure_notification",notifiedFailure&&!notice.wrongThread.load()&&!obs_source_showing(a));
 check("inactive_recovery_notification",notifiedRecovery&&!notice.wrongThread.load()&&!obs_source_showing(a));
 check("custom_error",rejected);
 check("error_clears",cleared);
 refresh->click();
 check("sole_target",list->count()==1&&list->currentItem()&&list->currentItem()->data(Qt::UserRole).toString()==QString::fromUtf8(obs_source_get_uuid(a))&&hint&&!hint->isVisible());
 auto*b=obs_source_create("hypershader_source","Second source",nullptr,nullptr);
 bool audioHidden=false,audioRevealed=false;
 if(b){
  auto *cfg=obs_source_get_settings(b);
  obs_data_set_int(cfg,"preset",1);obs_data_set_int(cfg,"preset_schema",2);
  obs_data_set_string(cfg,"shader_file","shaders/root/source.audio_spectrum_orbit.effect");
  obs_data_set_bool(cfg,"enable_sound",false);obs_source_update(b,cfg);obs_data_release(cfg);
  audioHidden=until([&]{
   auto *p=obs_source_properties(b);
   auto *audio=p?obs_properties_get(p,"enable_sound"):nullptr;
   auto *out=p?obs_properties_get(p,"output_test_group"):nullptr;
   bool ok=audio&&obs_property_visible(audio)&&out&&!obs_property_visible(out);
   if(ok){
     auto *settings=obs_data_create();auto *live=obs_source_get_settings(b);
     obs_data_apply(settings,live);obs_data_release(live);
     obs_data_set_bool(settings,"enable_sound",true);
     obs_property_modified(audio,settings);
     audioRevealed=obs_property_visible(out);
     obs_data_release(settings);
   }
   if(p)obs_properties_destroy(p);return ok;
  });
 }
 check("audio_disclosure",audioHidden&&audioRevealed);
 refresh->click();check("preserve_target",list->currentItem()&&list->currentItem()->data(Qt::UserRole).toString()==QString::fromUtf8(obs_source_get_uuid(a)));
 auto tab=[&](const QString&name){for(int i=0;i<t->count();++i)if(t->tabText(i)==name)t->setCurrentIndex(i);};
 tab("Library");
 for(int i=0;i<files->count();++i)if(files->item(i)->data(Qt::UserRole+3).toString().startsWith("Source / ")){files->setCurrentRow(i);break;}
 check("role_reason",files->currentItem()&&!load->isEnabled()&&status&&status->text().contains("Source")&&status->text().contains("target",Qt::CaseInsensitive));
 tab("Builder");
 auto*save=d->findChild<QPushButton*>("shaderBuilderSaveButton");
 auto*disclosure=d->findChild<QToolButton*>("shaderBuilderAiDisclosure");
 auto*editor=d->findChild<QPlainTextEdit*>("shaderBuilderCodeEditor");
 auto*repair=d->findChild<QPushButton*>("shaderBuilderPrepareRepairButton");
 auto*compile=d->findChild<QLabel*>("shaderBuilderCompileStatus");
 auto*prompt=d->findChild<QPlainTextEdit*>("shaderBuilderAiPrompt");
 QPushButton*validate=nullptr;
 for(auto*button:d->findChildren<QPushButton*>())if(button->text().contains("Validate Native Shader")){validate=button;break;}
 check("save_as",save&&save->text().contains("Save As"));
 bool saveFolder=false,exported=false;
 if(save&&editor){
   const QString draft="cold-start export test";
   editor->setPlainText(draft);
   QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);
   QString output;
   QTimer dialogDriver;
   int attempts=0;
   QObject::connect(&dialogDriver,&QTimer::timeout,d,[&]{
     ++attempts;
     for(auto*w:QApplication::topLevelWidgets()){
       auto*dialog=qobject_cast<QFileDialog*>(w);
       if(!dialog||!dialog->isVisible())continue;
       saveFolder=dialog->directory().dirName()=="exports"&&dialog->directory().exists();
       output=dialog->directory().filePath("cold-start-test.effect");
       if(attempts>20){dialog->reject();return;}
       dialog->selectFile(output);
       if(auto*edit=dialog->findChild<QLineEdit*>("fileNameEdit"))edit->setText("cold-start-test.effect");
       if(auto*box=dialog->findChild<QDialogButtonBox*>()){
         if(auto*button=box->button(QDialogButtonBox::Save))button->click();
       }
       return;
     }
   });
   dialogDriver.start(150);
   save->click();
   dialogDriver.stop();
   QFile file(output);
   exported=file.open(QIODevice::ReadOnly)&&QString::fromUtf8(file.readAll())==draft;
 }
 blog(LOG_INFO,"COLD_EXPORT folder=%d bytes=%d",saveFolder,exported);
 check("writable_export",saveFolder&&exported);

 if(disclosure&&disclosure->isChecked())disclosure->click();
 if(editor&&validate) {editor->setPlainText("uniform float4x4 ViewProj;\nstruct VertData {float4 pos : POSITION; float2 uv : TEXCOORD0;};\nVertData VS(VertData v){v.pos=mul(float4(v.pos.xyz,1.0),ViewProj);return v;}\nfloat4 PS(VertData v):TARGET { INVALID DRAFT }\ntechnique Draw {pass {vertex_shader=VS(v);pixel_shader=PS(v);}}");validate->click();}
 blog(LOG_INFO,"COLD_REPAIR_SUBMITTED %s",compile?qPrintable(compile->text()):"missing");
 const bool failed=compile&&until([&]{return compile->text().contains("validation failed",Qt::CaseInsensitive);});
 blog(LOG_INFO,"COLD_REPAIR_RESULT %s",compile?qPrintable(compile->text()):"missing");
 check("repair_visible",failed&&repair&&repair->isEnabled()&&repair->isVisible()&&disclosure&&!disclosure->isChecked());
 if(repair&&repair->isEnabled())repair->click();
 check("repair_expands",disclosure&&disclosure->isChecked()&&prompt&&prompt->isVisible()&&prompt->toPlainText().contains("INVALID DRAFT"));
 const QByteArray originalPath=qgetenv("PATH");
 qputenv("PATH","/nonexistent-hs-test-path");
 tab("Pipeline");
 auto*pipelineStatus=d->findChild<QLabel*>("hsPipelineStatus");
 auto*pipelineRetry=d->findChild<QPushButton*>("hsPipelineRetry");
 auto*pipelineEditor=d->findChild<QPlainTextEdit*>("hsPipelineSource");
 const QString originalDoc=pipelineEditor?pipelineEditor->toPlainText():QString();
 check("pipeline_missing_compiler",pipelineStatus&&pipelineStatus->text().contains("Node.js 20+")&&pipelineRetry&&pipelineRetry->isVisible()&&!originalDoc.isEmpty());
 tab("Graph");
 auto*graphStatus=d->findChild<QLabel*>("hsNativeGraphStatus");
 auto*missingRetry=d->findChild<QPushButton*>("hsNativeGraphRetry");
 check("graph_missing_compiler",graphStatus&&graphStatus->text().contains("Node.js 20+")&&missingRetry&&missingRetry->isVisible());
 qputenv("PATH",originalPath);
 if(missingRetry)missingRetry->click();
 auto*title=d->findChild<QLineEdit*>("hsNativeGraphName");
 auto*build=d->findChild<QPushButton*>("hsNativeGraphBuild");
 auto*retry=d->findChild<QPushButton*>("hsNativeGraphRetry");
 bool ready=title&&build&&until([&]{return build->isEnabled();});
 if(ready)title->clear();
 check("graph_retry",ready&&retry&&retry->isHidden());
 tab("Pipeline");
 check("pipeline_recovery",pipelineRetry&&pipelineRetry->isHidden()&&pipelineEditor&&pipelineEditor->toPlainText()==originalDoc);

 obs_source_release(b);obs_source_release(a);
 QTimer::singleShot(300,w,[w]{w->close();});
}
static void event(enum obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(900,qApp,probe);}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){obs_frontend_remove_event_callback(event,nullptr);}
