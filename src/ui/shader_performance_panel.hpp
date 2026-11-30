#pragma once
#include "shader_named_looks.hpp"
#include "shader/morph-clock.h"
#include "shader_modulation_model.hpp"
#include "shader/live-controls.h"
#include "shader_live_slider.hpp"
#include "reaction_preview.hpp"
#include "hypbr_browser.hpp"
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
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
#include <QDataStream>
#include <QIODevice>
#include <vector>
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
  telemetryLabel=new QLabel(this);telemetryLabel->setObjectName("hsRenderTelemetry");telemetryLabel->setWordWrap(true);telemetryLabel->setTextFormat(Qt::PlainText);
  telemetryLabel->setToolTip("Sampled inclusive render callback CPU time and GPU timestamp span (includes nested rendering). Graph reservation is logical texture payload, not actual device VRAM. GPU unavailable on unsupported backends or without recent samples.");l->addWidget(telemetryLabel);
  meter=new QProgressBar(this);meter->setRange(0,1000);meter->setTextVisible(false);meter->setFixedHeight(6);meter->hide();l->addWidget(meter);
  reactionBox=new QGroupBox("Reaction calibration",this);
  reactionBox->setObjectName("hsReactionPreview");
  auto*reactionLayout=new QVBoxLayout(reactionBox);reactionLayout->setContentsMargins(6,7,6,5);reactionLayout->setSpacing(3);
  reactionText=new QLabel(reactionBox);reactionText->setObjectName("hsReactionSignal");reactionText->setWordWrap(true);
  reactionMeter=new HSReactionMeter(reactionBox);reactionMeter->setObjectName("hsReactionMeter");
  reactionEdges=new QLabel(reactionBox);reactionEdges->setObjectName("hsReactionThresholds");reactionEdges->setWordWrap(true);
  reactionLayout->addWidget(reactionText);reactionLayout->addWidget(reactionMeter);reactionLayout->addWidget(reactionEdges);
  auto*gateLayout=new QHBoxLayout;
  const char*gateNames[]={"Active","Strong","Accent"};
  for(unsigned i=0;i<3;i++){
   auto*column=new QVBoxLayout;column->setSpacing(1);
   auto*label=new QLabel(gateNames[i],reactionBox);column->addWidget(label);
   reactionGates[i]=new QProgressBar(reactionBox);reactionGates[i]->setObjectName(QString("hsReactionGate%1").arg(i));
   reactionGates[i]->setRange(0,100);reactionGates[i]->setFormat("%p%");reactionGates[i]->setMinimumHeight(17);
   column->addWidget(reactionGates[i]);gateLayout->addLayout(column,1);
  }
  reactionLayout->addLayout(gateLayout);l->addWidget(reactionBox);reactionBox->hide();
  auto*transport=new QHBoxLayout;
  enabled=new QPushButton("Bypass",this);enabled->setCheckable(true);enabled->setObjectName("hsPerformanceBypass");
  freeze=new QPushButton("Freeze time",this);freeze->setCheckable(true);freeze->setObjectName("hsPerformanceFreeze");
  refreshButton=new QPushButton("Refresh",this);
  transport->addWidget(enabled);transport->addWidget(freeze);transport->addWidget(refreshButton);l->addLayout(transport);
  compareRow=new QWidget(this);auto*cr=new QHBoxLayout(compareRow);cr->setContentsMargins(0,0,0,0);
  compareMode=new QComboBox(compareRow);compareMode->setObjectName("hsCompareMode");
  compareMode->addItems({"Compare off","Left / right","Top / bottom"});
  comparePosition=new QSlider(Qt::Horizontal,compareRow);comparePosition->setObjectName("hsComparePosition");
  comparePosition->setRange(0,1000);comparePosition->setValue(500);comparePosition->setEnabled(false);
  comparePosition->setToolTip("Before region: 0 = all processed, 100% = all original");
  cr->addWidget(compareMode);cr->addWidget(comparePosition,1);l->addWidget(compareRow);compareRow->hide();
  compareWarning=new QLabel("Comparison changes live filter output, including program. Closes automatically when the dock is hidden.",this);
  compareWarning->setWordWrap(true);compareWarning->hide();l->addWidget(compareWarning);
  connect(compareMode,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int mode){
   if(!mode){cancelCompare();return;}
   compareUuid=targetUuid();compareIdentity=identity;
   comparePosition->setEnabled(true);compareWarning->show();renewCompare();
  });
  connect(comparePosition,&QSlider::valueChanged,this,[this](int){if(!compareUuid.isEmpty())renewCompare();});
  connect(enabled,&QPushButton::clicked,this,[this](bool bypass){if(bypass){cancelCompare();cancelTimed(false);}withTarget([&](obs_source_t*src,obs_data_t*){obs_source_set_enabled(src,!bypass);});refresh(true);});
  connect(freeze,&QPushButton::clicked,this,[this](bool paused){withTarget([&](obs_source_t*src,obs_data_t*s){
    if(paused){resumeSpeed=obs_data_get_double(s,"speed");obs_data_set_double(s,"speed",0);}
    else obs_data_set_double(s,"speed",resumeSpeed>0?resumeSpeed:1.0);
    obs_source_update(src,s);
  });refresh(true);});
  connect(refreshButton,&QPushButton::clicked,this,[this]{refresh(true);});
  tempoBox=new QGroupBox("Tempo",this);auto*tempoLayout=new QVBoxLayout(tempoBox);tempoLayout->setContentsMargins(5,7,5,5);tempoLayout->setSpacing(4);
  auto*tempoRow=new QHBoxLayout;
  tempoMode=new QComboBox(tempoBox);tempoMode->setObjectName("hsTempoMode");tempoMode->addItems({"Auto","Locked"});
  tempoBpm=new QDoubleSpinBox(tempoBox);tempoBpm->setObjectName("hsTempoBpm");tempoBpm->setRange(30,240);tempoBpm->setDecimals(2);tempoBpm->setSingleStep(1);tempoBpm->setValue(120);tempoBpm->setSuffix(" BPM");tempoBpm->setKeyboardTracking(false);
  tempoRate=new QComboBox(tempoBox);tempoRate->setObjectName("hsTempoRate");tempoRate->addItems({"½×","1×","2×"});tempoRate->setCurrentIndex(1);
  tempoRow->addWidget(tempoMode);tempoRow->addWidget(tempoBpm,1);tempoRow->addWidget(tempoRate);tempoLayout->addLayout(tempoRow);
  auto*phaseRow=new QHBoxLayout;
  tempoTap=new QPushButton("Tap",tempoBox);tempoTap->setObjectName("hsTempoTap");
  auto*phaseBack=new QPushButton("− phase",tempoBox);phaseBack->setObjectName("hsTempoPhaseBack");
  auto*phaseForward=new QPushButton("+ phase",tempoBox);phaseForward->setObjectName("hsTempoPhaseForward");
  auto*phaseReset=new QPushButton("Reset",tempoBox);phaseReset->setObjectName("hsTempoPhaseReset");
  phaseBack->setToolTip("Delay the grid by 1/16 of an effective beat");phaseForward->setToolTip("Advance the grid by 1/16 of an effective beat");phaseReset->setToolTip("Reset phase offset to zero");
  phaseRow->addWidget(tempoTap);phaseRow->addWidget(phaseBack);phaseRow->addWidget(phaseForward);phaseRow->addWidget(phaseReset);tempoLayout->addLayout(phaseRow);
  tempoStatus=new QLabel(tempoBox);tempoStatus->setWordWrap(true);tempoStatus->setObjectName("hsTempoStatus");tempoLayout->addWidget(tempoStatus);l->addWidget(tempoBox);
  tempoBox->setEnabled(false);
  connect(tempoMode,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int mode){
   withTarget([&](obs_source_t*src,obs_data_t*s){
    double bpm=tempoBpm->value();
    if(mode==1&&obs_data_get_int(s,"perf_tempo_mode")!=1){
     calldata_t cd;calldata_init(&cd);
     if(proc_handler_call(obs_source_get_proc_handler(src),"hypershader_tempo_status",&cd)&&calldata_bool(&cd,"valid")&&calldata_float(&cd,"confidence")>=.66){
      const double rate=tempoRate->currentIndex()==0?.5:tempoRate->currentIndex()==2?2.:1.;
      bpm=std::clamp(calldata_float(&cd,"bpm")/rate,30.,240.);
     }
     calldata_free(&cd);
    }
    obs_data_set_int(s,"perf_tempo_mode",mode);obs_data_set_double(s,"perf_tempo_bpm",bpm);obs_source_update(src,s);
   });refresh(true);
  });
  connect(tempoBpm,&QDoubleSpinBox::editingFinished,this,[this]{editTempo("perf_tempo_bpm",tempoBpm->value(),true);});
  connect(tempoRate,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int rate){editTempo("perf_tempo_rate",rate,false);});
  connect(phaseBack,&QPushButton::clicked,this,[this]{nudgeTempo(-1);});
  connect(phaseForward,&QPushButton::clicked,this,[this]{nudgeTempo(1);});
  connect(phaseReset,&QPushButton::clicked,this,[this]{editTempo("perf_tempo_nudge",0,false);});
  connect(tempoTap,&QPushButton::clicked,this,[this]{
   bool tapped=false;
   withTarget([&](obs_source_t*src,obs_data_t*){
    calldata_t cd;calldata_init(&cd);
    tapped=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_tempo_tap",&cd)&&calldata_bool(&cd,"ready");calldata_free(&cd);
   });tempoTap->setText(tapped?"Tap":"Tap again");refresh(true);
  });
  looks=new QGroupBox("Variations · bounded shader controls",this);auto*vl=new QVBoxLayout(looks);vl->setContentsMargins(5,7,5,5);vl->setSpacing(4);
  auto*vr=new QHBoxLayout;auto*random=new QPushButton("Vary",looks);random->setObjectName("hsPerformanceVary");
  strength=new QSlider(Qt::Horizontal,looks);strength->setRange(0,100);strength->setValue(25);strength->setToolTip("Variation amount (% of declared range)");
  auto*strengthLabel=new QLabel("25%",looks);connect(strength,&QSlider::valueChanged,this,[strengthLabel](int v){strengthLabel->setText(QString::number(v)+"%");});
  undoButton=new QPushButton("Undo",looks);undoButton->setObjectName("hsPerformanceUndo");
  vr->addWidget(random);vr->addWidget(strength,1);vr->addWidget(strengthLabel);vr->addWidget(undoButton);vl->addLayout(vr);
  connect(random,&QPushButton::clicked,this,[this]{cancelTimed(false);withTarget([&](obs_source_t*src,obs_data_t*s){currentMorph(src,true);auto a=hsCaptureLook(fields,s);undo=a;hsWriteLook(fields,s,hsVaryLook(fields,a,locks,strength->value()/100.,QRandomGenerator::global()->generate()));obs_source_update(src,s);});refresh(true);});
  connect(undoButton,&QPushButton::clicked,this,[this]{withTarget([&](obs_source_t*src,obs_data_t*s){currentMorph(src,true);auto previous=hsCaptureLook(fields,s);hsWriteLook(fields,s,undo);undo=previous;obs_source_update(src,s);});refresh(true);});
  auto*ab=new QHBoxLayout;auto*a=new QPushButton("Set A",looks);auto*b=new QPushButton("Set B",looks);
  a->setObjectName("hsPerformanceCaptureA");b->setObjectName("hsPerformanceCaptureB");
  morph=new QSlider(Qt::Horizontal,looks);morph->setRange(0,100);morph->setObjectName("hsPerformanceMorph");morph->setEnabled(false);
  ab->addWidget(a);ab->addWidget(morph,1);ab->addWidget(b);vl->addLayout(ab);
  connect(a,&QPushButton::clicked,this,[this]{cancelTimed(false);withTarget([&](obs_source_t*,obs_data_t*s){lookA=hsCaptureLook(fields,s);});syncLooks();});
  connect(b,&QPushButton::clicked,this,[this]{cancelTimed(false);withTarget([&](obs_source_t*,obs_data_t*s){lookB=hsCaptureLook(fields,s);});syncLooks();});
  connect(morph,&QSlider::valueChanged,this,[this](int value){if(!morph->isSliderDown())applyMorph(value);});
  connect(morph,&QSlider::sliderReleased,this,[this]{applyMorph(morph->value());});
  auto*timingRow=new QHBoxLayout;
  duration=new QDoubleSpinBox(looks);duration->setRange(.1,60);duration->setDecimals(1);
  duration->setSingleStep(.5);duration->setValue(2);duration->setSuffix(" s");
  duration->setObjectName("hsTimedMorphDuration");
  nextBeat=new QCheckBox("Next beat",looks);nextBeat->setObjectName("hsTimedMorphBeat");
  nextBeat->setToolTip("Wait for the active tempo grid, or a fresh confident audio beat in unmodified Auto; cancel after 8 seconds.");
  timingRow->addWidget(new QLabel("Duration",looks));timingRow->addWidget(duration,1);timingRow->addWidget(nextBeat);vl->addLayout(timingRow);
  auto*playRow=new QHBoxLayout;
  playAB=new QPushButton("A → B",looks);playBA=new QPushButton("B → A",looks);stopMorph=new QPushButton("Stop",looks);
  playAB->setObjectName("hsTimedMorphAB");playBA->setObjectName("hsTimedMorphBA");stopMorph->setObjectName("hsTimedMorphStop");
  playRow->addWidget(playAB);playRow->addWidget(playBA);playRow->addWidget(stopMorph);vl->addLayout(playRow);
  timedStatus=new QLabel(looks);timedStatus->setObjectName("hsTimedMorphStatus");timedStatus->setWordWrap(true);vl->addWidget(timedStatus);timedStatus->hide();
  timedTimer=new QTimer(this);timedTimer->setInterval(50);
  connect(timedTimer,&QTimer::timeout,this,[this]{pollTimed();});
  connect(playAB,&QPushButton::clicked,this,[this]{startTimed(false);});
  connect(playBA,&QPushButton::clicked,this,[this]{startTimed(true);});
  connect(stopMorph,&QPushButton::clicked,this,[this]{withTarget([&](obs_source_t*src,obs_data_t*){currentMorph(src,true);});cancelTimed();refresh(true);});
  auto*namedRow=new QHBoxLayout;
  namedName=new QLineEdit(looks);namedName->setPlaceholderText("Name this look");namedName->setMaxLength(80);
  namedName->setObjectName("hsNamedLookName");
  namedSave=new QPushButton("Save",looks);namedSave->setObjectName("hsNamedLookSave");
  namedRow->addWidget(namedName,1);namedRow->addWidget(namedSave);vl->addLayout(namedRow);
  auto*recallRow=new QHBoxLayout;
  namedList=new QComboBox(looks);namedList->setObjectName("hsNamedLookList");
  namedList->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  namedList->setMinimumContentsLength(8);
  namedRecall=new QPushButton("Recall",looks);namedRecall->setObjectName("hsNamedLookRecall");
  namedDelete=new QPushButton("Delete",looks);namedDelete->setObjectName("hsNamedLookDelete");
  recallRow->addWidget(namedList,1);recallRow->addWidget(namedRecall);recallRow->addWidget(namedDelete);vl->addLayout(recallRow);
  auto*hotkeyRow=new QHBoxLayout;
  hotkeySlot=new QComboBox(looks);hotkeySlot->setObjectName("hsLookHotkeySlot");
  for(int i=1;i<=4;i++)hotkeySlot->addItem(QString("Key slot %1").arg(i),i);
  hotkeyBind=new QPushButton("Assign Look",looks);hotkeyBind->setObjectName("hsLookHotkeyBind");
  hotkeyClear=new QPushButton("Clear",looks);hotkeyClear->setObjectName("hsLookHotkeyClear");
  hotkeyUndo=new QPushButton("Undo key Look",looks);hotkeyUndo->setObjectName("hsLookHotkeyUndo");hotkeyUndo->setEnabled(false);
  hotkeyUndo->setToolTip("Undo the last completed hotkey Look if its controls are still unchanged.");
  hotkeyRow->addWidget(hotkeySlot);hotkeyRow->addWidget(hotkeyBind);hotkeyRow->addWidget(hotkeyClear);vl->addLayout(hotkeyRow);vl->addWidget(hotkeyUndo);
  hotkeyStatus=new QLabel(looks);hotkeyStatus->setObjectName("hsLookHotkeyStatus");hotkeyStatus->setWordWrap(true);hotkeyStatus->setTextFormat(Qt::PlainText);vl->addWidget(hotkeyStatus);
  hotkeyBind->setToolTip("Assign the selected named Look and current Duration / Next beat to this slot. Bind Recall and Morph in OBS Settings → Hotkeys.");
  connect(hotkeySlot,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{withTarget([&](obs_source_t*,obs_data_t*s){syncHotkeySlot(s);});});
  connect(hotkeyBind,&QPushButton::clicked,this,[this]{editHotkeySlot(false);});
  connect(hotkeyUndo,&QPushButton::clicked,this,[this]{withTarget([&](obs_source_t*src,obs_data_t*){hotkeyUndoCall(src,true);});refresh(true);});
  connect(hotkeyClear,&QPushButton::clicked,this,[this]{editHotkeySlot(true);});
  namedStatus=new QLabel(looks);namedStatus->setTextFormat(Qt::PlainText);namedStatus->setWordWrap(true);namedStatus->hide();vl->addWidget(namedStatus);
  connect(namedName,&QLineEdit::textChanged,this,[this]{syncNamedButtons();});
  connect(namedList,&QComboBox::currentIndexChanged,this,[this]{syncNamedButtons();});
  connect(namedSave,&QPushButton::clicked,this,[this]{saveNamed();});
  connect(namedRecall,&QPushButton::clicked,this,[this]{recallNamed();});
  connect(namedDelete,&QPushButton::clicked,this,[this]{deleteNamed();});
  lookStatus=new QLabel("Lock individual sliders to protect them from variations.",looks);lookStatus->setWordWrap(true);vl->addWidget(lookStatus);l->addWidget(looks);
  scroll=new QScrollArea(this);scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);l->addWidget(scroll,1);
  timer=new QTimer(this);timer->setInterval(500);connect(timer,&QTimer::timeout,this,[this]{if(isVisible())refresh(false);});timer->start();
  overlayTimer=new QTimer(this);overlayTimer->setInterval(50);
  connect(overlayTimer,&QTimer::timeout,this,[this]{pollReaction();pollOverlay();});
  setReady(false);
 }
 ~ShaderPerformancePanel() override {cancelCompare();cancelTimed(false);}
 void refresh(bool force=false){
  if(!isVisible()&&!force)return;
  auto src=resolve();
  if(!src){reactionUuid.clear();reactionBox->hide();tempoBox->setEnabled(false);tempoStatus->clear();tempoTap->setText("Tap");cancelCompare();compareRow->hide();if(force||!identity.isEmpty()){identity.clear();clearLooks();replaceForm(nullptr,nullptr);formReady=false;setReady(false);status->setText("Select a hypershader instance above.");}enabled->setEnabled(false);signalLabel->clear();telemetryLabel->clear();meter->hide();return;}
  auto s=settings(src.get());auto p=privateSettings(src.get());
  const QString path=string(s.get(),"shader_file"),state=string(p.get(),"hypershader_live_state");
  const bool ready=!path.isEmpty()&&state=="ready"&&path==string(p.get(),"hypershader_live_path");
  const QString next=targetUuid()+"\n"+path+"\n"+QString::number(obs_data_get_int(p.get(),"hypershader_live_revision"));
  const QString sig=QString::fromUtf8(obs_data_get_json_with_defaults(s.get()));
  reactionUuid=ready?targetUuid():QString();
  updateReaction(src.get(),ready);
  status->setText(QFileInfo(path).fileName()+" · "+(ready?(obs_source_showing(src.get())?"Showing":"Not showing"):(state=="failed"?"Compile failed":"Waiting for native compilation")));
  {QSignalBlocker eb(enabled),fb(freeze);enabled->setChecked(!obs_source_enabled(src.get()));freeze->setChecked(obs_data_get_double(s.get(),"speed")==0);}
  enabled->setEnabled(ready);
  if(next!=identity)tempoTap->setText("Tap");
  syncTempo(src.get(),s.get(),ready,next!=identity);
  const int current=ready?currentMorph(src.get(),false):HS_MORPH_IDLE;
  externalMorph=current==HS_MORPH_RUNNING||current==HS_MORPH_WAITING||current==HS_MORPH_DONE;
  stopMorph->setEnabled(timedToken||externalMorph);
  hotkeyUndo->setEnabled(ready&&hotkeyUndoCall(src.get(),false));
  const bool canCompare=ready&&obs_source_get_type(src.get())==OBS_SOURCE_TYPE_FILTER&&obs_source_enabled(src.get());
  compareRow->setVisible(canCompare);
  if(!canCompare||next!=compareIdentity||targetUuid()!=compareUuid||!isVisible())cancelCompare();
  else if(!compareUuid.isEmpty())renewCompare();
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
  calldata_init(&cd);
  if(ready&&proc_handler_call(obs_source_get_proc_handler(src.get()),"hypershader_output_limit_status",&cd)){
   const auto state=calldata_int(&cd,"state");
   if(state>0&&state<=5){
    const char*labels[]={"","waiting for render","active","comparison bypass","HDR bypass","resource bypass"};
    signalLabel->setText(signalLabel->text()+QString(" · Output limiter: ")+labels[state]);
   }
  }
  calldata_free(&cd);calldata_init(&cd);
  if(ready&&proc_handler_call(obs_source_get_proc_handler(src.get()),"hypershader_scope_status",&cd)&&calldata_bool(&cd,"triggered")){
   const auto state=calldata_int(&cd,"state");
   signalLabel->setText(signalLabel->text()+QString(" · Scope: ")+(state==3?"locked":state==2?"free-running fallback":"waiting for trigger"));
  }
  calldata_free(&cd);
  calldata_init(&cd);
  if(ready&&proc_handler_call(obs_source_get_proc_handler(src.get()),"hypershader_stereo_status",&cd)&&calldata_bool(&cd,"enabled")){
   signalLabel->setText(signalLabel->text()+QString(" · Stereo: ")+(calldata_bool(&cd,"valid")?
    QString("L %1% R %2% · correlation %3 · width %4%").arg(int(calldata_float(&cd,"left")*100)).arg(int(calldata_float(&cd,"right")*100))
     .arg(calldata_float(&cd,"correlation"),0,'f',2).arg(int(calldata_float(&cd,"width")*100)):"waiting for PCM"));
  }
  calldata_free(&cd);calldata_init(&cd);
  if(ready&&proc_handler_call(obs_source_get_proc_handler(src.get()),"hypershader_render_telemetry",&cd)){
   const QString cpu=calldata_bool(&cd,"cpu_valid")?QString::number(calldata_float(&cd,"cpu_ms"),'f',2)+" ms":"—";
   const QString gpu=calldata_bool(&cd,"gpu_valid")?QString::number(calldata_float(&cd,"gpu_ms"),'f',2)+" ms":"—";
   constexpr double MiB=1048576.;
   const auto reserved=calldata_int(&cd,"graph_reserved_bytes");
   const auto total=calldata_int(&cd,"graph_total_bytes"),budget=calldata_int(&cd,"graph_budget_bytes");
   const int rejection=int(calldata_int(&cd,"graph_rejection"));
   QString line=QString("CPU %1 · GPU %2 · %3% scale\nGraph reserved %4 MiB · pool %5 / %6 MiB")
       .arg(cpu,gpu).arg(calldata_int(&cd,"render_scale")).arg(reserved/MiB,0,'f',2).arg(total/MiB,0,'f',2).arg(budget/MiB,0,'f',0);
   if(rejection)line+=rejection==1?" · instance budget rejected":" · aggregate budget rejected";
   telemetryLabel->setText(line);
  }else telemetryLabel->clear();
  calldata_free(&cd);
  if(next!=identity){identity=next;clearLooks();signature.clear();formShape.clear();force=true;}
  if(!ready){cancelTimed();if(formReady){replaceForm(nullptr,nullptr);formReady=false;}setReady(false);return;}
  if(!force&&formReady&&sig==signature)return;
  // Do not replace a control while its editor has focus or a drag is active.
  auto*focus=QApplication::focusWidget();
  if(!force&&focus&&scroll->isAncestorOf(focus)&&(qobject_cast<QAbstractSpinBox*>(focus)||qobject_cast<QLineEdit*>(focus)))return;
  if(!force)for(auto*slider:scroll->findChildren<QSlider*>())if(slider->isSliderDown())return;
  std::unique_ptr<obs_properties_t,decltype(&obs_properties_destroy)> props(obs_source_properties(src.get()),obs_properties_destroy);
  if(!props){setReady(false);return;}
  fields=hsPerformanceFields(props.get());
  auto shape=shapeOf(props.get(),s.get());
  if(formReady&&shape==formShape){for(const auto&sync:fieldSync)sync(s.get());}
  else {replaceForm(props.get(),s.get());formShape=shape;bindOverlay(src.get(),path,obs_data_get_int(p.get(),"hypershader_live_revision"));}
  signature=sig;formReady=true;syncNamed(s.get(),path);setReady(true);
 }
protected:
 void showEvent(QShowEvent*e) override {QWidget::showEvent(e);overlayTimer->start();}
 void hideEvent(QHideEvent*e) override {cancelCompare();overlayTimer->stop();reactionUuid.clear();reactionBox->hide();clearOverlayValues();QWidget::hideEvent(e);}
private:
 using Source=std::unique_ptr<obs_source_t,decltype(&obs_source_release)>;
 using Data=std::unique_ptr<obs_data_t,decltype(&obs_data_release)>;
 Target targetUuid;
 QPointer<HSHypbrBrowser> hypbrDialog;
 QString identity,signature,modSelected;QByteArray formShape;bool formReady=false;double resumeSpeed=1;
 std::vector<std::function<void(obs_data_t*)>> fieldSync;
 struct OverlayBinding {QPointer<HSLiveSlider> slider;QString key;int slot=-1;};
 QVector<OverlayBinding> overlayBindings;
 QTimer*overlayTimer;
 QGroupBox*reactionBox;QLabel*reactionText,*reactionEdges;HSReactionMeter*reactionMeter;QProgressBar*reactionGates[3];QString reactionUuid;
 quint64 overlayGeneration=0;QString overlayUuid;
 QVector<HSPerformanceField> fields;QSet<QString> locks;HSLook lookA,lookB,undo;
 QLabel*status,*lookStatus,*signalLabel,*telemetryLabel;QProgressBar*meter;QPushButton*enabled,*freeze,*refreshButton,*undoButton;QGroupBox*looks;
 QWidget*compareRow;QComboBox*compareMode;QSlider*comparePosition;QLabel*compareWarning;QString compareUuid,compareIdentity;
 QGroupBox*tempoBox;QComboBox*tempoMode,*tempoRate;QDoubleSpinBox*tempoBpm;QPushButton*tempoTap;QLabel*tempoStatus;
 QSlider*strength,*morph;QScrollArea*scroll;QTimer*timer;
 QDoubleSpinBox*duration;QCheckBox*nextBeat;QPushButton*playAB,*playBA,*stopMorph;QLabel*timedStatus;QTimer*timedTimer;
 bool externalMorph=false;quint64 timedToken=0;QString timedUuid;HSLook timedEnd,timedOriginal;QVector<HSPerformanceField> timedFields;
 QLineEdit*namedName;QComboBox*namedList;QPushButton*namedSave,*namedRecall,*namedDelete;QLabel*namedStatus;
 QComboBox*hotkeySlot;QPushButton*hotkeyBind,*hotkeyClear,*hotkeyUndo;QLabel*hotkeyStatus;
 static QString string(obs_data_t*s,const char*k){return s?QString::fromUtf8(obs_data_get_string(s,k)):QString();}
 Source resolve(){return Source(obs_get_source_by_uuid(targetUuid().toUtf8().constData()),obs_source_release);}
 static Data settings(obs_source_t*s){return Data(obs_source_get_settings(s),obs_data_release);}
 static Data privateSettings(obs_source_t*s){return Data(obs_source_get_private_settings(s),obs_data_release);}
 void editTempo(const char*key,double value,bool floating){
  withTarget([&](obs_source_t*src,obs_data_t*s){
   if(floating)obs_data_set_double(s,key,value);else obs_data_set_int(s,key,static_cast<long long>(value));
   obs_source_update(src,s);
  });refresh(true);
 }
 void nudgeTempo(int delta){
  withTarget([&](obs_source_t*src,obs_data_t*s){
   const auto n=std::clamp(obs_data_get_int(s,"perf_tempo_nudge"),-16LL,16LL);
   obs_data_set_int(s,"perf_tempo_nudge",std::clamp(n+delta,-16LL,16LL));obs_source_update(src,s);
  });refresh(true);
 }
 void syncTempo(obs_source_t*src,obs_data_t*s,bool ready,bool targetChanged){
  tempoBox->setEnabled(ready&&obs_source_enabled(src));
  QSignalBlocker modeBlock(tempoMode),rateBlock(tempoRate),bpmBlock(tempoBpm);
  const int mode=obs_data_get_int(s,"perf_tempo_mode")==1?1:0;
  tempoMode->setCurrentIndex(mode);tempoBpm->setEnabled(mode==1);
  const long long rate=obs_data_get_int(s,"perf_tempo_rate");tempoRate->setCurrentIndex(rate>=0&&rate<=2?int(rate):1);
  if(targetChanged||!tempoBpm->hasFocus()){
   const double bpm=obs_data_get_double(s,"perf_tempo_bpm");tempoBpm->setValue(std::isfinite(bpm)&&bpm>=30&&bpm<=240?bpm:120.);
  }
  calldata_t cd;calldata_init(&cd);
  QString value="Waiting for audio tempo";
  if(ready&&proc_handler_call(obs_source_get_proc_handler(src),"hypershader_tempo_status",&cd)&&calldata_bool(&cd,"valid"))
   value=QString("%1 BPM · %2").arg(calldata_float(&cd,"bpm"),0,'f',1).arg(mode==1?"locked grid":QString("%1% confidence").arg(int(calldata_float(&cd,"confidence")*100)));
  else if(mode==1)value="Locked · waiting for render";
  calldata_free(&cd);
  tempoStatus->setText(value+QString(" · phase %1/16").arg(obs_data_get_int(s,"perf_tempo_nudge")));
 }
 static bool compareCall(obs_source_t*src,int mode,int position){
  if(!src)return false;
  calldata_t cd;calldata_init(&cd);calldata_set_int(&cd,"mode",mode);calldata_set_int(&cd,"position",position);
  bool ok=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_compare_wipe",&cd)&&calldata_bool(&cd,"ok");
  calldata_free(&cd);return ok;
 }
 void cancelCompare(){
  if(!compareUuid.isEmpty()){
   Source src(obs_get_source_by_uuid(compareUuid.toUtf8().constData()),obs_source_release);
   if(src)compareCall(src.get(),0,0);
  }
  compareUuid.clear();compareIdentity.clear();
  QSignalBlocker b(compareMode);compareMode->setCurrentIndex(0);comparePosition->setEnabled(false);compareWarning->hide();
 }
 void renewCompare(){
  if(!isVisible()||compareUuid!=targetUuid()||compareIdentity!=identity){cancelCompare();return;}
  bool ok=false;
  withTarget([&](obs_source_t*src,obs_data_t*){ok=compareCall(src,compareMode->currentIndex(),comparePosition->value());});
  if(!ok)cancelCompare();
 }
 void clearLooks(){externalMorph=false;modSelected.clear();cancelTimed(false);timedStatus->hide();namedName->clear();namedList->clear();namedStatus->hide();fields.clear();locks.clear();lookA.clear();lookB.clear();undo.clear();resumeSpeed=1;QSignalBlocker block(morph);morph->setValue(0);syncLooks();}
 void syncLooks(){const bool endpoints=!lookA.isEmpty()&&!lookB.isEmpty();
  undoButton->setEnabled(!undo.isEmpty()&&!timedToken);morph->setEnabled(endpoints&&!timedToken);
  playAB->setEnabled(endpoints&&!timedToken);playBA->setEnabled(endpoints&&!timedToken);stopMorph->setEnabled(timedToken!=0||externalMorph);lookStatus->setText(QString("A %1  ·  B %2  ·  %3 locked").arg(lookA.isEmpty()?"empty":"saved",lookB.isEmpty()?"empty":"saved").arg(locks.size()));}
 void setReady(bool ready){if(!ready)clearOverlayValues();freeze->setEnabled(ready);looks->setEnabled(ready&&!fields.isEmpty());scroll->setEnabled(ready);syncLooks();syncNamedButtons();}
 template<class F>void withTarget(F f){
  auto src=resolve();if(!src||obs_source_removed(src.get()))return;
  auto s=settings(src.get()),p=privateSettings(src.get());const QString path=string(s.get(),"shader_file");
  const QString now=targetUuid()+"\n"+path+"\n"+QString::number(obs_data_get_int(p.get(),"hypershader_live_revision"));
  if(now!=identity||path!=string(p.get(),"hypershader_live_path")||string(p.get(),"hypershader_live_state")!="ready")return;
  f(src.get(),s.get());
 }
 void syncNamedButtons(){
  namedSave->setEnabled(!namedName->text().trimmed().isEmpty());
  namedRecall->setEnabled(namedList->currentIndex()>=0);
  namedDelete->setEnabled(namedList->currentIndex()>=0);
  hotkeyBind->setEnabled(namedList->currentIndex()>=0);
 }
 void syncNamed(obs_data_t*s,const QString&path,const QString&preferred={}){
  const QString selected=preferred.isEmpty()?namedList->currentText():preferred;
  const auto names=hsNamedLookNames(s,path);
  QStringList old;for(int i=0;i<namedList->count();++i)old<<namedList->itemText(i);
  if(old!=names){
   QSignalBlocker block(namedList);namedList->clear();namedList->addItems(names);
  }
  const int index=namedList->findText(selected,Qt::MatchFixedString);
  if(index>=0)namedList->setCurrentIndex(index);
  syncNamedButtons();syncHotkeySlot(s);
 }
 QByteArray hotkeyPrefix()const{return QString("perf_hotkey_%1_").arg(hotkeySlot->currentData().toInt()).toUtf8();}
 void syncHotkeySlot(obs_data_t*s){
  const auto prefix=hotkeyPrefix();
  const auto path=string(s,(prefix+"shader").constData()),name=string(s,(prefix+"look").constData());
  const bool assigned=!path.isEmpty()&&!name.isEmpty();
  hotkeyClear->setEnabled(assigned);
  if(!assigned){hotkeyStatus->setText("Unassigned · Bind keys in OBS Settings → Hotkeys");return;}
  const bool current=path==string(s,"shader_file");
  const bool present=current&&!hsNamedLook(s,path,name,fields).isEmpty();
  hotkeyStatus->setText(QString("%1 · %2 s%3%4").arg(name).arg(obs_data_get_double(s,(prefix+"seconds").constData()),0,'f',1)
     .arg(obs_data_get_bool(s,(prefix+"beat").constData())?" · next beat":"")
     .arg(!current?" · other shader":!present?" · missing Look":""));
 }
 void editHotkeySlot(bool clear){
  withTarget([&](obs_source_t*src,obs_data_t*s){
   const auto prefix=hotkeyPrefix();
   const auto path=string(s,"shader_file"),name=namedList->currentText();
   if(!clear&&hsNamedLook(s,path,name,fields).isEmpty())return;
   obs_data_set_string(s,(prefix+"shader").constData(),clear?"":path.toUtf8().constData());
   obs_data_set_string(s,(prefix+"look").constData(),clear?"":name.toUtf8().constData());
   obs_data_set_double(s,(prefix+"seconds").constData(),duration->value());
   obs_data_set_bool(s,(prefix+"beat").constData(),nextBeat->isChecked());
   obs_source_update(src,s);syncHotkeySlot(s);
  });refresh(true);
 }
 void namedMessage(const QString&message){namedStatus->setText(message);namedStatus->setVisible(!message.isEmpty());}
 void saveNamed(){
  const QString name=namedName->text().trimmed();
  withTarget([&](obs_source_t*src,obs_data_t*s){
   const QString path=string(s,"shader_file");
   if(!hsSaveNamedLook(s,path,name,hsCaptureLook(fields,s))){
    namedMessage("Could not save: use a unique name, with room for up to 64 looks per instance.");return;
   }
   obs_source_update(src,s);syncNamed(s,path,name);namedName->clear();namedMessage("Look saved.");
  });
  refresh(true);
 }
 void recallNamed(){
  cancelTimed(false);
  const QString name=namedList->currentText();
  withTarget([&](obs_source_t*src,obs_data_t*s){
   const auto saved=hsNamedLook(s,string(s,"shader_file"),name,fields);
   if(saved.isEmpty()){namedMessage("No compatible controls in this look.");return;}
   currentMorph(src,true);undo=hsCaptureLook(fields,s);hsWriteLook(fields,s,saved);obs_source_update(src,s);namedMessage("Look recalled.");
  });
  refresh(true);
 }
 void deleteNamed(){
  const QString name=namedList->currentText();
  withTarget([&](obs_source_t*src,obs_data_t*s){
   const QString path=string(s,"shader_file");
   if(!hsDeleteNamedLook(s,path,name)){namedMessage("Could not delete look.");return;}
   obs_source_update(src,s);syncNamed(s,path);namedMessage("Look deleted.");
  });
  refresh(true);
 }
 void timedMessage(const QString&message){timedStatus->setText(message);timedStatus->setVisible(!message.isEmpty());}
 static bool hotkeyUndoCall(obs_source_t*src,bool apply){
  calldata_t cd;calldata_init(&cd);calldata_set_bool(&cd,"apply",apply);
  bool ok=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_hotkey_undo",&cd)&&calldata_bool(&cd,"ok");
  calldata_free(&cd);return ok;
 }
 static int currentMorph(obs_source_t*src,bool stop){
  calldata_t cd;calldata_init(&cd);calldata_set_bool(&cd,"cancel",stop);
  int state=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_morph_current",&cd)?int(calldata_int(&cd,"state")):HS_MORPH_IDLE;
  calldata_free(&cd);return state;
 }
 int timedCall(obs_source_t*src,bool cancel,double*progress=nullptr,bool finish=false){
  calldata_t cd;calldata_init(&cd);
  calldata_set_int(&cd,"token",static_cast<long long>(timedToken));calldata_set_bool(&cd,"cancel",cancel);calldata_set_bool(&cd,"finish",finish);
  const bool called=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_morph_status",&cd);
  const int state=called?int(calldata_int(&cd,"state")):HS_MORPH_CANCELLED;
  if(progress)*progress=called?calldata_float(&cd,"progress"):0;
  calldata_free(&cd);return state;
 }
 void cancelTimed(bool message=true){
  if(!timedToken)return;
  Source src(obs_get_source_by_uuid(timedUuid.toUtf8().constData()),obs_source_release);
  if(src)timedCall(src.get(),true);
  const int state=src&&targetUuid()==timedUuid?currentMorph(src.get(),false):HS_MORPH_IDLE;
  externalMorph=state==HS_MORPH_RUNNING||state==HS_MORPH_WAITING||state==HS_MORPH_DONE;
  timedToken=0;timedTimer->stop();
  if(message)timedMessage("Morph stopped; saved controls unchanged.");else timedStatus->hide();
  syncLooks();
 }
 void startTimed(bool reverse){
  cancelTimed(false);
  const auto &from=reverse?lookB:lookA,&to=reverse?lookA:lookB;
  withTarget([&](obs_source_t*src,obs_data_t*s){
   QJsonObject pairs;
   timedFields.clear();timedEnd.clear();
   for(const auto&f:fields)if(from.contains(f.key)&&to.contains(f.key)){
    const double a=hsBound(f,from[f.key]),b=hsBound(f,to[f.key]);
    pairs.insert(f.key,QJsonObject{{"a",a},{"b",b}});
    timedFields.push_back(f);timedEnd[f.key]=b;
   }
   if(pairs.isEmpty()){timedMessage("No common bounded controls.");return;}
   timedOriginal=hsCaptureLook(timedFields,s);
   auto p=privateSettings(src);
   const auto raw=QJsonDocument(pairs).toJson(QJsonDocument::Compact);
   const auto path=string(s,"shader_file").toUtf8();
   calldata_t cd;calldata_init(&cd);
   calldata_set_string(&cd,"values",raw.constData());calldata_set_string(&cd,"path",path.constData());
   calldata_set_int(&cd,"revision",obs_data_get_int(p.get(),"hypershader_live_revision"));
   calldata_set_float(&cd,"seconds",duration->value());calldata_set_bool(&cd,"beat",nextBeat->isChecked());
   bool called=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_morph_start",&cd);
   timedToken=called?quint64(calldata_int(&cd,"token")):0;calldata_free(&cd);
   if(!timedToken){timedMessage("Morph rejected: incompatible native control or revision.");return;}
   timedUuid=targetUuid();
   timedMessage(nextBeat->isChecked()?"Waiting for next beat…":"Morphing…");
   timedTimer->start();syncLooks();
  });
 }
 void pollTimed(){
  if(!timedToken)return;
  if(targetUuid()!=timedUuid){cancelTimed(false);return;}
  bool visited=false;
  withTarget([&](obs_source_t*src,obs_data_t*s){
   visited=true;
   if(!obs_source_enabled(src)||hsCaptureLook(timedFields,s)!=timedOriginal){cancelTimed();return;}
   double progress=0;
   const int state=timedCall(src,false,&progress);
   if(state==HS_MORPH_WAITING){timedMessage("Waiting for next beat…");return;}
   if(state==HS_MORPH_RUNNING){timedMessage(QString("Morphing · %1%").arg(int(progress*100)));return;}
   if(state==HS_MORPH_DONE){
    // Recheck conditional visibility and bounds before saving endpoints.
    std::unique_ptr<obs_properties_t,decltype(&obs_properties_destroy)> props(obs_source_properties(src),obs_properties_destroy);
    const auto current=hsPerformanceFields(props.get());
    for(const auto&old:timedFields){
     const auto found=std::find_if(current.begin(),current.end(),[&](const auto&f){
      return f.key==old.key&&f.min==old.min&&f.max==old.max&&f.step==old.step;
     });
     if(found==current.end()){cancelTimed();return;}
    }
    if(timedCall(src,false,nullptr,true)!=HS_MORPH_DONE){cancelTimed();return;}
    undo=timedOriginal;
    hsWriteLook(timedFields,s,timedEnd);obs_source_update(src,s);
    timedToken=0;timedTimer->stop();timedMessage("Morph complete.");refresh(true);
   }else{
    timedToken=0;timedTimer->stop();
    const int current=currentMorph(src,false);
    externalMorph=current==HS_MORPH_WAITING||current==HS_MORPH_RUNNING||current==HS_MORPH_DONE;
    timedMessage("Morph cancelled; no saved controls changed.");
   }
   syncLooks();
  });
  if(!visited)cancelTimed(false);
 }
 void applyMorph(int value){
  cancelTimed(false);
  if(lookA.isEmpty()||lookB.isEmpty())return;
  withTarget([&](obs_source_t*src,obs_data_t*s){currentMorph(src,true);undo=hsCaptureLook(fields,s);hsWriteLook(fields,s,hsMorphLook(fields,lookA,lookB,value/100.));obs_source_update(src,s);});
  refresh(true);
 }
 void write(const QString&key,const QVariant&value,const QString&token){
  if(token!=identity)return;
  if(timedToken)cancelTimed(false);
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
  if(changed)QTimer::singleShot(0,this,[this]{refresh(true);});
 }
 // Compare the live native property schema, not widget identity or values.
 // Rebuild only for a different target/revision, a changed conditional schema,
 // or a changed modulation binding. Regular values are synchronized in place.
 static void appendShape(QDataStream&out,obs_properties_t*p){
  for(auto*v=obs_properties_first(p);v;obs_property_next(&v)){
   if(!obs_property_visible(v))continue;
   auto type=obs_property_get_type(v);
   out<<QString::fromUtf8(obs_property_name(v))<<QString::fromUtf8(obs_property_description(v))
      <<qint32(type)<<obs_property_enabled(v);
   switch(type){
   case OBS_PROPERTY_GROUP:appendShape(out,obs_property_group_content(v));break;
   case OBS_PROPERTY_FLOAT:out<<obs_property_float_min(v)<<obs_property_float_max(v)<<obs_property_float_step(v)<<qint32(obs_property_float_type(v));break;
   case OBS_PROPERTY_INT:out<<obs_property_int_min(v)<<obs_property_int_max(v)<<obs_property_int_step(v)<<qint32(obs_property_int_type(v));break;
   case OBS_PROPERTY_TEXT:out<<qint32(obs_property_text_type(v));break;
   case OBS_PROPERTY_PATH:out<<QString::fromUtf8(obs_property_path_filter(v));break;
   case OBS_PROPERTY_LIST:{
    auto fmt=obs_property_list_format(v);out<<qint32(fmt)<<quint64(obs_property_list_item_count(v));
    for(size_t i=0;i<obs_property_list_item_count(v);++i){
     out<<QString::fromUtf8(obs_property_list_item_name(v,i))<<obs_property_list_item_disabled(v,i);
     if(fmt==OBS_COMBO_FORMAT_INT)out<<qint64(obs_property_list_item_int(v,i));
     else if(fmt==OBS_COMBO_FORMAT_STRING)out<<QString::fromUtf8(obs_property_list_item_string(v,i));
    }break;
   }
   default:break;
   }
  }
  out<<QString(); // end of this property group
 }
 static QByteArray shapeOf(obs_properties_t*p,obs_data_t*s){
  QByteArray shape;QDataStream out(&shape,QIODevice::WriteOnly);appendShape(out,p);
  out<<string(s,"perf_mod_shader")<<string(s,"perf_mod_param")<<string(s,"perf_mod_data_uuid")
     <<qint64(obs_data_get_int(s,"perf_mod_source"))<<qint64(obs_data_get_int(s,"perf_mod_data_age_ms"))
     <<obs_data_get_double(s,"perf_mod_depth")<<obs_data_get_double(s,"perf_mod_hz")
     <<qint64(obs_data_get_int(s,"perf_mod_channel"))<<qint64(obs_data_get_int(s,"perf_mod_number"));
  auto*extra=obs_data_get_array(s,HS_MOD_EXTRA_KEY);
  if(extra){
   const auto count=obs_data_array_count(extra);out<<quint64(count);
   if(count<HS_MOD_MAX_ROUTES)for(size_t i=0;i<count;i++){
    auto*item=obs_data_array_item(extra,i);
    if(item){out<<QString::fromUtf8(obs_data_get_json(item));obs_data_release(item);}
   }
   obs_data_array_release(extra);
  }else out<<quint64(0);
  QStringList providers;
  obs_enum_sources([](void*data,obs_source_t*source){
   if(!obs_source_removed(source)&&(!strcmp(obs_source_get_id(source),"url_source")||!strcmp(obs_source_get_id(source),HS_BUS_SOURCE_ID))){
    auto*list=static_cast<QStringList*>(data);
    *list<<QString::fromUtf8(obs_source_get_uuid(source))+"\n"+QString::fromUtf8(obs_source_get_name(source));
   }return true;
  },&providers);
  providers.sort();out<<providers;return shape;
 }
 static QColor currentColor(obs_data_t*s,const QByteArray&k,bool&has){
  has=obs_data_has_user_value(s,k.constData())||obs_data_has_default_value(s,k.constData());
  auto val=uint32_t(obs_data_get_int(s,k.constData()));
  return QColor(val&255,(val>>8)&255,(val>>16)&255,(val>>24)&255);
 }
 void clearOverlayValues(){
  for(auto&b:overlayBindings)if(b.slider)b.slider->setLiveValue(false);
 }
 void bindOverlay(obs_source_t*src,const QString&path,long long revision){
  overlayGeneration=0;overlayUuid.clear();
  if(overlayBindings.isEmpty())return;
  auto schema=std::make_unique<hs_live_control_schema>();
  calldata_t cd;calldata_init(&cd);
  calldata_set_string(&cd,"path",path.toUtf8().constData());calldata_set_int(&cd,"revision",revision);
  calldata_set_ptr(&cd,"buffer",schema.get());calldata_set_int(&cd,"size",sizeof *schema);
  const bool valid=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_live_control_schema",&cd)&&calldata_bool(&cd,"valid");
  calldata_free(&cd);
  if(!valid||!schema->generation||schema->count>HS_LIVE_CONTROL_LIMIT)return;
  QMap<QString,int> slotMap;
  for(unsigned i=0;i<schema->count;i++)slotMap.insert(QString::fromUtf8(schema->keys[i]),int(i));
  for(auto&b:overlayBindings)b.slot=slotMap.value(b.key,-1);
  overlayGeneration=schema->generation;overlayUuid=targetUuid();
 }
 void updateReaction(obs_source_t*src,bool ready){
  calldata_t cd;calldata_init(&cd);
  const bool supported=ready&&src&&proc_handler_call(obs_source_get_proc_handler(src),"hypershader_reaction_preview",&cd)&&calldata_bool(&cd,"supported");
  reactionBox->setVisible(supported);
  if(!supported){reactionUuid.clear();calldata_free(&cd);return;}
  const bool valid=calldata_bool(&cd,"valid"),fresh=calldata_bool(&cd,"fresh"),on=calldata_bool(&cd,"enabled");
  const auto signal=calldata_float(&cd,"signal");
  const char*drivers[]={"Level","Peak","Kick","Bass","Mid","High"};
  const auto driver=std::clamp(calldata_int(&cd,"driver"),0LL,5LL);
  std::array<double,3> edges={calldata_float(&cd,"activation"),calldata_float(&cd,"strong"),calldata_float(&cd,"accent")};
  reactionText->setText(!valid?"Waiting for a recent render":!on?"Reaction input disabled":
   QString("%1 · %2%3").arg(drivers[driver]).arg(signal,0,'f',3).arg(fresh?"":" · no fresh PCM"));
  reactionEdges->setText(valid?QString("Thresholds: A %1 · S %2 · X %3").arg(edges[0],0,'f',3).arg(edges[1],0,'f',3).arg(edges[2],0,'f',3):QString());
  reactionMeter->sample(signal,edges,valid);
  const char*keys[]={"active_gate","strong_gate","accent_gate"};
  for(unsigned i=0;i<3;i++)reactionGates[i]->setValue(valid?int(std::lround(calldata_float(&cd,keys[i])*100)):0);
  calldata_free(&cd);
 }
 void pollReaction(){
  if(reactionUuid.isEmpty())return;
  if(targetUuid()!=reactionUuid){reactionUuid.clear();reactionBox->hide();return;}
  auto src=resolve();
  if(!src||obs_source_removed(src.get())){reactionUuid.clear();reactionBox->hide();return;}
  updateReaction(src.get(),true);
 }
 void pollOverlay(){
  if(!overlayGeneration||overlayBindings.isEmpty()||targetUuid()!=overlayUuid||!formReady){
   clearOverlayValues();return;
  }
  auto src=resolve();
  if(!src||obs_source_removed(src.get())||!obs_source_enabled(src.get())){clearOverlayValues();return;}
  hs_live_control_values sample{};
  calldata_t cd;calldata_init(&cd);
  calldata_set_int(&cd,"generation",static_cast<long long>(overlayGeneration));
  calldata_set_ptr(&cd,"buffer",&sample);calldata_set_int(&cd,"size",sizeof sample);
  const bool valid=proc_handler_call(obs_source_get_proc_handler(src.get()),"hypershader_live_control_values",&cd)&&calldata_bool(&cd,"valid");
  calldata_free(&cd);
  for(auto&b:overlayBindings)if(b.slider){
   const uint64_t packed=valid&&sample.generation==overlayGeneration&&b.slot>=0?sample.values[b.slot]:0;
   b.slider->setLiveValue((packed&HS_LIVE_CONTROL_VALID)!=0,hs_live_control_unpack(packed));
  }
 }
 static QString moduleAsset(const char*relative){
  auto*module=obs_get_module("hypershader");
  char*path=module?obs_find_module_file(module,relative):nullptr;
  const QString result=path?QString::fromUtf8(path):QString();bfree(path);return result;
 }
 static bool bakedMaterialShader(const QString&path){
  const QString relative="shaders/root/filter.sight_baked_pbr.effect";
  if(path==relative)return true;
  const auto bundled=QFileInfo(moduleAsset(relative.toUtf8().constData())).canonicalFilePath();
  return !bundled.isEmpty()&&QFileInfo(path).canonicalFilePath()==bundled;
 }
 void addHypbrBrowser(QVBoxLayout*l,obs_data_t*s){
  if(!bakedMaterialShader(string(s,"shader_file")))return;
  auto*g=new QGroupBox("HypBR material");auto*row=new QVBoxLayout(g);
  row->setContentsMargins(5,7,5,5);row->setSpacing(4);
  auto*current=new QLabel(g);current->setWordWrap(true);current->setTextFormat(Qt::PlainText);
  auto sync=[=](obs_data_t*d){
   const QString path=string(d,"channel0_file");
   current->setText(obs_data_get_int(d,"channel0_type")==1&&!path.isEmpty()?
       QFileInfo(path).dir().dirName()+" / "+QFileInfo(path).fileName():"No atlas selected");
  };
  sync(s);fieldSync.push_back(sync);row->addWidget(current);
  auto*button=new QPushButton("Browse materials…",g);button->setObjectName("hsHypbrBrowse");row->addWidget(button);
  auto*multi=new QPushButton("Build three-material atlas…",g);multi->setObjectName("hsHypbrMultiBrowse");row->addWidget(multi);
  auto launch=[this,token=identity](bool three){
   if(token!=identity)return;
   if(hypbrDialog){hypbrDialog->raise();return;}
   // Snapshot the exact instance and input; a later accepted signal
   // cannot overwrite a different target or a concurrently changed input.
   auto target=resolve();if(!target||obs_source_removed(target.get()))return;
   auto weak=std::shared_ptr<obs_weak_source_t>(obs_source_get_weak_source(target.get()),obs_weak_source_release);
   QString oldFile,oldSource,oldUuid;long long oldType=-1;bool eligible=false;
   withTarget([&](obs_source_t*src,obs_data_t*d){
    if(src!=target.get()||!bakedMaterialShader(string(d,"shader_file")))return;
    oldFile=string(d,"channel0_file");oldType=obs_data_get_int(d,"channel0_type");
    oldSource=string(d,"channel0_source");oldUuid=string(d,"channel0_uuid");eligible=true;
   });
   if(!eligible)return;
   QString cache;
   if(three){
    auto*module=obs_get_module("hypershader");
    char*path=module?obs_module_get_config_path(module,"material-atlases"):nullptr;
    cache=path?QString::fromUtf8(path):QString();bfree(path);
    if(cache.isEmpty()){status->setText("Material cache unavailable.");return;}
   }
   auto*dialog=new HSHypbrBrowser(moduleAsset("materials"),this,cache);
   hypbrDialog=dialog;dialog->setAttribute(Qt::WA_DeleteOnClose);
   connect(dialog,&QDialog::accepted,this,[this,dialog,token,weak,oldFile,oldType,oldSource,oldUuid]{
    if(token!=identity)return;
    const auto material=dialog->selected();if(!material.valid)return;
    auto exact=Source(obs_weak_source_get_source(weak.get()),obs_source_release);
    if(!exact||obs_source_removed(exact.get()))return;
    bool applied=false;
    withTarget([&](obs_source_t*src,obs_data_t*d){
     if(src!=exact.get()||!bakedMaterialShader(string(d,"shader_file"))||
        oldFile!=string(d,"channel0_file")||oldType!=obs_data_get_int(d,"channel0_type")||
        oldSource!=string(d,"channel0_source")||oldUuid!=string(d,"channel0_uuid"))return;
     obs_data_set_string(d,"channel0_file",material.atlas.toUtf8().constData());
     obs_data_set_int(d,"channel0_type",1);
     obs_data_set_string(d,"channel0_uuid","");
     obs_data_set_string(d,"channel0_source","");
     obs_source_update(src,d);applied=true;
    });
    if(applied)QTimer::singleShot(0,this,[this]{refresh(true);});
    else status->setText("Material not applied: texture input changed while browsing.");
   });
   dialog->open();
  };
  connect(button,&QPushButton::clicked,this,[launch]{launch(false);});
  connect(multi,&QPushButton::clicked,this,[launch]{launch(true);});
  l->addWidget(g);
 }
 void replaceForm(obs_properties_t*p,obs_data_t*s){
  fieldSync.clear();overlayBindings.clear();overlayGeneration=0;overlayUuid.clear();
  int y=scroll->verticalScrollBar()->value();
  auto*body=new QWidget;auto*l=new QVBoxLayout(body);l->setContentsMargins(0,0,0,0);l->setSpacing(5);
  if(p&&s){
   auto*inputs=new QGroupBox("Requested inputs",body);auto*il=new QFormLayout(inputs);
   for(auto*v=obs_properties_first(p);v;obs_property_next(&v)){
    QString key=QString::fromUtf8(obs_property_name(v));
    if(!obs_property_visible(v))continue;
    if(key=="enable_sound"||key=="audio_source"||key=="sight_use_tracking"||key=="sight_tracking_channel"||key=="sd_latent_uuid"||key=="mp_controlnet_model")
     addField(il,v,s);
    else if(key.startsWith("channel")&&key.endsWith("_group"))addGroup(l,v,s);
   }
   if(auto*v=obs_properties_get(p,"audio_smoothing");v&&obs_property_visible(v))addField(il,v,s);
   if(auto*v=obs_properties_get(p,"stereo_analysis");v&&obs_property_visible(v))addField(il,v,s);
   if(il->rowCount())l->insertWidget(0,inputs);else delete inputs;
   if(auto*v=obs_properties_get(p,"scope_trigger_group");v&&obs_property_visible(v))addGroup(l,v,s);
   addHypbrBrowser(l,s);
   addModulation(l,s);
   for(const char*key:{"shader_params_group","global_overrides_group"})
    if(auto*v=obs_properties_get(p,key))addGroup(l,v,s);
  }
  l->addStretch();auto*old=scroll->takeWidget();scroll->setWidget(body);if(old){for(auto*child:old->findChildren<QWidget*>())child->blockSignals(true);old->deleteLater();}scroll->verticalScrollBar()->setValue(y);
 }
 // The original scalar keys remain a first-class primary route. Extra
 // records are stored separately, without rewriting other shader paths.
 void addModulation(QVBoxLayout*l,obs_data_t*s){
  if(fields.isEmpty())return;
  auto*g=new QGroupBox("Modulation",this);auto*f=new QFormLayout(g);
  f->setContentsMargins(5,7,5,5);f->setRowWrapPolicy(QFormLayout::WrapLongRows);
  auto*param=new QComboBox(g);param->setObjectName("hsModParameter");param->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);param->setMinimumContentsLength(7);
  struct hs_mod_route routes[HS_MOD_MAX_ROUTES]{};
  const auto count=hs_mod_routes_read(s,routes);
  QMap<QString,hs_mod_route> byParam;
  for(size_t i=0;i<count;i++)byParam.insert(QString::fromUtf8(routes[i].param),routes[i]);
  for(const auto&field:fields){
   QString label=field.key.mid(6);label.replace('_',' ');
   if(byParam.contains(field.key))label+=" · bound";
   param->addItem(label,field.key);
  }
  int selected=param->findData(modSelected);
  if(selected<0&&count)selected=param->findData(QString::fromUtf8(routes[0].param));
  param->setCurrentIndex(std::max(0,selected));
  auto*driver=new QComboBox(g);driver->setObjectName("hsModDriver");
  driver->addItems({"Off","Oscillator","Audio · level","Audio · bass","Audio · kick","Audio · beat","Sight · motion","Sight · pinch","Data Source · value","MIDI · CC","MIDI · note velocity","OSC · value","OBS · Control Bus","Sight · expression","Sight · neural tensor"});
  auto*depth=new QDoubleSpinBox(g);depth->setObjectName("hsModDepth");depth->setRange(0,100);depth->setSuffix("%");depth->setValue(25);
  auto*hz=new QDoubleSpinBox(g);hz->setObjectName("hsModFrequency");hz->setRange(.01,10);hz->setDecimals(2);hz->setSingleStep(.1);hz->setSuffix(" Hz");hz->setValue(.5);
  auto*provider=new QComboBox(g);provider->setObjectName("hsModDataSource");
  provider->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);provider->setMinimumContentsLength(7);
  provider->addItem("Select Data Source…","");
  obs_enum_sources([](void*data,obs_source_t*source){
   auto*list=static_cast<QComboBox*>(data);
   if(!obs_source_removed(source)&&!strcmp(obs_source_get_id(source),"url_source"))
    list->addItem(QString::fromUtf8(obs_source_get_name(source)),QString::fromUtf8(obs_source_get_uuid(source)));
   return true;
  },provider);
  auto*bus=new QComboBox(g);bus->setObjectName("hsModControlBus");
  bus->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);bus->setMinimumContentsLength(7);
  bus->addItem("Select Control Bus…","");
  obs_enum_sources([](void*data,obs_source_t*source){
   auto*list=static_cast<QComboBox*>(data);
   if(!obs_source_removed(source)&&!strcmp(obs_source_get_id(source),HS_BUS_SOURCE_ID))
    list->addItem(QString::fromUtf8(obs_source_get_name(source)),QString::fromUtf8(obs_source_get_uuid(source)));
   return true;
  },bus);
  auto*tensorSource=new QComboBox(g);tensorSource->setObjectName("hsModTensorSource");
  tensorSource->addItem("Select neural source…","");
  obs_enum_sources([](void*data,obs_source_t*source){
   const char*id=obs_source_get_id(source);
   if(!obs_source_removed(source)&&id&&(!strcmp(id,HS_TENSOR_SOURCE_ID)||hs_sd_tensor_source(id))){
    auto*box=static_cast<QComboBox*>(data);
    box->addItem(QString::fromUtf8(obs_source_get_name(source)),QString::fromUtf8(obs_source_get_uuid(source)));
    box->setItemData(box->count()-1,QString::fromUtf8(id),Qt::UserRole+1);
   }
   return true;
  },tensorSource);
  auto*tensorKind=new QComboBox(g);tensorKind->setObjectName("hsModTensorKind");
  tensorKind->addItems({"Hyperlatent z","Residual y0","Residual y1","Input reference","Output reference","Shifted Q","Diffusion latent (FP32)"});
  auto*tensorMetric=new QComboBox(g);tensorMetric->setObjectName("hsModTensorMetric");
  tensorMetric->addItems({"Mean absolute","RMS","Nonzero fraction","Signed mean"});
  for(int i=0;i<96;++i)tensorMetric->addItem(QString("Channel %1 RMS").arg(i));
  auto*expression=new QComboBox(g);expression->setObjectName("hsModExpression");
  for(unsigned i=0;i<HS_EXPR_COUNT;i++)expression->addItem(QString::fromUtf8(hs_expression_name(i)),i);
  auto*busSlot=new QSpinBox(g);busSlot->setObjectName("hsModBusSlot");busSlot->setRange(1,HS_BUS_VALUES);
  auto*age=new QSpinBox(g);age->setObjectName("hsModDataAge");age->setRange(100,60000);
  age->setSuffix(" ms");age->setSingleStep(100);age->setValue(5000);
  auto*channel=new QSpinBox(g);channel->setObjectName("hsModChannel");channel->setRange(1,16);
  auto*number=new QSpinBox(g);number->setObjectName("hsModNumber");number->setRange(0,127);
  auto*bridge=new QWidget(g);auto*bl=new QVBoxLayout(bridge);bl->setContentsMargins(0,0,0,0);
  auto*ports=new QHBoxLayout;
  auto*midi=new QPushButton("Start MIDI",bridge);midi->setObjectName("hsMidiBridge");
  auto*osc=new QPushButton("Start OSC",bridge);osc->setObjectName("hsOscBridge");
  auto*port=new QSpinBox(bridge);port->setObjectName("hsOscPort");port->setRange(1024,65535);port->setValue(9001);
  ports->addWidget(midi);ports->addWidget(osc);ports->addWidget(port);bl->addLayout(ports);
  auto*bridgeStatus=new QLabel(bridge);bridgeStatus->setWordWrap(true);bl->addWidget(bridgeStatus);
  auto bridgeCall=[=](int action){
   calldata_t cd;calldata_init(&cd);calldata_set_int(&cd,"action",action);calldata_set_int(&cd,"port",port->value());
   const bool called=proc_handler_call(obs_get_proc_handler(),"hypershader_controller_bridge",&cd);
   const bool activeMidi=called&&calldata_int(&cd,"midi_client")>=0;
   const int activeOsc=called?int(calldata_int(&cd,"osc_port")):0;
   midi->setEnabled(called&&calldata_bool(&cd,"midi_available"));osc->setEnabled(called&&calldata_bool(&cd,"osc_available"));
   midi->setText(activeMidi?"Stop MIDI":"Start MIDI");osc->setText(activeOsc?"Stop OSC":"Start OSC");
   if(activeOsc)port->setValue(activeOsc);
   port->setEnabled(!activeOsc);
   QStringList info;
   if(activeMidi)info<<QString("MIDI input %1:%2").arg(calldata_int(&cd,"midi_client")).arg(calldata_int(&cd,"midi_port"));
   if(activeOsc)info<<QString("OSC 127.0.0.1:%1").arg(activeOsc);
   if(action&&(!called||!calldata_bool(&cd,"ok")))info<<"Could not change input state.";
   bridgeStatus->setText(info.isEmpty()?"Inputs off · start explicitly":info.join(" · "));
   calldata_free(&cd);
  };
  connect(midi,&QPushButton::clicked,g,[=]{bridgeCall(midi->text()=="Stop MIDI"?2:1);});
  connect(osc,&QPushButton::clicked,g,[=]{bridgeCall(osc->text()=="Stop OSC"?4:3);});
  bridgeCall(0);
  const auto path=string(s,"shader_file"),token=identity;
  auto*apply=new QPushButton("Bind",g);apply->setObjectName("hsModBind");
  auto*clear=new QPushButton("Clear route",g);clear->setObjectName("hsModClear");
  auto*row=new QWidget(g);auto*buttons=new QHBoxLayout(row);buttons->setContentsMargins(0,0,0,0);buttons->addWidget(apply);buttons->addWidget(clear);
  auto*description=new QLabel(g);description->setWordWrap(true);
  f->addRow("Parameter",param);f->addRow("Driver",driver);f->addRow("Depth",depth);f->addRow("Frequency",hz);f->addRow("Data Source",provider);f->addRow("Control Bus",bus);f->addRow("Bus control",busSlot);f->addRow("Expression",expression);f->addRow("Neural source",tensorSource);f->addRow("Tensor",tensorKind);f->addRow("Descriptor",tensorMetric);f->addRow("Max age",age);f->addRow("MIDI channel",channel);f->addRow("CC / note / OSC slot",number);f->addRow(bridge);f->addRow(row);f->addRow(description);
  auto syncTensor=[=]{
   const auto type=tensorSource->currentData(Qt::UserRole+1).toString().toUtf8();
   const bool sd=hs_sd_tensor_source(type.constData());
   QSignalBlocker k(tensorKind),m(tensorMetric);
   if(sd)tensorKind->setCurrentIndex(6);
   else if(type==HS_TENSOR_SOURCE_ID&&tensorKind->currentIndex()==6)tensorKind->setCurrentIndex(0);
   tensorKind->setEnabled(!sd);
   const bool fp32=tensorKind->currentIndex()==6;
   if(auto*model=qobject_cast<QStandardItemModel*>(tensorMetric->model()))
    for(int i=8;i<model->rowCount();i++)if(auto*item=model->item(i))item->setEnabled(!fp32);
   if(fp32&&tensorMetric->currentIndex()>7)tensorMetric->setCurrentIndex(0);
  };
  auto visibility=[=](int i){
   if(i==HS_DRIVER_NEURAL_TENSOR)syncTensor();
   auto show=[&](QWidget*w,bool visible){w->setVisible(visible);if(auto*label=f->labelForField(w))label->setVisible(visible);};
   show(hz,i==1);show(depth,(i>0&&i<8)||i==HS_DRIVER_EXPRESSION||i==HS_DRIVER_NEURAL_TENSOR);show(tensorSource,i==HS_DRIVER_NEURAL_TENSOR);show(tensorKind,i==HS_DRIVER_NEURAL_TENSOR);show(tensorMetric,i==HS_DRIVER_NEURAL_TENSOR);show(expression,i==HS_DRIVER_EXPRESSION);show(provider,i==8);show(bus,i==12);show(busSlot,i==12);show(age,(i>=8&&i<12)||i==HS_DRIVER_NEURAL_TENSOR);age->setMaximum(i==HS_DRIVER_NEURAL_TENSOR?1000:60000);show(channel,i==9||i==10);show(number,i>=9&&i<12);show(bridge,i>=9&&i<12);if(i>=9&&i<12)bridgeCall(0);
   apply->setEnabled(i>0&&(i!=8||!provider->currentData().toString().isEmpty())&&(i!=12||!bus->currentData().toString().isEmpty())&&(i!=HS_DRIVER_NEURAL_TENSOR||!tensorSource->currentData().toString().isEmpty()));
   clear->setEnabled(byParam.contains(param->currentData().toString()));
   description->setText(QString("%1 active route(s). ").arg(count)+(i==8?
    "Stale or missing data uses the saved slider.":i==12?"Add a HyperShader Control Bus source and map its native controls in obs-midi-mg or another automation plugin.":i==HS_DRIVER_NEURAL_TENSOR?"Enable tensor publication on the MLVC decoder or diffusion processor/denoiser. Numerical descriptors modulate the saved slider; missing/stale data falls back.":i==HS_DRIVER_EXPRESSION?"Select a named expression from the configured Sight face channel. Missing scores use the saved slider.":i==11?QString("Send normalized OSC to /hypershader/%1.").arg(number->value()):i>=9?"Connect a MIDI source to HyperShader MIDI. Values map to the full parameter range.":"Choose a parameter to bind or edit its independent route."));
  };
  auto selectRoute=[=]{
   const auto key=param->currentData().toString();
   modSelected=key;
   const bool bound=byParam.contains(key);
   const auto route=byParam.value(key);
   QSignalBlocker d(driver),p(provider),b(bus),t(tensorSource);
   driver->setCurrentIndex(bound?route.driver:0);
   depth->setValue(bound?route.depth*100.:25.);
   hz->setValue(bound?route.hz:.5);
   age->setMaximum(route.driver==HS_DRIVER_NEURAL_TENSOR?1000:60000);
   age->setValue(bound?route.data.age_ms:5000);channel->setValue(bound?int(route.channel)+1:1);number->setValue(bound?int(route.number):0);
   const auto uuid=QString::fromUtf8(route.data.uuid);
   auto*picker=route.driver==HS_DRIVER_NEURAL_TENSOR?tensorSource:route.driver==12?bus:provider;
   int index=picker->findData(uuid);
   if(index<0&&!uuid.isEmpty()){picker->addItem("Saved source (unavailable)",uuid);index=picker->count()-1;}
   picker->setCurrentIndex(std::max(0,index));
   if(route.driver==HS_DRIVER_NEURAL_TENSOR){tensorKind->setCurrentIndex(int(route.channel));syncTensor();tensorMetric->setCurrentIndex(int(route.number));}
   if(route.driver==12)busSlot->setValue(int(route.number)+1);
   if(route.driver==HS_DRIVER_EXPRESSION)expression->setCurrentIndex(int(route.number));
   visibility(driver->currentIndex());
  };
  selectRoute();
  connect(param,qOverload<int>(&QComboBox::currentIndexChanged),g,[=](int){selectRoute();});
  connect(driver,qOverload<int>(&QComboBox::currentIndexChanged),g,visibility);
  connect(provider,qOverload<int>(&QComboBox::currentIndexChanged),g,[=](int){visibility(driver->currentIndex());});
  connect(tensorKind,qOverload<int>(&QComboBox::currentIndexChanged),g,[=](int){visibility(driver->currentIndex());});
  connect(tensorSource,qOverload<int>(&QComboBox::currentIndexChanged),g,[=](int){visibility(driver->currentIndex());});
  connect(bus,qOverload<int>(&QComboBox::currentIndexChanged),g,[=](int){visibility(driver->currentIndex());});
  connect(number,qOverload<int>(&QSpinBox::valueChanged),g,[=](int){visibility(driver->currentIndex());});
  connect(apply,&QPushButton::clicked,this,[=]{
   if(token!=identity||param->currentIndex()<0||driver->currentIndex()==0||(driver->currentIndex()==8&&provider->currentData().toString().isEmpty())||(driver->currentIndex()==12&&bus->currentData().toString().isEmpty())||(driver->currentIndex()==HS_DRIVER_NEURAL_TENSOR&&tensorSource->currentData().toString().isEmpty()))return;
   bool changed=false;
   withTarget([&](obs_source_t*src,obs_data_t*cfg){
    const auto key=param->currentData().toString();
    if(!hsEditModRoute(cfg,path,key,driver->currentIndex(),depth->value()/100.,hz->value(),driver->currentIndex()==HS_DRIVER_NEURAL_TENSOR?tensorSource->currentData().toString():driver->currentIndex()==12?bus->currentData().toString():driver->currentIndex()==8?provider->currentData().toString():QString(),age->value(),driver->currentIndex()==HS_DRIVER_NEURAL_TENSOR?tensorKind->currentIndex():driver->currentIndex()>=11?0:channel->value()-1,driver->currentIndex()==HS_DRIVER_NEURAL_TENSOR?tensorMetric->currentIndex():driver->currentIndex()==HS_DRIVER_EXPRESSION?expression->currentIndex():driver->currentIndex()==12?busSlot->value()-1:number->value())){
     description->setText("Route storage full (8 total) or incompatible. Clear an existing route first.");return;
    }
    obs_source_update(src,cfg);changed=true;
   });if(changed)QTimer::singleShot(0,this,[this]{refresh(true);});
  });
  connect(clear,&QPushButton::clicked,this,[=]{
   if(token!=identity)return;
   bool changed=false;
   withTarget([&](obs_source_t*src,obs_data_t*cfg){
    const auto key=param->currentData().toString();
    if(!hsEditModRoute(cfg,path,key,0,0,.5,"",5000)){
     description->setText("Incompatible route storage; no changes made.");return;
    }
    obs_source_update(src,cfg);changed=true;
   });if(changed)QTimer::singleShot(0,this,[this]{refresh(true);});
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
  if(type==OBS_PROPERTY_BOOL){auto*c=new QCheckBox;c->setChecked(obs_data_get_bool(s,k.constData()));connect(c,&QCheckBox::toggled,this,[=](bool v){write(key,v,token);});fieldSync.push_back([=](obs_data_t*d){QSignalBlocker b(c);c->setChecked(obs_data_get_bool(d,k.constData()));});w=c;}
  else if(type==OBS_PROPERTY_FLOAT||type==OBS_PROPERTY_INT){
   auto*row=new QWidget;auto*r=new QHBoxLayout(row);r->setContentsMargins(0,0,0,0);r->setSpacing(3);
   auto*spin=new QDoubleSpinBox;bool integer=type==OBS_PROPERTY_INT;
   double lo=integer?obs_property_int_min(p):obs_property_float_min(p),hi=integer?obs_property_int_max(p):obs_property_float_max(p);
   double step=integer?obs_property_int_step(p):obs_property_float_step(p);
   spin->setDecimals(integer?0:4);spin->setRange(lo,hi);spin->setSingleStep(step>0?step:1);spin->setKeyboardTracking(false);
   spin->setValue(integer?obs_data_get_int(s,k.constData()):obs_data_get_double(s,k.constData()));
   connect(spin,&QDoubleSpinBox::editingFinished,this,[=]{write(key,integer?QVariant::fromValue((qlonglong)spin->value()):QVariant(spin->value()),token);});
   fieldSync.push_back([=](obs_data_t*d){QSignalBlocker b(spin);spin->setValue(integer?obs_data_get_int(d,k.constData()):obs_data_get_double(d,k.constData()));});
   auto it=std::find_if(fields.begin(),fields.end(),[&](const auto&f){return f.key==key;});
   if(it!=fields.end()){
    auto*slider=new HSLiveSlider(lo,hi);overlayBindings.push_back({slider,key,-1});slider->setRange(0,1000);slider->setValue(qRound((spin->value()-lo)/(hi-lo)*1000));r->addWidget(slider,1);
    connect(slider,&QSlider::valueChanged,spin,[=](int v){QSignalBlocker b(spin);spin->setValue(lo+(hi-lo)*v/1000.);});
    connect(slider,&QSlider::sliderReleased,this,[=]{write(key,spin->value(),token);});
    fieldSync.push_back([=](obs_data_t*){QSignalBlocker b(slider);slider->setValue(qRound((spin->value()-lo)/(hi-lo)*1000));});
    auto*lock=new QCheckBox;lock->setToolTip("Protect from random variations");lock->setChecked(locks.contains(key));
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
   c->setCurrentIndex(c->findData(current));connect(c,qOverload<int>(&QComboBox::activated),this,[=](int i){if(i>=0)write(key,c->itemData(i),token);});
   fieldSync.push_back([=](obs_data_t*d){QSignalBlocker b(c);QVariant value=fmt==OBS_COMBO_FORMAT_INT?QVariant::fromValue((qlonglong)obs_data_get_int(d,k.constData())):QVariant(string(d,k.constData()));c->setCurrentIndex(c->findData(value));});w=c;
  }else if(type==OBS_PROPERTY_TEXT&&obs_property_text_type(p)!=OBS_TEXT_INFO){
   auto*e=new QLineEdit(string(s,k.constData()));connect(e,&QLineEdit::editingFinished,this,[=]{write(key,e->text(),token);});fieldSync.push_back([=](obs_data_t*d){QSignalBlocker b(e);e->setText(string(d,k.constData()));});w=e;
  }else if(type==OBS_PROPERTY_PATH){
   auto*b=new QPushButton(QFileInfo(string(s,k.constData())).fileName());if(b->text().isEmpty())b->setText("Choose file");
   auto filter=QString::fromUtf8(obs_property_path_filter(p));connect(b,&QPushButton::clicked,this,[=]{auto path=QFileDialog::getOpenFileName(this,label,QString(),filter);if(!path.isEmpty())write(key,path,token);});fieldSync.push_back([=](obs_data_t*d){auto name=QFileInfo(string(d,k.constData())).fileName();b->setText(name.isEmpty()?QString("Choose file"):name);});w=b;
  }else if(type==OBS_PROPERTY_COLOR||type==OBS_PROPERTY_COLOR_ALPHA){
   auto*b=new QPushButton("Choose color");
   auto syncColor=[=](obs_data_t*d){bool has=false;auto color=currentColor(d,k,has);b->setText(has?color.name():QString("Shader default"));};
   syncColor(s);fieldSync.push_back(syncColor);
   connect(b,&QPushButton::clicked,this,[=]{
    QColor initial(Qt::white);withTarget([&](obs_source_t*,obs_data_t*d){bool has=false;auto color=currentColor(d,k,has);if(has)initial=color;});
    auto selected=QColorDialog::getColor(initial,this,label,QColorDialog::ShowAlphaChannel);if(selected.isValid()){
    quint32 rgba=quint32(selected.red())|(quint32(selected.green())<<8)|(quint32(selected.blue())<<16)|(quint32(selected.alpha())<<24);
    write(key,QVariant::fromValue((qlonglong)rgba),token);}});w=b;
  }
  if(w){w->setObjectName("hsLive_"+key);w->setEnabled(obs_property_enabled(p));l->addRow(label,w);}
 }
};
