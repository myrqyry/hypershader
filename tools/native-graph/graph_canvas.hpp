#pragma once
#include <QtNodes/DataFlowGraphModel>
#include <QtNodes/DataFlowGraphicsScene>
#include <QtNodes/GraphicsView>
#include <QtNodes/NodeDelegateModelRegistry>
#include <QtNodes/internal/NodeGraphicsObject.hpp>
#include <QtNodes/internal/DefaultNodePainter.hpp>
#include <QtNodes/NodeStyle>
#include <QtNodes/internal/AbstractNodeGeometry.hpp>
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
#include <array>
#include <tuple>
#include <QMouseEvent>
#include <QUndoStack>
#include <QStandardPaths>
#include <QDebug>
#include <algorithm>
#include <functional>
#include <chrono>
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
// Small editable piecewise-linear lifetime curve. The spin boxes remain
// the authoritative values, so drag edits and document loads share one path.
class ParticleCurveWidget final : public QWidget {
 std::array<QPointer<QDoubleSpinBox>,3> knots;
 int active=-1;
 double topValue;
 QRectF area()const{return QRectF(12,9,std::max(1,width()-24),std::max(1,height()-28));}
 QPointF point(int i)const{
  auto r=area();return {r.left()+r.width()*i*.5,r.bottom()-r.height()*knots[i]->value()/topValue};
 }
 void edit(const QPointF &p){
  if(active<0||!knots[active])return;
  knots[active]->setValue(std::clamp((area().bottom()-p.y())/area().height()*topValue,0.0,topValue));
 }
public:
 ParticleCurveWidget(QWidget *parent,QDoubleSpinBox*a,QDoubleSpinBox*b,QDoubleSpinBox*c,double max)
  :QWidget(parent),knots{a,b,c},topValue(max){
  setMinimumSize(155,80);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
  setToolTip("Drag a knot vertically. X positions are 0%, 50%, and 100% of particle lifetime.");
  for(auto &k:knots)connect(k,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this]{update();});
 }
protected:
 void paintEvent(QPaintEvent*)override{
  QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
  auto r=area();p.fillRect(r,palette().color(QPalette::Base));
  p.setPen(palette().color(QPalette::Mid));p.drawRect(r);p.drawLine(QPointF(r.center().x(),r.top()),QPointF(r.center().x(),r.bottom()));
  p.setPen(QPen(palette().color(QPalette::Highlight),2));p.drawLine(point(0),point(1));p.drawLine(point(1),point(2));
  for(int i=0;i<3;i++){p.setBrush(palette().color(QPalette::Highlight));p.drawEllipse(point(i),4,4);}
  p.setPen(palette().color(QPalette::Text));p.drawText(QRectF(r.left(),r.bottom()+2,r.width(),16),Qt::AlignCenter,"0%           50%           100%");
 }
 void mousePressEvent(QMouseEvent *e)override{
  if(e->button()!=Qt::LeftButton)return;
  active=std::clamp(qRound((e->position().x()-area().left())/area().width()*2),0,2);edit(e->position());e->accept();
 }
 void mouseMoveEvent(QMouseEvent *e)override{if(active>=0){edit(e->position());e->accept();}}
 void mouseReleaseEvent(QMouseEvent *e)override{if(active>=0){edit(e->position());active=-1;e->accept();}}
};
class ShaderNode:public NodeDelegateModel{
 QJsonObject def,values;
 std::function<void(const QString&,const QJsonValue&,const QJsonValue&)> recordParameter;
 void changeParameter(const QString&key,const QJsonValue&next){
  const auto before=values.value(key);
  if(before==next)return;
  if(recordParameter)recordParameter(key,before,next);
  else applyParameter(key,next);
 }

 QPointer<QWidget> controls;
 QHash<QString,QDoubleSpinBox*> numbers;
 QHash<QString,QCheckBox*> checks;
 QHash<QString,QList<QDoubleSpinBox*>> vectors;
 QJsonArray controlDefs()const{return def.contains("controls")?def["controls"].toArray():def["inputs"].toArray();}
 QJsonValue fallback(const QString &key)const{
  if(values.contains(key))return values.value(key);
  for(auto p:controlDefs()){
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
  adaptPalette(QApplication::palette());
  for(auto p:controlDefs()){auto a=p.toObject();if(a.contains("default"))values[a["name"].toString()]=a["default"];}
 }
 void adaptPalette(const QPalette &pal){
  auto st=nodeStyle();
  st.GradientColor0=pal.color(QPalette::Button).lighter(108);
  st.GradientColor1=pal.color(QPalette::Button);
  st.GradientColor2=pal.color(QPalette::Window);
  st.GradientColor3=pal.color(QPalette::Window);
  st.FontColor=pal.color(QPalette::WindowText);
  st.FontColorFaded=pal.color(QPalette::Text);
  st.NormalBoundaryColor=pal.color(QPalette::Mid);
  st.SelectedBoundaryColor=pal.color(QPalette::Highlight);
  st.ConnectionPointColor=pal.color(QPalette::Mid);
  st.FilledConnectionPointColor=pal.color(QPalette::Highlight);
  st.ShadowEnabled=false;st.Opacity=1;
  setNodeStyle(st);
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
 void setHistoryRecorder(std::function<void(const QString&,const QJsonValue&,const QJsonValue&)> callback){recordParameter=std::move(callback);}
 void applyParameter(const QString&key,const QJsonValue&value){
  if(value.isUndefined())values.remove(key);else values[key]=value;
  if(auto*spin=numbers.value(key)){QSignalBlocker block(spin);spin->setValue(fallback(key).toDouble());}
  if(auto*check=checks.value(key)){QSignalBlocker block(check);check->setChecked(fallback(key).toBool());}
  const auto components=vectors.value(key);
  for(int i=0;i<components.size();++i){QSignalBlocker block(components[i]);components[i]->setValue(component(fallback(key),i));}
  if(controls)for(const auto&prefix:{QString("alpha_curve"),QString("size_curve")})
   if(key.startsWith(prefix))if(auto*curve=controls->findChild<QWidget*>("hsParticleCurve_"+prefix))curve->update();
 }

 QWidget *embeddedWidget() override{
  if(controls)return controls;
  auto *panel=new QWidget;auto *form=new QFormLayout(panel);form->setContentsMargins(4,2,4,2);
  for(auto p:controlDefs()){
   auto a=p.toObject();auto key=a["name"].toString(), type=a["type"].toString();
   if(type=="float"||type=="int"){
    auto *spin=new QDoubleSpinBox(panel);spin->setDecimals(type=="int"?0:5);
    if(def.contains("controls")){
     spin->setRange(a["min"].toDouble(),a["max"].toDouble());
     spin->setSingleStep(a["step"].toDouble());
    }else{spin->setRange(-1e9,1e9);spin->setSingleStep(type=="int"?1:0.01);}
    spin->setKeyboardTracking(false);spin->setValue(fallback(key).toDouble());
    spin->setObjectName("hsGraphValue_"+key);numbers[key]=spin;form->addRow(a["label"].toString(key),spin);
    QObject::connect(spin,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this,key](double v){changeParameter(key,v);});
   }else if(type=="float2"||type=="float3"||type=="float4"){
    auto *row=new QWidget(panel);auto *h=new QHBoxLayout(row);h->setContentsMargins(0,0,0,0);h->setSpacing(3);
    auto count=type.right(1).toInt();
    for(int i=0;i<count;++i){
     auto *spin=new QDoubleSpinBox(row);spin->setDecimals(4);spin->setRange(-1e9,1e9);spin->setSingleStep(.01);
     spin->setObjectName("hsGraphValue_"+key+"_"+QString("xyzw").mid(i,1));spin->setToolTip(QString("xyzw").mid(i,1));spin->setValue(component(fallback(key),i));spin->setMaximumWidth(85);spin->setKeyboardTracking(false);
     vectors[key].append(spin);h->addWidget(spin);
     QObject::connect(spin,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this,key](double){
      QJsonObject o;auto spins=vectors[key];for(int j=0;j<spins.size();++j)o[QString("xyzw").mid(j,1)]=spins[j]->value();changeParameter(key,o);
     });
    }
    form->addRow(a["label"].toString(key),row);
   }else if(type=="bool"){
    auto *check=new QCheckBox(panel);check->setObjectName("hsGraphValue_"+key);check->setChecked(fallback(key).toBool());checks[key]=check;
    form->addRow(a["label"].toString(key),check);
    QObject::connect(check,&QCheckBox::toggled,this,[this,key](bool v){changeParameter(key,v);});
   }
  }
  if(name()=="particle_lifetime"){
   for(auto prefix:{QString("alpha_curve"),QString("size_curve")}){
    auto *a=numbers.value(prefix+"_start"),*b=numbers.value(prefix+"_mid"),*c=numbers.value(prefix+"_end");
    if(a&&b&&c){
     auto *curve=new ParticleCurveWidget(panel,a,b,c,b->maximum());
     curve->setObjectName("hsParticleCurve_"+prefix);
     form->addRow(prefix=="alpha_curve"?"Opacity curve":"Size curve",curve);
    }
   }
  }
  if(!form->rowCount()){delete panel;return nullptr;}
  controls=panel;return panel;
 }
 void setParameter(const QString &key,double v){if(numbers.contains(key))numbers[key]->setValue(v);else changeParameter(key,v);}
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
// Same history as QtNodes structure commands. Resolve the ID at replay,
// since deleting and undoing a node recreates its delegate and widgets.
class ParameterCommand final:public QUndoCommand{
 QPointer<DataFlowGraphModel> graph;
 NodeId node;
 QString type,key;
 QJsonValue before,after;
 std::chrono::steady_clock::time_point time=std::chrono::steady_clock::now();
 void apply(const QJsonValue&expected,const QJsonValue&desired){
  auto*n=graph&&graph->nodeExists(node)?graph->delegateModel<ShaderNode>(node):nullptr;
  if(!n||n->name()!=type||n->parameters().value(key)!=expected){
   qWarning()<<"Skipped stale graph parameter history"<<node<<key;setObsolete(true);return;
  }
  n->applyParameter(key,desired);
 }
public:
 ParameterCommand(DataFlowGraphModel*g,NodeId id,QString model,QString k,QJsonValue b,QJsonValue a)
  :graph(g),node(id),type(std::move(model)),key(std::move(k)),before(std::move(b)),after(std::move(a)){
  setText("Edit "+key);
 }
 void undo()override{apply(after,before);}
 void redo()override{apply(before,after);}
 // Collapse rapid increments / particle curve samples on the same key.
 // Different parameters, boolean clicks and structural edits remain separate.
 int id()const override{return after.isBool()?-1:731;}
 bool mergeWith(const QUndoCommand*other)override{
  auto*c=dynamic_cast<const ParameterCommand*>(other);
  if(!c||graph!=c->graph||node!=c->node||type!=c->type||key!=c->key||after!=c->before||
     c->time-time>std::chrono::milliseconds(300))return false;
  after=c->after;time=c->time;setObsolete(before==after);return true;
 }
};
class Graph:public DataFlowGraphModel{
public:
 using DataFlowGraphModel::DataFlowGraphModel;
 QString name="Untitled Shader";
 void bindParameterHistory(QUndoStack&stack){
  auto bind=[this,safe=QPointer<QUndoStack>(&stack)](NodeId id){
   auto*n=delegateModel<ShaderNode>(id);if(!n)return;
   n->setHistoryRecorder([this,id,type=n->name(),safe](const QString&key,const QJsonValue&before,const QJsonValue&after){
    if(safe)safe->push(new ParameterCommand(this,id,type,key,before,after));
    else if(auto*live=delegateModel<ShaderNode>(id))live->applyParameter(key,after);
   });
  };
  QObject::connect(this,&AbstractGraphModel::nodeCreated,this,bind);
  for(auto id:allNodeIds())bind(id);
 }

 NodeId addNode(const QString type) override {
  if(allNodeIds().size()>=512)return InvalidNodeId;
  if(type=="output_color")for(auto id:allNodeIds())if(delegateModel<ShaderNode>(id)->name()==type)return InvalidNodeId;
  return DataFlowGraphModel::addNode(type);
 }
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
  const auto size=n.nodeScene()->nodeGeometry().size(n.nodeId());auto r=QRectF(QPointF(0,0),QSizeF(size));auto local=n.mapFromScene(cursor);
  if(QLineF(local,r.center()).length()>320)return;
  p->save();QPainterPath clip;clip.addRoundedRect(r,9,9);p->setClipPath(clip);
  QRadialGradient light(local,180);auto color=QApplication::palette().color(QPalette::Highlight);color.setAlpha(65);light.setColorAt(0,color);color.setAlpha(0);light.setColorAt(1,color);
  p->fillRect(r,light);p->restore();
 }
};
class CrystalView:public GraphicsView{
 CrystalPainter *crystal;
 Graph *graph;
 QJsonObject clipboard;
public:
 CrystalView(DataFlowGraphicsScene *scene,CrystalPainter *p,Graph *g):GraphicsView(scene),crystal(p),graph(g){
  setMouseTracking(true);setScaleRange(.2,3.0);
  graph->bindParameterHistory(scene->undoStack());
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
   // Keep only edges between accepted local nodes.
   QJsonArray fragmentNodes,fragmentEdges;
   for(auto v:selected)if(accepted.contains(v.toObject()["id"].toString()))fragmentNodes.append(v);
   for(auto v:clipboard["edges"].toArray()){
    auto e=v.toObject();if(accepted.contains(e["from"].toObject()["nodeId"].toString())&&accepted.contains(e["to"].toObject()["nodeId"].toString()))fragmentEdges.append(v);
   }
   // Clipboard is private and populated only from this typed model.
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
