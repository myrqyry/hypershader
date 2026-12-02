#include <QtNodes/DataFlowGraphModel>
#include <QtNodes/DataFlowGraphicsScene>
#include <QtNodes/GraphicsView>
#include <QtNodes/NodeDelegateModelRegistry>
#include <QtNodes/internal/NodeGraphicsObject.hpp>
#include <QtNodes/internal/DefaultNodePainter.hpp>
#include <QtNodes/NodeStyle>
#include <QtNodes/ConnectionStyle>
#include <QApplication>
#include <QMainWindow>
#include <QAction>
#include <QMenuBar>
#include <QToolBar>
#include <QStatusBar>
#include <QFile>
#include <QFileDialog>
#include <QSaveFile>
#include <QMessageBox>
#include <QProcess>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QLineEdit>
#include <QHBoxLayout>
#include <QLabel>
#include <QtNodes/UndoCommands>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QPointer>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include <cmath>
#include <tuple>
#include <QMouseEvent>
#include <QUndoStack>
#include <QStandardPaths>
#include <QDebug>
#include <algorithm>
#include <stdexcept>
using namespace QtNodes;

static QByteArray bytes(const QJsonObject &o){return QJsonDocument(o).toJson(QJsonDocument::Compact);}
static QJsonObject object(const QByteArray &b){
 QJsonParseError e;const auto d=QJsonDocument::fromJson(b,&e);
 if(e.error!=QJsonParseError::NoError||!d.isObject())throw std::runtime_error("Invalid JSON object");
 return d.object();
}
static QByteArray read(const QString &path){
 QFile f(path);if(!f.open(QIODevice::ReadOnly)||f.size()>2'000'000)throw std::runtime_error("Cannot read file or file exceeds limit");
 return f.readAll();
}
static void write(const QString &path,const QByteArray &data){
 QSaveFile f(path);if(!f.open(QIODevice::WriteOnly)||f.write(data)!=data.size()||!f.commit())throw std::runtime_error("Cannot save output");
}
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

class ShaderNode:public NodeDelegateModel{
 QJsonObject def,values;
 QPointer<QWidget> controls;
 QHash<QString,QDoubleSpinBox*> numbers;
 QHash<QString,QCheckBox*> checks;
 QHash<QString,QList<QDoubleSpinBox*>> vectors;
 QJsonValue fallback(const QString &key)const{
  if(values.contains(key))return values.value(key);
  for(auto p:def["inputs"].toArray()){
   auto a=p.toObject();if(a["name"].toString()==key)return a.contains("default")?a["default"]:QJsonValue(0);
  }
  return 0;
 }
 static double component(QJsonValue v,int i){
  if(v.isDouble())return i==3?1:v.toDouble();
  auto o=v.toObject();auto k=QString("xyzw").mid(i,1),alternate=QString("rgba").mid(i,1);
  return o.contains(k)?o[k].toDouble():o[alternate].toDouble(i==3?1:0);
 }
public:
 explicit ShaderNode(QJsonObject d):def(std::move(d)){
  for(auto p:def["inputs"].toArray()){auto a=p.toObject();if(a.contains("default"))values[a["name"].toString()]=a["default"];}
 }
 QString name() const override{return def["id"].toString();}
 QString caption() const override{return def["name"].toString();}
 QJsonArray ports(PortType t)const{return def[t==PortType::In?"inputs":"outputs"].toArray();}
 unsigned int nPorts(PortType t)const override{return ports(t).size();}
 QJsonObject port(PortType t,PortIndex i)const{return ports(t).at(i).toObject();}
 QString portCaption(PortType t,PortIndex i)const override{auto p=port(t,i);return p["label"].toString(p["name"].toString())+" · "+p["type"].toString();}
 bool portCaptionVisible(PortType,PortIndex)const override{return true;}
 NodeDataType dataType(PortType t,PortIndex i)const override{
  auto type=port(t,i)["type"].toString();
  const bool numeric=QStringList{"float","float2","float3","float4","int"}.contains(type);
  return {numeric?"numeric":type,type};
 }
 void setInData(std::shared_ptr<NodeData>,PortIndex)override{}
 std::shared_ptr<NodeData> outData(PortIndex)override{return {};}
 QJsonObject save()const override{auto o=NodeDelegateModel::save();o["values"]=values;return o;}
 void load(const QJsonObject &o)override{
  NodeDelegateModel::load(o);values=o["values"].toObject();
  for(auto i=numbers.begin();i!=numbers.end();++i){QSignalBlocker b(i.value());i.value()->setValue(fallback(i.key()).toDouble());}
  for(auto i=checks.begin();i!=checks.end();++i){QSignalBlocker b(i.value());i.value()->setChecked(fallback(i.key()).toBool());}
  for(auto i=vectors.begin();i!=vectors.end();++i)for(int j=0;j<i.value().size();++j){
   QSignalBlocker b(i.value()[j]);i.value()[j]->setValue(component(fallback(i.key()),j));
  }
 }
 QJsonObject parameters() const{return values;}
 QWidget *embeddedWidget() override{
  if(controls)return controls;
  auto *panel=new QWidget;auto *form=new QFormLayout(panel);form->setContentsMargins(4,2,4,2);
  for(auto p:def["inputs"].toArray()){
   auto a=p.toObject();auto key=a["name"].toString(), type=a["type"].toString();
   if(type=="float"||type=="int"){
    auto *spin=new QDoubleSpinBox(panel);spin->setDecimals(type=="int"?0:5);
    spin->setRange(-1e9,1e9);spin->setSingleStep(type=="int"?1:0.01);spin->setValue(fallback(key).toDouble());
    numbers[key]=spin;form->addRow(a["label"].toString(key),spin);
    QObject::connect(spin,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this,key](double v){values[key]=v;});
   }else if(type=="float2"||type=="float3"||type=="float4"){
    auto *row=new QWidget(panel);auto *h=new QHBoxLayout(row);h->setContentsMargins(0,0,0,0);h->setSpacing(3);
    auto count=type.right(1).toInt();
    for(int i=0;i<count;++i){
     auto *spin=new QDoubleSpinBox(row);spin->setDecimals(4);spin->setRange(-1e9,1e9);spin->setSingleStep(.01);
     spin->setToolTip(QString("xyzw").mid(i,1));spin->setValue(component(fallback(key),i));spin->setMaximumWidth(85);
     vectors[key].append(spin);h->addWidget(spin);
     QObject::connect(spin,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this,key](double){
      QJsonObject o;auto spins=vectors[key];for(int j=0;j<spins.size();++j)o[QString("xyzw").mid(j,1)]=spins[j]->value();values[key]=o;
     });
    }
    form->addRow(a["label"].toString(key),row);
   }else if(type=="bool"){
    auto *check=new QCheckBox(panel);check->setChecked(fallback(key).toBool());checks[key]=check;
    form->addRow(a["label"].toString(key),check);
    QObject::connect(check,&QCheckBox::toggled,this,[this,key](bool v){values[key]=v;});
   }
  }
  if(!form->rowCount()){delete panel;return nullptr;}
  controls=panel;return panel;
 }
 void setParameter(const QString &key,double v){if(numbers.contains(key))numbers[key]->setValue(v);else values[key]=v;}
};

static std::shared_ptr<NodeDelegateModelRegistry> registry(const QJsonObject &catalog){
 auto r=std::make_shared<NodeDelegateModelRegistry>();
 for(auto category:catalog["categories"].toArray()){
  auto c=category.toObject();
  for(auto n:c["nodes"].toArray()){
   auto d=n.toObject();r->registerModel<ShaderNode>([d]{return std::make_unique<ShaderNode>(d);},c["name"].toString());
  }
 }
 return r;
}
class Graph:public DataFlowGraphModel{
public:
 using DataFlowGraphModel::DataFlowGraphModel;
 QString name="Untitled Shader";
 QJsonObject exportGraph(){
  QJsonArray nodes,edges;auto ids=allNodeIds();std::vector<NodeId> sorted(ids.begin(),ids.end());std::sort(sorted.begin(),sorted.end());
  auto idString=[](NodeId id){return "node_"+QString::number(qulonglong(id)+1);};
  for(auto id:sorted){
   auto *n=delegateModel<ShaderNode>(id);auto p=nodeData(id,NodeRole::Position).toPointF();
   nodes.append(QJsonObject{{"id",idString(id)},{"type",n->name()},{"position",QJsonObject{{"x",p.x()},{"y",p.y()}}},{"values",n->parameters()}});
   for(unsigned i=0;i<n->nPorts(PortType::Out);++i){
    auto cs=connections(id,PortType::Out,i);std::vector<ConnectionId> ordered(cs.begin(),cs.end());
    std::sort(ordered.begin(),ordered.end(),[](auto a,auto b){return std::tie(a.inNodeId,a.inPortIndex)<std::tie(b.inNodeId,b.inPortIndex);});
    for(auto c:ordered){
     auto *dst=delegateModel<ShaderNode>(c.inNodeId);
     edges.append(QJsonObject{{"from",QJsonObject{{"nodeId",idString(id)},{"port",n->port(PortType::Out,i)["name"]}}},
     {"to",QJsonObject{{"nodeId",idString(c.inNodeId)},{"port",dst->port(PortType::In,c.inPortIndex)["name"]}}}});
    }
   }
  }
  return {{"version",1},{"name",name},{"nodes",nodes},{"edges",edges}};
 }
 void importGraph(const QJsonObject &o){
  // Caller must validate before replacing any live document.
  for(auto id:allNodeIds())deleteNode(id);
  name=o["name"].toString("Untitled Shader");
  auto numericId=[](const QString &s){return NodeId(s.mid(5).toUInt()-1);};
  for(auto v:o["nodes"].toArray()){
   auto n=v.toObject();auto id=numericId(n["id"].toString());
   loadNode(QJsonObject{{"id",qint64(id)},{"position",n["position"]},
     {"internal-data",QJsonObject{{"model-name",n["type"]},{"values",n["values"].toObject()}}}});
  }
  auto index=[&](NodeId id,PortType t,const QString &name){
   auto *n=delegateModel<ShaderNode>(id);
   for(unsigned i=0;i<n->nPorts(t);++i)if(n->port(t,i)["name"].toString()==name)return i;
   throw std::runtime_error("Missing port");
  };
  for(auto v:o["edges"].toArray()){
   auto e=v.toObject(),a=e["from"].toObject(),b=e["to"].toObject();
   auto from=numericId(a["nodeId"].toString()),to=numericId(b["nodeId"].toString());
   ConnectionId c{from,index(from,PortType::Out,a["port"].toString()),to,index(to,PortType::In,b["port"].toString())};
   if(!connectionPossible(c))throw std::runtime_error("Invalid native connection");
   addConnection(c);
  }
 }
};

class CrystalPainter:public DefaultNodePainter{
public:
 QPointF cursor;bool enabled=true,active=false;
 void paint(QPainter *p,NodeGraphicsObject &n) const override{
  DefaultNodePainter::paint(p,n);
  if(!enabled||!active)return;
  auto r=n.boundingRect().adjusted(10,10,-10,-10);auto local=n.mapFromScene(cursor);
  if(QLineF(local,r.center()).length()>320)return;
  p->save();QPainterPath clip;clip.addRoundedRect(r,9,9);p->setClipPath(clip);
  QRadialGradient light(local,180);light.setColorAt(0,QColor(152,195,255,65));light.setColorAt(1,QColor(152,195,255,0));
  p->fillRect(r,light);p->restore();
 }
};
class CrystalView:public GraphicsView{
 CrystalPainter *crystal;
 Graph *graph;
 Compiler *compiler;
 QJsonObject clipboard;
public:
 CrystalView(DataFlowGraphicsScene *scene,CrystalPainter *p,Graph *g,Compiler *c):GraphicsView(scene),crystal(p),graph(g),compiler(c){
  setMouseTracking(true);setScaleRange(.2,3.0);
 }
 void onCopySelectedObjects() override{
  QSet<QString> selected;
  for(auto *item:scene()->selectedItems())if(auto *n=qgraphicsitem_cast<NodeGraphicsObject*>(item))
   selected.insert("node_"+QString::number(qulonglong(n->nodeId())+1));
  QJsonArray nodes,edges;auto full=graph->exportGraph();
  for(auto v:full["nodes"].toArray())if(selected.contains(v.toObject()["id"].toString()))nodes.append(v);
  for(auto v:full["edges"].toArray()){
   auto e=v.toObject();if(selected.contains(e["from"].toObject()["nodeId"].toString())&&selected.contains(e["to"].toObject()["nodeId"].toString()))edges.append(v);
  }
  clipboard={{"version",1},{"nodes",nodes},{"edges",edges}};
 }
 void onDuplicateSelectedObjects()override{onCopySelectedObjects();onPasteObjects();}
 void onPasteObjects()override{
  // Only paste the validated in-process graph fragment. Never pass arbitrary
  // clipboard JSON to QtNodes' unvalidated native scene deserializer.
  try{
   auto selected=clipboard["nodes"].toArray();if(selected.isEmpty())return;
   auto full=graph->exportGraph();auto nodes=full["nodes"].toArray(),edges=full["edges"].toArray();
   bool hasOutput=false;for(auto v:nodes)hasOutput|=v.toObject()["type"]=="output_color";
   QSet<QString> accepted;
   for(auto v:selected){auto n=v.toObject();if(n["type"]=="output_color"&&hasOutput)continue;accepted.insert(n["id"].toString());}
   if(accepted.isEmpty())return;
   // Create/Connect commands are undoable and retain the original QtNodes ids.
   auto &undo=getNodeScene()->undoStack();
   // Validate fragment before mutation; source nodes may contain edited values.
   QJsonArray fragmentNodes,fragmentEdges;
   for(auto v:selected)if(accepted.contains(v.toObject()["id"].toString()))fragmentNodes.append(v);
   for(auto v:clipboard["edges"].toArray()){
    auto e=v.toObject();if(accepted.contains(e["from"].toObject()["nodeId"].toString())&&accepted.contains(e["to"].toObject()["nodeId"].toString()))fragmentEdges.append(v);
   }
   compiler->run("validate",bytes({{"version",1},{"nodes",fragmentNodes},{"edges",fragmentEdges}}));
   if(nodes.size()+fragmentNodes.size()>512||edges.size()+fragmentEdges.size()>4096)throw std::runtime_error("Graph size limit");
   QHash<QString,NodeId> ids;
   undo.beginMacro("Paste nodes");
   for(auto v:fragmentNodes){
    auto n=v.toObject(),pos=n["position"].toObject();auto before=graph->allNodeIds();
    undo.push(new CreateCommand(getNodeScene(),n["type"].toString(),QPointF(pos["x"].toDouble()+40,pos["y"].toDouble()+40)));
    for(auto id:graph->allNodeIds())if(!before.count(id)){
     ids[n["id"].toString()]=id;
     graph->delegateModel<ShaderNode>(id)->load({{"model-name",n["type"]},{"values",n["values"]}});
    }
   }
   for(auto v:fragmentEdges){
    auto e=v.toObject(),a=e["from"].toObject(),b=e["to"].toObject();
    auto from=ids[a["nodeId"].toString()],to=ids[b["nodeId"].toString()];
    auto portIndex=[&](NodeId id,PortType t,QString name){auto *n=graph->delegateModel<ShaderNode>(id);for(unsigned i=0;i<n->nPorts(t);++i)if(n->port(t,i)["name"].toString()==name)return i;return unsigned(-1);};
    ConnectionId c{from,portIndex(from,PortType::Out,a["port"].toString()),to,portIndex(to,PortType::In,b["port"].toString())};
    if(graph->connectionPossible(c))undo.push(new ConnectCommand(getNodeScene(),c));
   }
   undo.endMacro();
  }catch(const std::exception &e){QMessageBox::warning(this,"Paste graph",QString::fromUtf8(e.what()));}
 }
 void mouseMoveEvent(QMouseEvent *e)override{
  crystal->cursor=mapToScene(e->position().toPoint());crystal->active=true;
  GraphicsView::mouseMoveEvent(e);if(crystal->enabled)viewport()->update();
 }
 void leaveEvent(QEvent *e)override{crystal->active=false;viewport()->update();GraphicsView::leaveEvent(e);}
 void drawBackground(QPainter *p,const QRectF &r)override{
  p->fillRect(r,palette().color(QPalette::Base));p->setPen(palette().color(QPalette::Mid));
  const double step=24;
  for(double y=std::floor(r.top()/step)*step;y<r.bottom();y+=step)
   for(double x=std::floor(r.left()/step)*step;x<r.right();x+=step)p->drawPoint(QPointF(x,y));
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
  QMainWindow win;auto *view=new CrystalView(&scene,crystal,&graph,&compiler);win.setCentralWidget(view);
  win.setWindowTitle("HyperShader · Native Graph Studio");win.resize(1120,720);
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
  win.statusBar()->showMessage("Right-click canvas to add nodes · drag ports to connect");
  if(app.arguments().size()==4&&app.arguments()[1]=="--self-test"){
   validatedImport(read(app.arguments()[2]));
   auto o=graph.exportGraph();
   if(o["nodes"].toArray().size()!=2||o["edges"].toArray().size()!=1)return 5;
   if(!graph.nodeExists(11)||!graph.nodeExists(16))return 6;
   win.show();app.processEvents();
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
   auto *n=graph.delegateModel<ShaderNode>(11);n->setParameter("r",0.625);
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
 }catch(const std::exception &e){qCritical()<<e.what();return 1;}
}
