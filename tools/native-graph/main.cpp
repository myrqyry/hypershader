#include "graph_canvas.hpp"
#include <QMenu>
#include <QToolButton>

class Compiler {
 QString root;
public:
 Compiler(){
  root=QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../share/hypershader/shader-builder");
  if(!QFileInfo::exists(QDir(root).filePath("native_cli.cjs")))root=HS_BUILDER_DIR;
 }
 QByteArray run(const QString &op,const QByteArray &data={}){
  QProcess p;QString node=QStandardPaths::findExecutable("node");
  if(node.isEmpty())node=HS_NODE_EXECUTABLE;
  p.start(node,{QDir(root).filePath("native_cli.cjs"),op});
  if(!p.waitForStarted(2000))throw std::runtime_error("Local Node.js compiler unavailable");
  p.write(data);p.closeWriteChannel();
  if(!p.waitForFinished(4000)){p.kill();p.waitForFinished(1000);throw std::runtime_error("Compiler timed out");}
  if(p.exitStatus()!=QProcess::NormalExit||p.exitCode()!=0)throw std::runtime_error(p.readAllStandardError().toStdString());
  return p.readAllStandardOutput();
 }
};

int main(int argc,char **argv){
 QApplication app(argc,argv);
 try{
  Compiler compiler;
  auto catalog=object(compiler.run("catalog"));
  // Standalone palette; no OBS/global theme modification.
  QPalette pal=app.palette();
  pal.setColor(QPalette::Window,QColor("#242831"));pal.setColor(QPalette::WindowText,QColor("#e5e8f0"));
  pal.setColor(QPalette::Base,QColor("#191c24"));pal.setColor(QPalette::AlternateBase,QColor("#292e39"));
  pal.setColor(QPalette::Text,QColor("#e5e8f0"));pal.setColor(QPalette::Button,QColor("#343b49"));
  pal.setColor(QPalette::ButtonText,QColor("#e5e8f0"));pal.setColor(QPalette::Mid,QColor("#454d60"));
  pal.setColor(QPalette::Highlight,QColor("#6788bc"));pal.setColor(QPalette::HighlightedText,QColor("#ffffff"));app.setPalette(pal);
  auto reg=registry(catalog);
  Graph graph(reg);
  DataFlowGraphicsScene scene(graph);
  auto painter=std::make_unique<CrystalPainter>();auto *crystal=painter.get();scene.setNodePainter(std::move(painter));
  QMainWindow win;auto *view=new CrystalView(&scene,crystal,&graph);win.setCentralWidget(view);
  win.setWindowTitle("hypershader · Native Graph Studio");win.resize(1120,720);
  auto validatedImport=[&](const QByteArray &b){
   const auto validated=object(compiler.run("validate",b));
   // Verify the exact adapter on a detached graph before replacing the visible model.
   Graph check(reg);check.importGraph(validated);
   graph.importGraph(validated);scene.undoStack().clear();view->zoomFitAll();
  };
  auto addStarter=[&]{
   auto a=graph.addNode("input_color"),b=graph.addNode("output_color");
   graph.setNodeData(a,NodeRole::Position,QPointF(0,0));graph.setNodeData(b,NodeRole::Position,QPointF(330,30));
   graph.addConnection({a,0,b,0});view->zoomFitAll();
  };
  auto task=[&](auto fn){try{fn();}catch(const std::exception &e){QMessageBox::warning(&win,"Graph operation",QString::fromUtf8(e.what()));}};
  auto *bar=win.addToolBar("Graph");bar->setMovable(false);
  auto *title=new QLineEdit(graph.name);title->setMaximumWidth(210);title->setMaxLength(512);bar->addWidget(title);QObject::connect(title,&QLineEdit::textEdited,&win,[&](QString text){graph.name=text;});
  auto *addButton=new QToolButton(bar);addButton->setText("Add node…");addButton->setPopupMode(QToolButton::InstantPopup);
  auto *picker=new QMenu(addButton);picker->setObjectName("hsAddNodeMenu");
  for(auto category:catalog["categories"].toArray()){
   auto c=category.toObject();auto *menu=picker->addMenu(c["name"].toString());
   for(auto entry:c["nodes"].toArray()){
    auto n=entry.toObject();auto type=n["id"].toString();
    auto *action=menu->addAction(n["name"].toString());action->setData(type);
    QObject::connect(action,&QAction::triggered,&win,[&,type]{task([&]{
     if(graph.allNodeIds().size()>=512)throw std::runtime_error("Graph size limit");
     if(type=="output_color"){
      for(auto n:graph.exportGraph()["nodes"].toArray())
       if(n.toObject()["type"].toString()==type)throw std::runtime_error("Only one Final Output is supported");
     }
     scene.undoStack().push(new CreateCommand(&scene,type,view->mapToScene(view->viewport()->rect().center())));
    });});
   }
  }
  addButton->setMenu(picker);bar->addWidget(addButton);
  auto open=bar->addAction("Open graph");open->setShortcut(QKeySequence::Open);
  QObject::connect(open,&QAction::triggered,&win,[&]{task([&]{auto p=QFileDialog::getOpenFileName(&win,"Open graph",{},"Shader graphs (*.hsgraph *.json)");if(!p.isEmpty()&&QMessageBox::question(&win,"Open graph","Replace the current graph? Save it first if needed.")==QMessageBox::Yes){validatedImport(read(p));title->setText(graph.name);}});});
  auto save=bar->addAction("Save graph");save->setShortcut(QKeySequence::Save);
  QObject::connect(save,&QAction::triggered,&win,[&]{task([&]{auto p=QFileDialog::getSaveFileName(&win,"Save graph",{},"Shader graph (*.hsgraph)");if(!p.isEmpty()){auto b=compiler.run("validate",bytes(graph.exportGraph()));write(p,b);win.statusBar()->showMessage("Graph saved",3000);}});});
  auto exportAction=bar->addAction("Export .effect");
  QObject::connect(exportAction,&QAction::triggered,&win,[&]{task([&]{auto effect=compiler.run("compile",bytes(graph.exportGraph()));auto p=QFileDialog::getSaveFileName(&win,"Export native shader",{},"OBS effect (*.effect)");if(!p.isEmpty()){write(p,effect);win.statusBar()->showMessage("Exported; validate in OBS before applying",5000);}});});
  auto *undo=scene.undoStack().createUndoAction(&win,"Undo");bar->addAction(undo);
  auto *redo=scene.undoStack().createRedoAction(&win,"Redo");bar->addAction(redo);
  auto fit=bar->addAction("Fit");QObject::connect(fit,&QAction::triggered,view,&GraphicsView::zoomFitAll);
  auto light=bar->addAction("Crystal light");light->setCheckable(true);light->setChecked(true);
  QObject::connect(light,&QAction::toggled,&win,[&](bool b){crystal->enabled=b;view->viewport()->update();});
  auto *hint=new QLabel("Add node… or right-click canvas · drag ports to connect");
  hint->setObjectName("hsGraphOnboardingHint");win.statusBar()->addPermanentWidget(hint,1);
  if(app.arguments().size()==4&&app.arguments()[1]=="--self-test"){
   validatedImport(read(app.arguments()[2]));
   auto o=graph.exportGraph();
   if(o["nodes"].toArray().size()!=2||o["edges"].toArray().size()!=1)return 5;
   if(!graph.nodeExists(11)||!graph.nodeExists(16))return 6;
   win.show();app.processEvents();
   auto* picker=bar->findChild<QMenu*>("hsAddNodeMenu");
   auto* hint=win.statusBar()->findChild<QLabel*>("hsGraphOnboardingHint");
   if(!picker||!hint||!hint->isVisible())return 29;
   QAction* colorAction=nullptr;
   for(auto* category:picker->actions())if(category->menu())
    for(auto* action:category->menu()->actions())if(action->data().toString()=="input_color")colorAction=action;
   if(!colorAction)return 30;
   colorAction->trigger();
   if(graph.allNodeIds().size()!=3)return 31;
   scene.undoStack().undo();
   if(graph.allNodeIds().size()!=2)return 32;
   win.statusBar()->showMessage("Transient message",1);
   app.processEvents();win.statusBar()->clearMessage();
   if(!hint->isVisible()||!hint->text().contains("Add node"))return 33;
   scene.undoStack().clear();
   qInfo()<<"NATIVE_GRAPH_ADD_NODE_PASS";

   // Verify actual QtNodes copy/duplicate command undo/redo for one selected input.
   auto *item=scene.nodeGraphicsObject(11);item->setSelected(true);
   view->onDuplicateSelectedObjects();
   if(graph.allNodeIds().size()!=3)return 8;
   scene.undoStack().undo();if(graph.allNodeIds().size()!=2)return 9;
   scene.undoStack().redo();if(graph.allNodeIds().size()!=3)return 10;
   scene.undoStack().undo();if(graph.allNodeIds().size()!=2)return 11;
   item=scene.nodeGraphicsObject(11);item->setSelected(false);
   view->zoomFitAll();app.processEvents();
   win.grab().save(app.arguments()[3]+".png");
   auto *n=graph.delegateModel<ShaderNode>(11);
   auto *red=n->embeddedWidget()->findChild<QDoubleSpinBox*>("hsGraphValue_r");
   if(!red)return 12;
   const auto count=scene.undoStack().index();
   red->setValue(.625);
   if(scene.undoStack().index()!=count+1||n->parameters()["r"]!=.625){qCritical()<<"PARAMETER_HISTORY_MISSING";return 13;}
   scene.undoStack().undo();
   if(n->parameters()["r"]!=.25||red->value()!=.25)return 14;
   scene.undoStack().redo();
   if(n->parameters()["r"]!=.625||red->value()!=.625)return 15;
   // The command must address the graph ID, not a destroyed widget/model.
   scene.nodeGraphicsObject(11)->setSelected(true);
   scene.undoStack().push(new DeleteCommand(&scene));
   if(graph.nodeExists(11))return 18;
   scene.undoStack().undo();
   if(!graph.nodeExists(11))return 19;
   scene.undoStack().undo();
   n=graph.delegateModel<ShaderNode>(11);
   if(!n||n->parameters()["r"]!=.25)return 16;
   scene.undoStack().redo();
   if(n->parameters()["r"]!=.625)return 17;
   // Exercise the generic embedded vector and boolean controls with a
   // missing authored value, rather than assuming a particular shader catalog.
   {
    auto custom=object(R"JSON({"categories":[{"name":"Test","nodes":[{"id":"fixture","name":"Fixture","inputs":[{"name":"v","type":"float3"},{"name":"flag","type":"bool"},{"name":"scalar","type":"float"}],"outputs":[]}]}]})JSON");
    Graph test(registry(custom));DataFlowGraphicsScene testScene(test);
    auto p=std::make_unique<CrystalPainter>();auto*paint=p.get();testScene.setNodePainter(std::move(p));
    CrystalView testView(&testScene,paint,&test);
    auto id=test.addNode("fixture");auto*model=test.delegateModel<ShaderNode>(id);
    auto*widget=model->embeddedWidget();
    auto*vx=widget->findChild<QDoubleSpinBox*>("hsGraphValue_v_x");
    auto*flag=widget->findChild<QCheckBox*>("hsGraphValue_flag");
    auto*scalar=widget->findChild<QDoubleSpinBox*>("hsGraphValue_scalar");
    auto&stack=testScene.undoStack();
    if(!vx||!flag||!scalar)return 20;
    vx->setValue(.25);flag->click();
    if(stack.count()!=2||!model->parameters()["flag"].toBool())return 21;
    stack.undo();if(flag->isChecked()||model->parameters().contains("flag"))return 22;
    stack.undo();if(vx->value()!=0||model->parameters().contains("v"))return 23;
    stack.redo();if(vx->value()!=.25||model->parameters()["v"].toObject()["x"]!=.25)return 24;
    stack.redo();if(!flag->isChecked())return 25;
    scalar->setValue(.1);scalar->setValue(.2);scalar->setValue(.3);
    if(stack.count()!=3)return 26;
    stack.undo();if(scalar->value()!=0||model->parameters().contains("scalar"))return 27;
    stack.redo();if(scalar->value()!=.3)return 28;
   }
   qInfo()<<"PARAMETER_HISTORY_PASS: scalar, vector, boolean, missing key, coalescing and node recreation";


   auto changed=graph.exportGraph();
   auto code=compiler.run("compile",bytes(changed));
   if(!code.contains("0.625"))return 7;
   write(app.arguments()[3],code);write(app.arguments()[3]+".hsgraph",bytes(changed));
   qInfo()<<"NATIVE_GRAPH PASS: actual Qt scene, id-preserving import, connections, embedded edit, duplicate/undo/redo, export";
   return 0;
  }
  addStarter();win.show();
  if(app.arguments().size()==2){task([&]{validatedImport(read(app.arguments()[1]));title->setText(graph.name);});}
  return app.exec();
 }catch(const std::exception &e){qCritical()<<e.what();
  if(!app.arguments().contains("--self-test"))QMessageBox::critical(nullptr,"Native Graph Studio could not start",QString::fromUtf8(e.what())+"\nCheck that Node.js and the local graph compiler are available.");
  return 1;}
}
