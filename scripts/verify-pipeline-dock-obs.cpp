// Actual OBS frontend probe for the embedded pipeline authoring workflow.
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QApplication>
#include <QMainWindow>
#include <QDockWidget>
#include <QTabWidget>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QComboBox>
#include <QTreeWidget>
#include <QGraphicsView>
#include <QGraphicsItem>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTimer>
#include <QTest>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QFile>
#include <functional>
OBS_DECLARE_MODULE()
static void check(const char*name,bool ok){blog(ok?LOG_INFO:LOG_ERROR,"PIPELINE_DOCK_CHECK %s=%d",name,ok);}
static bool until(const std::function<bool()>&f,int ms=12000){QElapsedTimer t;t.start();while(t.elapsed()<ms){if(f())return true;QTest::qWait(25);}return f();}
static void run(){
 auto*main=static_cast<QMainWindow*>(obs_frontend_get_main_window());
 auto*dock=main->findChild<QDockWidget*>("ShaderBuilderDock");
 auto*tabs=dock?dock->findChild<QTabWidget*>("shaderBuilderTabs"):nullptr;
 auto*panel=dock?dock->findChild<QWidget*>("hsPipelinePanel"):nullptr;
 check("registered",panel&&tabs);
 if(!panel||!tabs){main->close();return;}
 auto*edit=panel->findChild<QPlainTextEdit*>("hsPipelineSource");
 auto*status=panel->findChild<QLabel*>("hsPipelineStatus");
 auto*tree=panel->findChild<QTreeWidget*>("hsPipelineGraph");
 auto*canvas=panel->findChild<QGraphicsView*>("hsPipelineCanvas");
 auto*inspect=panel->findChild<QPushButton*>("hsPipelineInspect");
 auto*evaluate=panel->findChild<QPushButton*>("hsPipelineEvaluate");
 auto*fn=panel->findChild<QLineEdit*>("hsPipelineFunction");
 auto*args=panel->findChild<QLineEdit*>("hsPipelineArguments");
 auto*trace=panel->findChild<QPlainTextEdit*>("hsPipelineTrace");
 auto*build=panel->findChild<QPushButton*>("hsPipelineBuild");
 auto*variant=panel->findChild<QPushButton*>("hsPipelineVariant");
 auto*differentiate=panel->findChild<QPushButton*>("hsPipelineDifferentiate");
 auto*parameter=panel->findChild<QLineEdit*>("hsPipelineParameter");
 auto*cache=panel->findChild<QCheckBox*>("hsPipelineCache");
 auto*expr=panel->findChild<QGraphicsView*>("hsExpressionCanvas");
 auto*loadExpr=panel->findChild<QPushButton*>("hsExpressionLoad");
 auto*editExpr=panel->findChild<QPushButton*>("hsExpressionEdit");
 auto*copyExpr=panel->findChild<QPushButton*>("hsExpressionCopy");
 auto*resetExpr=panel->findChild<QPushButton*>("hsExpressionReset");
 auto*nodeValue=panel->findChild<QLineEdit*>("hsExpressionValue");
 auto*copyFrom=panel->findChild<QComboBox*>("hsExpressionCopyFrom");
 bool widgets=edit&&status&&tree&&inspect&&evaluate&&fn&&args&&trace&&build&&variant&&canvas&&differentiate&&parameter&&cache&&expr&&loadExpr&&editExpr&&copyExpr&&resetExpr&&nodeValue&&copyFrom;
 check("controls",widgets);if(!widgets){main->close();return;}
 dock->show();tabs->setCurrentWidget(panel);
 QTemporaryDir tmp;
 QFile mod(tmp.filePath("math.json"));
 mod.open(QIODevice::WriteOnly);mod.write(R"json({"version":1,"kind":"module","functions":[{"name":"lib_square","returns":"float","parameters":[{"name":"x","type":"float"}],"expression":"x*x*(2.0/2.0)"}]})json");mod.close();
 QFile source(tmp.filePath("test.pipeline.json"));
 source.open(QIODevice::WriteOnly);source.write(R"({"version":1,"kind":"pipeline","imports":["math.json"],"optimization":"exact-constants","derivatives":[{"name":"lib_d_square","function":"lib_square","parameter":"x"}],"passes":[{"id":"field","size":{"width":8,"height":8},"format":"rgba32f","bake":true,"reads":[],"body":"return float4(lib_d_square(v.uv.x)*0.5,v.uv.y,0.0,1.0);"},{"id":"live","size":{"divisor":2},"format":"rgba16f","reads":[{"pass":"field","frame":"current"},{"pass":"live","frame":"previous"}],"body":"return lerp(hs_pass_field.Sample(dataSampler,v.uv),hs_pass_live_previous.Sample(dataSampler,v.uv),0.1);"}],"draw":{"reads":[{"pass":"live","frame":"current"}],"body":"return hs_pass_live.Sample(dataSampler,v.uv);"}})");source.close();
 bool loaded=false;bool invoked=QMetaObject::invokeMethod(panel,"loadConfirmedPipelineFile",Q_RETURN_ARG(bool,loaded),Q_ARG(QString,source.fileName()));
 check("load",invoked&&loaded&&edit->toPlainText().contains("lib_square"));
 inspect->click();
 check("inspect",until([&]{return status->text().startsWith("Inspected")&&tree->topLevelItemCount()==3;})&&tree->topLevelItem(0)->text(0)=="field"&&status->text().contains("1 exact constant folds"));
 int nodes=0,edges=0,previous=0;
 for(auto*item:canvas->scene()->items()){
  if(item->data(0)=="node"){nodes++;if(item->data(1)=="live")item->setSelected(true);}
  if(item->data(0)=="edge"){edges++;if(item->data(1)=="previous")previous++;}
 }
 check("dependency_canvas",nodes==3&&edges==3&&previous==1&&tree->currentItem()&&tree->currentItem()->text(0)=="live");
 variant->click();
 check("quality_variant",until([&]{return status->text().startsWith("Variant")&&edit->toPlainText().contains("\"divisor\": 4");}));
 fn->setText("lib_square");args->setText("[0.5]");evaluate->click();
 check("cpu_trace",until([&]{return status->text().startsWith("Evaluated")&&trace->toPlainText().contains("0.25");}));
 parameter->setText("x");args->setText("[0.75]");differentiate->click();
 check("jacobian",until([&]{
  if(!status->text().startsWith("Differentiated"))return false;
  const auto result=QJsonDocument::fromJson(trace->toPlainText().toUtf8()).object();
  const auto jac=result["jacobian"].toArray();
  return jac.size()==1&&jac.at(0).toArray().size()==1&&jac.at(0).toArray().at(0).toDouble()==1.5;
 }));
 parameter->setText("unknown");differentiate->click();
 check("invalid_gradient",until([&]{return differentiate->isEnabled()&&status->text().startsWith("Compiler:")&&trace->toPlainText().isEmpty();}));
 // Display the actual expression tab, and ensure the preceding async error has settled.
 for(auto*t:panel->findChildren<QTabWidget*>())for(int i=0;i<t->count();i++)if(t->tabText(i)=="Expressions")t->setCurrentIndex(i);
 loadExpr->click();
 check("expression_graph",until([&]{return status->text().startsWith("Expression graph")&&expr->scene()->items().size()>10;}));
 auto selectNode=[&](const QString&id){
   expr->scene()->clearSelection();
   for(auto*item:expr->scene()->items())if(item->data(0)=="expression-node"&&item->data(1)==id){item->setSelected(true);return true;}
   return false;
 };
 const auto untouched=edit->toPlainText();
 bool selected=selectNode("0.1.0");nodeValue->setText("4.0");editExpr->click();
 check("expression_literal",selected&&until([&]{return status->text().startsWith("Expression edited")&&edit->toPlainText().contains("expressionOverrides");}));
 auto updated=edit->toPlainText();
 selected=selectNode("0.1.0");nodeValue->setText("hs_time");editExpr->click();
 check("expression_reject",selected&&until([&]{return loadExpr->isEnabled()&&status->text().startsWith("Compiler:")&&edit->toPlainText()==updated;}));
 selected=selectNode("0.1.1");
 const int from=copyFrom->findData(QStringLiteral("0.1.0"));copyFrom->setCurrentIndex(from);copyExpr->click();
 bool copied=selected&&from>=0&&until([&]{return loadExpr->isEnabled()&&status->text().startsWith("Expression edited")&&edit->toPlainText()!=updated;},4000);
 blog(LOG_INFO,"EXPRESSION_COPY_DETAIL selected=%d from=%d enabled=%d status=%s",selected,from,copyExpr->isEnabled(),status->text().toUtf8().constData());
 check("expression_copy",copied);
 resetExpr->click();
 check("expression_reset",until([&]{return status->text().startsWith("Expression reset")&&!edit->toPlainText().contains("expressionOverrides");},4000));
 blog(LOG_INFO,"EXPRESSION_RESET_DETAIL status=%s",status->text().toUtf8().constData());
 check("expression_library_unchanged",mod.open(QIODevice::ReadOnly)&&mod.readAll().contains("x*x*(2.0/2.0)"));mod.close();
 // Leave a meaningful literal edit in the draft for the native compile test.
 selected=selectNode("0.1.0");nodeValue->setText("4.0");editExpr->click();
 check("expression_final_edit",selected&&until([&]{return status->text().startsWith("Expression edited")&&edit->toPlainText().contains("expressionOverrides");}));
 auto original=edit->toPlainText();edit->setPlainText("{");inspect->click();
 check("invalid",until([&]{return inspect->isEnabled()&&status->text().startsWith("Compiler:")&&tree->topLevelItemCount()==0;})&&edit->toPlainText()=="{");
 edit->setPlainText(original);cache->setChecked(true);build->click();
 auto*builderStatus=dock->findChild<QLabel*>("shaderBuilderCompileStatus");
 auto*builderEdit=dock->findChild<QPlainTextEdit*>("shaderBuilderCodeEditor");
 check("builder_validation",builderStatus&&builderEdit&&until([&]{return builderStatus->text().startsWith("Native validation passed")&&builderEdit->toPlainText().contains("float lib_d_square(")&&builderEdit->toPlainText().contains("return (x*x*(2.0));");},15000));
 check("cache_cold",status->text().contains("cache miss"));
 const auto effect=builderEdit?builderEdit->toPlainText():QString();
 tabs->setCurrentWidget(panel);build->click();
 check("cache_warm",until([&]{return status->text().contains("cache hit")&&tabs->currentWidget()!=panel&&builderStatus->text().startsWith("Native validation passed")&&builderEdit->toPlainText()==effect;},15000));
 dock->hide();QTest::qWait(100);main->close();
}
static void event(obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(2000,qApp,run);}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){obs_frontend_remove_event_callback(event,nullptr);}
