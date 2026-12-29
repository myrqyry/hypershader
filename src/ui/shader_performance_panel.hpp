#pragma once
#include "shader_performance_model.hpp"
#include "light_position_pad.hpp"
#include "../interop/modulation_matrix.h"
#include "../interop/program_color_v1.h"
#include <util/platform.h>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSlider>
#include <QLineEdit>
#include <QFileDialog>
#include <QFileInfo>
#include <QScrollBar>
#include <QVariant>
#include <QAbstractSpinBox>
#include <QColorDialog>
#include <QTimer>
#include <QRandomGenerator>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QApplication>
#include <QPointer>
#include <QHash>
#include <QProgressBar>
#include <callback/calldata.h>
#include <callback/proc.h>
#include <functional>
#include <memory>

class ShaderPerformancePanel : public QWidget {
public:
 using Target=std::function<QString()>;
 explicit ShaderPerformancePanel(Target target,QWidget*parent=nullptr):QWidget(parent),targetUuid(std::move(target)){
  auto*l=new QVBoxLayout(this);l->setContentsMargins(6,6,6,6);l->setSpacing(4);
  status=new QLabel("Select a hypershader instance above.",this);status->setWordWrap(true);
  status->setTextFormat(Qt::PlainText);status->setObjectName("hsPerformanceStatus");l->addWidget(status);
  signalLabel=new QLabel(this);signalLabel->setTextFormat(Qt::PlainText);signalLabel->setWordWrap(true);signalLabel->setObjectName("hsPerformanceSignals");l->addWidget(signalLabel);
  meter=new QProgressBar(this);meter->setRange(0,1000);meter->setTextVisible(false);meter->setFixedHeight(6);meter->hide();l->addWidget(meter);
  auto*transport=new QHBoxLayout;
  enabled=new QPushButton("Bypass",this);enabled->setCheckable(true);enabled->setObjectName("hsPerformanceBypass");
  freeze=new QPushButton("Freeze time",this);freeze->setCheckable(true);freeze->setObjectName("hsPerformanceFreeze");
  refreshButton=new QPushButton("Refresh",this);
  transport->addWidget(enabled);transport->addWidget(freeze);transport->addWidget(refreshButton);l->addLayout(transport);
  connect(enabled,&QPushButton::clicked,this,[this](bool bypass){withTarget([&](obs_source_t*src,obs_data_t*){obs_source_set_enabled(src,!bypass);});refresh(true);});
  connect(freeze,&QPushButton::clicked,this,[this](bool paused){withTarget([&](obs_source_t*src,obs_data_t*s){
    if(paused){resumeSpeed=obs_data_get_double(s,"speed");obs_data_set_double(s,"speed",0);}
    else obs_data_set_double(s,"speed",resumeSpeed>0?resumeSpeed:1.0);
    obs_source_update(src,s);
  });refresh(true);});
  connect(refreshButton,&QPushButton::clicked,this,[this]{refresh(true);});
  looks=new QGroupBox("Variations · bounded shader controls",this);auto*vl=new QVBoxLayout(looks);vl->setContentsMargins(5,7,5,5);vl->setSpacing(4);
  auto*vr=new QHBoxLayout;auto*random=new QPushButton("Vary",looks);random->setObjectName("hsPerformanceVary");
  strength=new QSlider(Qt::Horizontal,looks);strength->setRange(0,100);strength->setValue(25);strength->setToolTip("Variation amount (% of declared range)");
  auto*strengthLabel=new QLabel("25%",looks);connect(strength,&QSlider::valueChanged,this,[strengthLabel](int v){strengthLabel->setText(QString::number(v)+"%");});
  undoButton=new QPushButton("Undo",looks);undoButton->setObjectName("hsPerformanceUndo");
  vr->addWidget(random);vr->addWidget(strength,1);vr->addWidget(strengthLabel);vr->addWidget(undoButton);vl->addLayout(vr);
  connect(random,&QPushButton::clicked,this,[this]{withTarget([&](obs_source_t*src,obs_data_t*s){auto a=hsCaptureLook(fields,s);undo=a;hsWriteLook(fields,s,hsVaryLook(fields,a,locks,strength->value()/100.,QRandomGenerator::global()->generate()));obs_source_update(src,s);});refresh(true);});
  connect(undoButton,&QPushButton::clicked,this,[this]{withTarget([&](obs_source_t*src,obs_data_t*s){auto previous=hsCaptureLook(fields,s);hsWriteLook(fields,s,undo);undo=previous;obs_source_update(src,s);});refresh(true);});
  auto*ab=new QHBoxLayout;auto*a=new QPushButton("Set A",looks);auto*b=new QPushButton("Set B",looks);
  a->setObjectName("hsPerformanceCaptureA");b->setObjectName("hsPerformanceCaptureB");
  morph=new QSlider(Qt::Horizontal,looks);morph->setRange(0,100);morph->setObjectName("hsPerformanceMorph");morph->setEnabled(false);
  ab->addWidget(a);ab->addWidget(morph,1);ab->addWidget(b);vl->addLayout(ab);
  connect(a,&QPushButton::clicked,this,[this]{withTarget([&](obs_source_t*,obs_data_t*s){lookA=hsCaptureLook(fields,s);});syncLooks();});
  connect(b,&QPushButton::clicked,this,[this]{withTarget([&](obs_source_t*,obs_data_t*s){lookB=hsCaptureLook(fields,s);});syncLooks();});
  connect(morph,&QSlider::valueChanged,this,[this](int value){if(!morph->isSliderDown())applyMorph(value);});
  connect(morph,&QSlider::sliderReleased,this,[this]{applyMorph(morph->value());});
  lookStatus=new QLabel("Lock individual sliders to protect them from variations.",looks);lookStatus->setWordWrap(true);vl->addWidget(lookStatus);l->addWidget(looks);
  scroll=new QScrollArea(this);scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);l->addWidget(scroll,1);
  timer=new QTimer(this);timer->setInterval(500);connect(timer,&QTimer::timeout,this,[this]{if(isVisible())refresh(false);});timer->start();
  setReady(false);
 }
 void refresh(bool force=false){
  if(!isVisible()&&!force)return;
  auto src=resolve();
  if(!src){if(force||!identity.isEmpty()){identity.clear();clearLooks();replaceForm(nullptr,nullptr);formReady=false;setReady(false);status->setText("Select a hypershader instance above.");}enabled->setEnabled(false);signalLabel->clear();meter->hide();return;}
  auto s=settings(src.get());auto p=privateSettings(src.get());
  const QString path=string(s.get(),"shader_file"),state=string(p.get(),"hypershader_live_state");
  const bool ready=!path.isEmpty()&&state=="ready"&&path==string(p.get(),"hypershader_live_path");
  const QString next=targetUuid()+"\n"+path+"\n"+QString::number(obs_data_get_int(p.get(),"hypershader_live_revision"));
  status->setText(QFileInfo(path).fileName()+" · "+(ready?(obs_source_showing(src.get())?"Showing":"Not showing"):(state=="failed"?"Compile failed":"Waiting for native compilation")));
  {QSignalBlocker eb(enabled),fb(freeze);enabled->setChecked(!obs_source_enabled(src.get()));freeze->setChecked(obs_data_get_double(s.get(),"speed")==0);}
  enabled->setEnabled(ready);
  calldata_t cd;calldata_init(&cd);
  QStringList active;
  if(ready&&proc_handler_call(obs_source_get_proc_handler(src.get()),"hypershader_live_status",&cd)){
   bool rendering=calldata_bool(&cd,"rendering"),audio=calldata_bool(&cd,"audio");
   unsigned flags=unsigned(calldata_int(&cd,"signals"));
   if(audio)active<<"Audio";
   const char*names[]={"Tracking","Depth","Flow","Text","Motion","Matte","Subject","Face"};
   for(unsigned i=0;i<8;i++)if(flags&(1u<<i))active<<names[i];
   for(unsigned i=0;i<4;i++)if(flags&(1u<<(8+i)))active<<QString("Input %1").arg(i);
   signalLabel->setText(!rendering?"No recent render":active.isEmpty()?"No live input signals":active.join(" · "));
   meter->setVisible(audio);meter->setValue(int(calldata_int(&cd,"level")));
  }else{signalLabel->clear();meter->hide();}
  calldata_free(&cd);
  if(next!=identity){identity=next;modulationSelection.clear();clearLooks();structureSig.clear();force=true;}
  if(!ready){if(formReady){replaceForm(nullptr,nullptr);formReady=false;structureSig.clear();}setReady(false);return;}
  // Value-only path: identity unchanged and the form is built. Sync widget
  // values in place (no JSON diff, no widget teardown); the structural
  // re-check below runs on force (own writes, Refresh) or every 4th timer
  // tick (~2s), so @show_if visibility, fill-pad presence, and modulation
  // route changes still rebuild -- just not on every value change.
  if(formReady&&!force&&syncValues(s.get())&&++ticksSinceStructure<4){setReady(true);return;}
  // Do not replace a control while its editor has focus or a drag is active;
  // in-place sync above already skipped the focused/dragging widget.
  if(!force){
   if((lightPad&&lightPad->dragging())||(fillPad&&fillPad->dragging()))return;
   auto*focus=QApplication::focusWidget();
   if(focus&&scroll->isAncestorOf(focus))return;
   for(auto*slider:scroll->findChildren<QSlider*>())if(slider->isSliderDown())return;
   for(auto*combo:scroll->findChildren<QComboBox*>())if(combo->view()->isVisible())return;
  }
  std::unique_ptr<obs_properties_t,decltype(&obs_properties_destroy)> props(obs_source_properties(src.get()),obs_properties_destroy);
  if(!props){setReady(false);return;}
  const QString sig=structureSignature(props.get(),s.get());
  ticksSinceStructure=0;
  if(formReady&&sig==structureSig&&syncValues(s.get())){setReady(true);return;}
  fields=hsPerformanceFields(props.get());
  replaceForm(props.get(),s.get());structureSig=sig;formReady=true;setReady(true);
 }
private:
 using Source=std::unique_ptr<obs_source_t,decltype(&obs_source_release)>;
 using Data=std::unique_ptr<obs_data_t,decltype(&obs_data_release)>;
 Target targetUuid;
 QString identity,structureSig,modulationSelection;bool formReady=false;double resumeSpeed=1;
 int ticksSinceStructure=0;
 struct Binding{QPointer<QWidget> widget;int type=0;int listFormat=0;};
 QHash<QString,Binding> bindings;
 QVector<HSPerformanceField> fields;QSet<QString> locks;HSLook lookA,lookB,undo;
 QLabel*status,*lookStatus,*signalLabel;QProgressBar*meter;QPushButton*enabled,*freeze,*refreshButton,*undoButton;QGroupBox*looks;
 QSlider*strength,*morph;QScrollArea*scroll;QTimer*timer;
 QPointer<LightPositionPad> lightPad,fillPad;
 static QString string(obs_data_t*s,const char*k){return s?QString::fromUtf8(obs_data_get_string(s,k)):QString();}
 Source resolve(){return Source(obs_get_source_by_uuid(targetUuid().toUtf8().constData()),obs_source_release);}
 static Data settings(obs_source_t*s){return Data(obs_source_get_settings(s),obs_data_release);}
 static Data privateSettings(obs_source_t*s){return Data(obs_source_get_private_settings(s),obs_data_release);}
 void clearLooks(){fields.clear();locks.clear();lookA.clear();lookB.clear();undo.clear();resumeSpeed=1;QSignalBlocker block(morph);morph->setValue(0);syncLooks();}
 void syncLooks(){undoButton->setEnabled(!undo.isEmpty());morph->setEnabled(!lookA.isEmpty()&&!lookB.isEmpty());lookStatus->setText(QString("A %1  ·  B %2  ·  %3 locked").arg(lookA.isEmpty()?"empty":"saved",lookB.isEmpty()?"empty":"saved").arg(locks.size()));}
 void setReady(bool ready){freeze->setEnabled(ready);looks->setEnabled(ready&&!fields.isEmpty());scroll->setEnabled(ready);syncLooks();}
 template<class F>void withTarget(F f){
  auto src=resolve();if(!src||obs_source_removed(src.get()))return;
  auto s=settings(src.get()),p=privateSettings(src.get());const QString path=string(s.get(),"shader_file");
  const QString now=targetUuid()+"\n"+path+"\n"+QString::number(obs_data_get_int(p.get(),"hypershader_live_revision"));
  if(now!=identity||path!=string(p.get(),"hypershader_live_path")||string(p.get(),"hypershader_live_state")!="ready")return;
  f(src.get(),s.get());
 }
 void applyMorph(int value){
  if(lookA.isEmpty()||lookB.isEmpty())return;
  withTarget([&](obs_source_t*src,obs_data_t*s){undo=hsCaptureLook(fields,s);hsWriteLook(fields,s,hsMorphLook(fields,lookA,lookB,value/100.));obs_source_update(src,s);});
  refresh(false);
 }
 void write(const QString&key,const QVariant&value,const QString&token){
  if(token!=identity)return;
  bool changed=false;
  withTarget([&](obs_source_t*src,obs_data_t*s){
   const QByteArray k=key.toUtf8();
   if(value.typeId()==QMetaType::Bool&&obs_data_get_bool(s,k.constData())==value.toBool())return;
   if(value.typeId()==QMetaType::Double&&std::abs(obs_data_get_double(s,k.constData())-value.toDouble())<1e-9)return;
   if((value.typeId()==QMetaType::Int||value.typeId()==QMetaType::LongLong)&&obs_data_get_int(s,k.constData())==value.toLongLong())return;
   if(value.typeId()==QMetaType::QString&&string(s,k.constData())==value.toString())return;
   changed=true;
   switch(value.typeId()){
   case QMetaType::Bool:obs_data_set_bool(s,k.constData(),value.toBool());break;
   case QMetaType::Double:obs_data_set_double(s,k.constData(),value.toDouble());break;
   case QMetaType::LongLong:case QMetaType::Int:obs_data_set_int(s,k.constData(),value.toLongLong());break;
   default:obs_data_set_string(s,k.constData(),value.toString().toUtf8().constData());break;
   }
   // Explicit new channel selection must not keep an obsolete legacy UUID.
   if(key.startsWith("channel")&&key.endsWith("_source"))
    obs_data_set_string(s,(key.left(key.size()-7)+"_uuid").toUtf8().constData(),"");
   obs_source_update(src,s);
  });
  if(changed){
   // Only restore focus for the field that initiated this edit. If the
   // user has already moved elsewhere or switched targets, do not steal it.
   QPointer<QWidget> focused=QApplication::focusWidget();
   QString name;
   for(auto*w=focused.data();w&&w!=scroll;w=w->parentWidget()){
    if(w->objectName()=="hsLiveEditor_"+key||w->objectName()=="hsLiveSlider_"+key||
       w->objectName()=="hsLive_"+key){name=w->objectName();break;}
   }
   QTimer::singleShot(0,this,[this,token,focused,name]{
    if(token!=identity)return;
    bool restore=focused&&QApplication::focusWidget()==focused&&!name.isEmpty();
    refresh(true);
    if(restore&&token==identity)
     if(auto*w=scroll->widget()->findChild<QWidget*>(name);w&&w->isEnabled()&&w->isVisible())
      w->setFocus(Qt::OtherFocusReason);
   });
  }
 }

 // Structural fingerprint of everything replaceForm() renders: property
 // names/types/visibility/enabled, list items, numeric ranges, fill-pad
 // presence, and modulation routes. Value changes do not alter it.
 QString structureSignature(obs_properties_t*p,obs_data_t*s){
  QString sig;sig.reserve(4096);
  std::function<void(obs_properties_t*)> walk=[&](obs_properties_t*props){
   for(auto*v=obs_properties_first(props);v;obs_property_next(&v)){
    const auto type=obs_property_get_type(v);
    sig+=QString::fromUtf8(obs_property_name(v));sig+='|';
    sig+=QString::number(int(type));
    sig+=obs_property_visible(v)?'v':'-';sig+=obs_property_enabled(v)?'e':'-';sig+=';';
    if(type==OBS_PROPERTY_GROUP)walk(obs_property_group_content(v));
    else if(type==OBS_PROPERTY_LIST){
     const auto fmt=obs_property_list_format(v);
     for(size_t i=0;i<obs_property_list_item_count(v);i++){
      sig+=QString::fromUtf8(obs_property_list_item_name(v,i));sig+='=';
      sig+=fmt==OBS_COMBO_FORMAT_INT?QString::number(obs_property_list_item_int(v,i))
                                    :QString::fromUtf8(obs_property_list_item_string(v,i));
      sig+=obs_property_list_item_disabled(v,i)?"!;":";";
     }
    }else if(type==OBS_PROPERTY_FLOAT)
     sig+=QString("%1/%2/%3;").arg(obs_property_float_min(v)).arg(obs_property_float_max(v)).arg(obs_property_float_step(v));
    else if(type==OBS_PROPERTY_INT)
     sig+=QString("%1/%2/%3;").arg(obs_property_int_min(v)).arg(obs_property_int_max(v)).arg(obs_property_int_step(v));
   }
  };
  if(p)walk(p);
  sig+="fill=";
  sig+=(string(s,"shader_file")=="shaders/root/filter.sight_relight.effect"&&obs_data_get_int(s,"param_fill_mode")>0)?'1':'0';
  const hs_mod_matrix matrix=hs_mod_read(s);
  sig+=";routes="+QString::number(matrix.count);
  for(size_t i=0;i<matrix.count;i++){
   const auto&r=matrix.routes[i];
   sig+=QString(";%1,%2,%3,%4,%5,%6,%7").arg(QString::fromUtf8(r.param)).arg(r.driver)
        .arg(r.depth).arg(r.hz).arg(r.age).arg(QString::fromUtf8(r.uuid)).arg(QString::fromUtf8(r.formula));
  }
  return sig;
 }
 // Push current settings into existing widgets. Skips the focused editor,
 // a dragging slider/pad, and an open combo popup so sync never fights the
 // user. Returns false when a value cannot be represented in place (dead
 // widget, combo value not among its items) and a rebuild is required.
 bool syncValues(obs_data_t*s){
  if(!s)return false;
  auto*focus=QApplication::focusWidget();
  for(auto it=bindings.begin();it!=bindings.end();++it){
   const QString&key=it.key();QWidget*w=it->widget;
   if(!w)return false;
   if(focus&&(w==focus||w->isAncestorOf(focus)))continue;
   const QByteArray k=key.toUtf8();
   switch(obs_property_type(it->type)){
   case OBS_PROPERTY_BOOL:
    if(auto*c=qobject_cast<QCheckBox*>(w)){QSignalBlocker b(c);c->setChecked(obs_data_get_bool(s,k.constData()));}
    break;
   case OBS_PROPERTY_FLOAT:case OBS_PROPERTY_INT:{
    auto*spin=w->findChild<QDoubleSpinBox*>("hsLiveEditor_"+key);
    if(!spin)return false;
    const double value=it->type==OBS_PROPERTY_INT?double(obs_data_get_int(s,k.constData()))
                                                 :obs_data_get_double(s,k.constData());
    {QSignalBlocker b(spin);spin->setValue(value);}
    if(auto*slider=w->findChild<QSlider*>("hsLiveSlider_"+key)){
     if(!slider->isSliderDown()){
      const double lo=spin->minimum(),hi=spin->maximum();
      QSignalBlocker b(slider);
      slider->setValue(hi>lo?qRound((spin->value()-lo)/(hi-lo)*1000):0);
     }
    }
    if(auto*lock=w->findChild<QCheckBox*>("hsLiveLock_"+key)){
     QSignalBlocker b(lock);lock->setChecked(locks.contains(key));
    }
    break;}
   case OBS_PROPERTY_LIST:{
    auto*c=qobject_cast<QComboBox*>(w);
    if(!c)return false;
    if(c->view()->isVisible())continue;
    QVariant current=it->listFormat==OBS_COMBO_FORMAT_INT
     ?QVariant::fromValue((qlonglong)obs_data_get_int(s,k.constData()))
     :QVariant(string(s,k.constData()));
    const int index=c->findData(current);
    if(index<0)return false;
    QSignalBlocker b(c);c->setCurrentIndex(index);
    break;}
   case OBS_PROPERTY_TEXT:
    if(auto*e=qobject_cast<QLineEdit*>(w)){
     const QString text=string(s,k.constData());
     if(e->text()!=text){QSignalBlocker b(e);e->setText(text);}
    }
    break;
   case OBS_PROPERTY_PATH:
    if(auto*b=qobject_cast<QPushButton*>(w)){
     QString name=QFileInfo(string(s,k.constData())).fileName();
     b->setText(name.isEmpty()?"Choose file":name);
    }
    break;
   case OBS_PROPERTY_COLOR:case OBS_PROPERTY_COLOR_ALPHA:{
    auto*b=qobject_cast<QPushButton*>(w);
    if(!b)b=w->findChild<QPushButton*>();
    if(!b)return false;
    const bool has=obs_data_has_user_value(s,k.constData())||obs_data_has_default_value(s,k.constData());
    const auto val=uint32_t(obs_data_get_int(s,k.constData()));
    QColor color(val&255,(val>>8)&255,(val>>16)&255,(val>>24)&255);
    b->setText(has?color.name():"Shader default");
    break;}
   default:break;
   }
  }
  if(lightPad&&!lightPad->dragging())
   lightPad->setPosition(obs_data_get_double(s,"param_light_x"),obs_data_get_double(s,"param_light_y"));
  if(fillPad&&!fillPad->dragging())
   fillPad->setPosition(obs_data_get_double(s,"param_fill_x"),obs_data_get_double(s,"param_fill_y"));
  return true;
 }
 void replaceForm(obs_properties_t*p,obs_data_t*s){
  int y=scroll->verticalScrollBar()->value();
  auto*body=new QWidget;auto*l=new QVBoxLayout(body);l->setContentsMargins(0,0,0,0);l->setSpacing(5);
  lightPad=nullptr;fillPad=nullptr;bindings.clear();
  if(p&&s){
   if(string(s,"shader_file")=="shaders/root/filter.sight_relight.effect"){
    const auto has=[&](const QString &key){return std::any_of(fields.begin(),fields.end(),[&](const auto &f){return f.key==key&&f.min==-1.&&f.max==2.;});};
    const auto addPosition=[&](bool fill){
     const QByteArray xKey=fill?"param_fill_x":"param_light_x",yKey=fill?"param_fill_y":"param_light_y";
     if(!has(QString::fromUtf8(xKey))||!has(QString::fromUtf8(yKey)))return;
     const QString token=identity;
     auto*box=new QGroupBox(fill?"Fill light position":"Key light position",body);auto*bl=new QVBoxLayout(box);
     auto *pad=new LightPositionPad(obs_data_get_double(s,xKey.constData()),obs_data_get_double(s,yKey.constData()),[this,token,fill,xKey,yKey](double x,double y){
      if(token!=identity)return;
      bool changed=false;
      withTarget([&](obs_source_t*src,obs_data_t*cfg){
       if(fill&&obs_data_get_int(cfg,"param_fill_mode")==0)return;
       if(obs_data_get_double(cfg,xKey.constData())==x&&obs_data_get_double(cfg,yKey.constData())==y)return;
       undo=hsCaptureLook(fields,cfg);
       obs_data_set_double(cfg,xKey.constData(),x);obs_data_set_double(cfg,yKey.constData(),y);
       obs_source_update(src,cfg);changed=true;
      });
      if(changed){
       auto current=fill?fillPad:lightPad;
       const bool focused=current&&current->hasFocus();
       QTimer::singleShot(0,this,[this,token,focused,fill]{
        if(token!=identity)return;
        refresh(true);
        auto next=fill?fillPad:lightPad;
        if(focused&&next&&token==identity)next->setFocus(Qt::OtherFocusReason);
       });
      }
     },box);
     if(fill){fillPad=pad;pad->setObjectName("hsFillPositionPad");pad->setAccessibleName("Fill light position");}
     else lightPad=pad;
     bl->addWidget(pad);auto*hint=new QLabel("Inner rectangle = image · drag to place light · release to apply",box);
     hint->setWordWrap(true);bl->addWidget(hint);l->addWidget(box);
    };
    addLightingRhythm(l,s);
    addPosition(false);
    if(obs_data_get_int(s,"param_fill_mode")>0)addPosition(true);
   }
   auto*inputs=new QGroupBox("Requested inputs",body);auto*il=new QFormLayout(inputs);
   for(auto*v=obs_properties_first(p);v;obs_property_next(&v)){
    QString key=QString::fromUtf8(obs_property_name(v));
    if(!obs_property_visible(v))continue;
    if(key=="enable_sound"||key=="audio_source"||key=="sight_use_tracking"||key=="sight_tracking_channel"||key=="mp_controlnet_model")
     addField(il,v,s);
    else if(key.startsWith("channel")&&key.endsWith("_group"))addGroup(l,v,s);
   }
   if(il->rowCount())l->insertWidget(0,inputs);else delete inputs;
   addModulation(l,s);
   for(const char*key:{"shader_params_group","global_overrides_group"})
    if(auto*v=obs_properties_get(p,key))addGroup(l,v,s);
  }
  l->addStretch();
  // Disable old editors before removing them: focus-out must not commit
  // stale settings while the replacement form is being installed.
  if(auto*old=scroll->widget())for(auto*child:old->findChildren<QWidget*>())child->blockSignals(true);
  auto*old=scroll->takeWidget();scroll->setWidget(body);
  if(old)old->deleteLater();
  scroll->verticalScrollBar()->setValue(y);
 }
 void addLightingRhythm(QVBoxLayout*l,obs_data_t*s){
  auto*g=new QGroupBox("Lighting rhythm");auto*form=new QVBoxLayout(g);
  auto*source=new QComboBox(g);source->setObjectName("hsLightingRhythmSource");
  source->addItems({"Timeline · musical cues","Audio · live beat and bass"});
  auto*description=new QLabel(g);description->setWordWrap(true);description->setTextFormat(Qt::PlainText);
  auto*bind=new QPushButton("Add rhythm routes",g);bind->setObjectName("hsLightingRhythmBind");
  const auto path=string(s,"shader_file"),token=identity;
  auto describe=[=](int mode){
   description->setText(mode==0?
    "Key: beat +15% · fill: chorus +15% · rim: accent +20%. Requires authored Timeline cues.":
    "Key: beat +15% · fill: bass +15% · rim: kick +20%. Requires an enabled audio source.");
  };
  describe(0);connect(source,qOverload<int>(&QComboBox::currentIndexChanged),g,describe);
  connect(bind,&QPushButton::clicked,this,[=]{
   if(token!=identity)return;
   bool changed=false;
   withTarget([&](obs_source_t*src,obs_data_t*cfg){
    if(source->currentIndex()==1&&(!obs_data_get_bool(cfg,"enable_sound")||string(cfg,"audio_source").isEmpty())){
     description->setText("Enable audio and select its source in Requested inputs first.");return;
    }
    auto current=hs_mod_read(cfg);
    const char*keys[]={"param_key_strength","param_fill_strength","param_rim_strength"};
    const int timeline[]={HS_MOD_INTENT_FIRST+SYNAPSE_BEAT_PULSE,HS_MOD_INTENT_FIRST+SYNAPSE_CHORUS_POWER,HS_MOD_INTENT_FIRST+SYNAPSE_ACCENT_HIT};
    const int audio[]={5,3,4};const double depths[]={.15,.15,.20};
    const auto*drivers=source->currentIndex()==0?timeline:audio;
    auto proposed=current;bool added=false;
    for(int i=0;i<3;++i){
     const QString key=QString::fromUtf8(keys[i]);
     if(!std::any_of(fields.begin(),fields.end(),[&](const auto &f){return f.key==key;})){
      description->setText("Required light intensity controls unavailable.");return;
     }
     const int existing=hs_mod_find(&current,keys[i]);
     if(existing>=0){
      const auto&r=current.routes[existing];
      if(r.driver!=drivers[i]||std::abs(r.depth-depths[i])>1e-6){
       description->setText("Existing light route preserved. Clear it in Modulation matrix before applying this recipe.");return;
      }
      continue;
     }
     hs_mod_route route{};snprintf(route.param,sizeof route.param,"%s",keys[i]);
     route.driver=drivers[i];route.depth=depths[i];route.hz=.5;route.age=5000;
     if(!hs_mod_upsert(&proposed,&route)){description->setText("Not enough free modulation routes. No changes made.");return;}
     added=true;
    }
    if(!added){description->setText("These rhythm routes are already bound.");return;}
    hs_mod_write(cfg,path.toUtf8().constData(),&proposed);obs_source_update(src,cfg);changed=true;
   });
   if(changed)QTimer::singleShot(0,this,[this,token]{if(token==identity)refresh(true);});
  });
  form->addWidget(source);form->addWidget(description);form->addWidget(bind);
  l->addWidget(g);
 }
 void addModulation(QVBoxLayout*l,obs_data_t*s){
  if(fields.isEmpty())return;
  auto*g=new QGroupBox("Modulation matrix",this);auto*f=new QFormLayout(g);
  f->setContentsMargins(5,7,5,5);f->setRowWrapPolicy(QFormLayout::WrapLongRows);
  auto*param=new QComboBox(g);param->setObjectName("hsModParameter");param->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);param->setMinimumContentsLength(7);
  const hs_mod_matrix matrix=hs_mod_read(s);
  for(const auto&field:fields){QString label=field.key.mid(6);label.replace('_',' ');param->addItem(label,field.key);}
  auto*driver=new QComboBox(g);driver->setObjectName("hsModDriver");
  driver->addItems({"Off","Oscillator","Audio · level","Audio · bass","Audio · kick","Audio · beat","Sight · motion","Sight · pinch","Data Source · value","Gesture · X","Gesture · Y","Music · beat","Music · accent","Music · vocal phrase","Music · lyric emphasis","Music · chorus power","Music · breakdown relief","Music · transition fill","Music · silence tension","Custom formula"});
  auto*depth=new QDoubleSpinBox(g);depth->setObjectName("hsModDepth");depth->setRange(0,100);depth->setSuffix("%");depth->setValue(25);
  auto*hz=new QDoubleSpinBox(g);hz->setRange(.01,10);hz->setDecimals(2);hz->setSingleStep(.1);hz->setSuffix(" Hz");hz->setValue(.5);
  auto*formula=new QLineEdit(g);formula->setObjectName("hsModFormula");formula->setMaxLength(256);
  formula->setText("sin(2*pi*p)");
  formula->setToolTip("p = cycle phase (0–1); pi is available. Try sin(2*pi*p)^3. 256 samples, clamped to ±1. Invalid input cannot be bound.");
  auto*provider=new QComboBox(g);provider->setObjectName("hsModDataSource");
  provider->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  provider->setMinimumContentsLength(7);
  provider->addItem("Select Data Source…","");
  obs_enum_sources([](void*data,obs_source_t*source){
   auto*list=static_cast<QComboBox*>(data);
   if(!obs_source_removed(source)&&!strcmp(obs_source_get_id(source),"url_source"))
    list->addItem(QString::fromUtf8(obs_source_get_name(source)),QString::fromUtf8(obs_source_get_uuid(source)));
   return true;
  },provider);
  auto*gesture=new QComboBox(g);gesture->setObjectName("hsModGestureSource");
  gesture->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);gesture->setMinimumContentsLength(7);
  gesture->addItem("Select JKPS Overlay…","");
  obs_enum_sources([](void*data,obs_source_t*source){
   if(!obs_source_removed(source)&&!strcmp(obs_source_get_id(source),"jkps.key-overlay"))
    static_cast<QComboBox*>(data)->addItem(QString::fromUtf8(obs_source_get_name(source)),QString::fromUtf8(obs_source_get_uuid(source)));
   return true;
  },gesture);
  auto*age=new QSpinBox(g);age->setObjectName("hsModDataAge");age->setRange(100,60000);
  age->setSuffix(" ms");age->setSingleStep(100);age->setValue(5000);
  const auto path=string(s,"shader_file"),token=identity;
  auto*apply=new QPushButton("Bind",g);apply->setObjectName("hsModBind");
  auto*clear=new QPushButton("Clear route",g);clear->setObjectName("hsModClear");
  auto*row=new QWidget(g);auto*buttons=new QHBoxLayout(row);buttons->setContentsMargins(0,0,0,0);buttons->addWidget(apply);buttons->addWidget(clear);
  auto*description=new QLabel(g);description->setWordWrap(true);description->setTextFormat(Qt::PlainText);
  auto*summary=new QLabel(g);summary->setObjectName("hsModMatrixSummary");summary->setWordWrap(true);summary->setTextFormat(Qt::PlainText);
  QStringList routes;
  for(size_t i=0;i<matrix.count;++i){
   const auto&r=matrix.routes[i];QString key=QString::fromUtf8(r.param);
   int index=param->findData(key);QString label=key.mid(6);label.replace('_',' ');
   if(index>=0)param->setItemText(index,label+" · "+driver->itemText(r.driver));
   else param->addItem(label+" · unavailable (clear route)",key);
   routes<<label+" → "+driver->itemText(r.driver);
  }
  summary->setText(QString("%1 / %2 routes").arg(matrix.count).arg(HS_MOD_MAX_ROUTES)+(routes.isEmpty()?"":"\n"+routes.join("\n")));
  f->addRow(summary);f->addRow("Parameter",param);f->addRow("Driver",driver);f->addRow("Depth",depth);f->addRow("Frequency",hz);f->addRow("Formula",formula);f->addRow("Data Source",provider);f->addRow("Gesture source",gesture);f->addRow("Max age",age);f->addRow(row);f->addRow(description);
  auto selectedIndex=[=](){return hs_mod_find(&matrix,param->currentData().toString().toUtf8().constData());};
  auto visibility=[=](int i){
   auto show=[&](QWidget*w,bool visible){w->setVisible(visible);if(auto*label=f->labelForField(w))label->setVisible(visible);};
   show(hz,i==1||i==HS_MOD_FORMULA);show(formula,i==HS_MOD_FORMULA);show(depth,i>0&&(i<8||i>=HS_MOD_INTENT_FIRST));show(provider,i==8);show(gesture,i>=9&&i<=10);show(age,i==8);
   const bool bound=selectedIndex()>=0,full=matrix.count>=HS_MOD_MAX_ROUTES;
   apply->setText(bound?"Update route":"Bind route");clear->setEnabled(bound);
   const bool available=std::any_of(fields.begin(),fields.end(),[&](const HSPerformanceField&field){return field.key==param->currentData().toString();});
   apply->setEnabled(available&&param->currentIndex()>=0&&(bound||!full)&&i>0&&(i<8||i>=HS_MOD_INTENT_FIRST||(i==8?!provider->currentData().toString().isEmpty():!gesture->currentData().toString().isEmpty())));
   if(i==HS_MOD_FORMULA){
    float points[HS_FORMULA_POINTS];
    const auto bytes=formula->text().toUtf8();
    const bool valid=bytes.size()<=HS_FORMULA_LENGTH&&size_t(bytes.size())==strlen(bytes.constData())&&hs_formula_compile(bytes.constData(),points);
    apply->setEnabled(apply->isEnabled()&&valid);
    description->setText(valid?"Valid periodic curve · pending worker compilation uses saved slider.":"Invalid formula · correct it before binding.");
    return;
   }
   description->setText(!available?"This parameter is no longer available; clear its saved route.":!bound&&full?"Matrix full. Clear an existing route before adding another.":i==8?"Shared URL Source value; missing or stale data uses the saved slider.":i>=HS_MOD_INTENT_FIRST?"Authored Timeline cue adds depth to the saved value; missing or paused cues retain the base.":i>=9?"Maps shared JKPS playback across the parameter range. Missing data uses the saved slider.":"One driver per bounded parameter. Other routes and base sliders stay unchanged.");
  };
  auto loadRoute=[=](int){
   QSignalBlocker db(driver),pb(provider),gb(gesture),fb(formula);
   const int idx=selectedIndex();
   driver->setCurrentIndex(idx>=0?matrix.routes[idx].driver:0);
   depth->setValue(idx>=0?matrix.routes[idx].depth*100:25);
   hz->setValue(idx>=0?matrix.routes[idx].hz:.5);
   formula->setText(idx>=0&&matrix.routes[idx].driver==HS_MOD_FORMULA?QString::fromUtf8(matrix.routes[idx].formula):QString("sin(2*pi*p)"));
   age->setValue(idx>=0?matrix.routes[idx].age:5000);
   provider->setCurrentIndex(0);gesture->setCurrentIndex(0);
   if(idx>=0&&matrix.routes[idx].driver>=8&&matrix.routes[idx].driver<=10){
    auto*list=matrix.routes[idx].driver==8?provider:gesture;
    const QString id=QString::fromUtf8(matrix.routes[idx].uuid);
    int found=list->findData(id);
    if(found<0&&!id.isEmpty()){list->addItem("Saved source (unavailable)",id);found=list->count()-1;}
    list->setCurrentIndex(std::max(0,found));
   }
   visibility(driver->currentIndex());
  };
  int initial=param->findData(modulationSelection);
  if(initial<0&&matrix.count)initial=param->findData(QString::fromUtf8(matrix.routes[0].param));
  param->setCurrentIndex(std::max(0,initial));loadRoute(param->currentIndex());
  connect(param,qOverload<int>(&QComboBox::currentIndexChanged),g,[=](int i){modulationSelection=param->currentData().toString();loadRoute(i);});
  connect(driver,qOverload<int>(&QComboBox::currentIndexChanged),g,visibility);
  connect(formula,&QLineEdit::textChanged,g,[=]{visibility(driver->currentIndex());});
  connect(provider,qOverload<int>(&QComboBox::currentIndexChanged),g,[=](int){visibility(driver->currentIndex());});
  connect(gesture,qOverload<int>(&QComboBox::currentIndexChanged),g,[=](int){visibility(driver->currentIndex());});
  connect(apply,&QPushButton::clicked,this,[=]{
   if(token!=identity||param->currentIndex()<0||driver->currentIndex()<1||
      (driver->currentIndex()==8&&provider->currentData().toString().isEmpty())||(driver->currentIndex()>=9&&driver->currentIndex()<=10&&gesture->currentData().toString().isEmpty()))return;
   modulationSelection=param->currentData().toString();
   withTarget([&](obs_source_t*src,obs_data_t*cfg){
    hs_mod_matrix current=hs_mod_read(cfg);hs_mod_route r{};
    auto key=modulationSelection.toUtf8(),id=driver->currentIndex()>=8&&driver->currentIndex()<=10?(driver->currentIndex()>=9?gesture:provider)->currentData().toString().toUtf8():QByteArray{};
    if(key.size()>=int(sizeof r.param)||id.size()>=int(sizeof r.uuid))return;
    snprintf(r.param,sizeof r.param,"%s",key.constData());snprintf(r.uuid,sizeof r.uuid,"%s",id.constData());
    r.driver=driver->currentIndex();r.depth=depth->value()/100.;r.hz=hz->value();r.age=r.driver>=9?250:age->value();
    if(r.driver==HS_MOD_FORMULA){
     const auto bytes=formula->text().toUtf8();float points[HS_FORMULA_POINTS];
     if(bytes.size()>HS_FORMULA_LENGTH||size_t(bytes.size())!=strlen(bytes.constData())||!hs_formula_compile(bytes.constData(),points))return;
     memcpy(r.formula,bytes.constData(),bytes.size()+1);
    }
    if(!hs_mod_upsert(&current,&r))return;
    hs_mod_write(cfg,path.toUtf8().constData(),&current);
    obs_source_update(src,cfg);
   });QTimer::singleShot(0,this,[this]{refresh(true);});
  });
  connect(clear,&QPushButton::clicked,this,[=]{
   if(token!=identity)return;
   modulationSelection=param->currentData().toString();
   withTarget([&](obs_source_t*src,obs_data_t*cfg){
    hs_mod_matrix current=hs_mod_read(cfg);
    if(!hs_mod_remove(&current,modulationSelection.toUtf8().constData()))return;
    hs_mod_write(cfg,path.toUtf8().constData(),&current);
    obs_source_update(src,cfg);
   });QTimer::singleShot(0,this,[this]{refresh(true);});
  });
  l->addWidget(g);
 }
 void addGroup(QVBoxLayout*l,obs_property_t*v,obs_data_t*s){
  if(!obs_property_visible(v))return;
  auto*g=new QGroupBox(QString::fromUtf8(obs_property_description(v)));auto*form=new QFormLayout(g);
  form->setContentsMargins(5,7,5,5);form->setRowWrapPolicy(QFormLayout::WrapLongRows);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  auto*children=obs_property_group_content(v);
  for(auto*p=obs_properties_first(children);p;obs_property_next(&p)){
   if(!obs_property_visible(p))continue;
   if(obs_property_get_type(p)==OBS_PROPERTY_GROUP){addGroup(l,p,s);continue;}
   addField(form,p,s);
  }
  if(form->rowCount())l->addWidget(g);else delete g;
 }
 void addField(QFormLayout*l,obs_property_t*p,obs_data_t*s){
  const QString key=QString::fromUtf8(obs_property_name(p)),label=QString::fromUtf8(obs_property_description(p)),token=identity;
  const QByteArray k=key.toUtf8();auto type=obs_property_get_type(p);QWidget*w=nullptr;
  if(type==OBS_PROPERTY_BOOL){auto*c=new QCheckBox;c->setChecked(obs_data_get_bool(s,k.constData()));connect(c,&QCheckBox::toggled,this,[=](bool v){write(key,v,token);});w=c;}
  else if(type==OBS_PROPERTY_FLOAT||type==OBS_PROPERTY_INT){
   auto*row=new QWidget;auto*r=new QHBoxLayout(row);r->setContentsMargins(0,0,0,0);r->setSpacing(3);
   auto*spin=new QDoubleSpinBox;spin->setObjectName("hsLiveEditor_"+key);bool integer=type==OBS_PROPERTY_INT;
   double lo=integer?obs_property_int_min(p):obs_property_float_min(p),hi=integer?obs_property_int_max(p):obs_property_float_max(p);
   double step=integer?obs_property_int_step(p):obs_property_float_step(p);
   spin->setDecimals(integer?0:4);spin->setRange(lo,hi);spin->setSingleStep(step>0?step:1);spin->setKeyboardTracking(false);
   spin->setValue(integer?obs_data_get_int(s,k.constData()):obs_data_get_double(s,k.constData()));
   connect(spin,&QDoubleSpinBox::editingFinished,this,[=]{write(key,integer?QVariant::fromValue((qlonglong)spin->value()):QVariant(spin->value()),token);});
   auto it=std::find_if(fields.begin(),fields.end(),[&](const auto&f){return f.key==key;});
   if(it!=fields.end()){
    auto*slider=new QSlider(Qt::Horizontal);slider->setObjectName("hsLiveSlider_"+key);slider->setRange(0,1000);slider->setValue(qRound((spin->value()-lo)/(hi-lo)*1000));r->addWidget(slider,1);
    connect(slider,&QSlider::valueChanged,spin,[=](int v){QSignalBlocker b(spin);spin->setValue(lo+(hi-lo)*v/1000.);});
    connect(slider,&QSlider::sliderReleased,this,[=]{write(key,spin->value(),token);});
    auto*lock=new QCheckBox("Lock");lock->setObjectName("hsLiveLock_"+key);lock->setAccessibleName("Lock "+label+" from variations");lock->setToolTip("Lock this slider so Vary does not change it");lock->setChecked(locks.contains(key));
    connect(lock,&QCheckBox::toggled,this,[=](bool checked){if(token!=identity)return;if(checked)locks.insert(key);else locks.remove(key);syncLooks();});
    r->addWidget(lock);
   }
   r->addWidget(spin);w=row;
  }else if(type==OBS_PROPERTY_LIST){
   auto*c=new QComboBox;c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);c->setMinimumContentsLength(7);
   auto fmt=obs_property_list_format(p);QVariant current;
   if(fmt==OBS_COMBO_FORMAT_INT)current=QVariant::fromValue((qlonglong)obs_data_get_int(s,k.constData()));
   else if(fmt==OBS_COMBO_FORMAT_STRING)current=string(s,k.constData());
   else return delete c;
   for(size_t i=0;i<obs_property_list_item_count(p);i++){
    QVariant val=fmt==OBS_COMBO_FORMAT_INT?QVariant::fromValue((qlonglong)obs_property_list_item_int(p,i)):QVariant(QString::fromUtf8(obs_property_list_item_string(p,i)));
    c->addItem(QString::fromUtf8(obs_property_list_item_name(p,i)),val);
    if(obs_property_list_item_disabled(p,i))if(auto*m=qobject_cast<QStandardItemModel*>(c->model()))m->item(int(i))->setEnabled(false);
   }
   c->setCurrentIndex(c->findData(current));connect(c,qOverload<int>(&QComboBox::activated),this,[=](int i){if(i>=0)write(key,c->itemData(i),token);});w=c;
  }else if(type==OBS_PROPERTY_TEXT&&obs_property_text_type(p)!=OBS_TEXT_INFO){
   auto*e=new QLineEdit(string(s,k.constData()));connect(e,&QLineEdit::editingFinished,this,[=]{write(key,e->text(),token);});w=e;
  }else if(type==OBS_PROPERTY_PATH){
   auto*b=new QPushButton(QFileInfo(string(s,k.constData())).fileName());if(b->text().isEmpty())b->setText("Choose file");
   auto filter=QString::fromUtf8(obs_property_path_filter(p));connect(b,&QPushButton::clicked,this,[=]{auto path=QFileDialog::getOpenFileName(this,label,QString(),filter);if(!path.isEmpty())write(key,path,token);});w=b;
  }else if(type==OBS_PROPERTY_COLOR||type==OBS_PROPERTY_COLOR_ALPHA){
   auto*b=new QPushButton("Choose color");
   bool has=obs_data_has_user_value(s,k.constData())||obs_data_has_default_value(s,k.constData());
   auto val=uint32_t(obs_data_get_int(s,k.constData()));
   QColor color(val&255,(val>>8)&255,(val>>16)&255,(val>>24)&255);
   if(has)b->setText(color.name());else b->setText("Shader default");
   connect(b,&QPushButton::clicked,this,[=]{auto selected=QColorDialog::getColor(has?color:QColor(Qt::white),this,label,QColorDialog::ShowAlphaChannel);if(selected.isValid()){
    quint32 rgba=quint32(selected.red())|(quint32(selected.green())<<8)|(quint32(selected.blue())<<16)|(quint32(selected.alpha())<<24);
    write(key,QVariant::fromValue((qlonglong)rgba),token);}});w=b;
   if(string(s,"shader_file")=="shaders/root/filter.sight_relight.effect"&&
      (key=="param_key_color"||key=="param_fill_color"||key=="param_rim_color")){
    auto*row=new QWidget;auto*layout=new QHBoxLayout(row);layout->setContentsMargins(0,0,0,0);
    auto*pick=new QPushButton("Use picked color");pick->setObjectName("hsPicked_"+key);
    pick->setToolTip("Apply the last program color sampled using Aftermarket's preview eyedropper.");
    layout->addWidget(b,1);layout->addWidget(pick);
    connect(pick,&QPushButton::clicked,this,[this,key,token,pick]{
     if(token!=identity)return;
     auto*m=obs_get_module("aftermarket");
     auto read=m?reinterpret_cast<synapse_program_color_reader_v1>(os_dlsym(obs_get_module_lib(m),SYNAPSE_PROGRAM_COLOR_V1)):nullptr;
     const int32_t rgb=read?read():-1;
     if(rgb<0||rgb>0xffffff){
      pick->setText(read?"Pick a color first":"Aftermarket unavailable");
      return;
     }
     pick->setText("Use picked color");
     write(key,QVariant::fromValue(qlonglong(synapse_program_color_rgba_v1(rgb))),token);
    });
    w=row;
   }
  }
  if(w){w->setObjectName("hsLive_"+key);w->setEnabled(obs_property_enabled(p));
   bindings.insert(key,{w,int(type),type==OBS_PROPERTY_LIST?int(obs_property_list_format(p)):0});
   l->addRow(label,w);}
 }
};
