#include "ui/shader_performance_panel.hpp"
#include <QApplication>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <util/platform.h>
#include <array>
#include <atomic>
#include <cmath>
#include <thread>
#include <chrono>
#include <mutex>
#include <vector>
#include <cassert>
#include <iostream>
using namespace std::chrono_literals;
static std::mutex mutex;
static std::vector<std::pair<obs_task_t,void*>> tasks;
static void queue(obs_task_t task,void*arg,bool wait){if(wait)std::abort();std::lock_guard<std::mutex> lock(mutex);tasks.emplace_back(task,arg);}
static void drain(){std::vector<std::pair<obs_task_t,void*>> q;{std::lock_guard<std::mutex> lock(mutex);q.swap(tasks);}for(auto&t:q)t.first(t.second);QApplication::processEvents();}
static void render(obs_source_t*s){
 obs_enter_graphics();auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 if(gs_texrender_begin(t,128,128)){gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);}
 gs_texrender_destroy(t);obs_leave_graphics();
}
static int red(obs_source_t*s,int*green=nullptr){
 int value=-1;obs_enter_graphics();auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(128,128,GS_RGBA);
 if(gs_texrender_begin(t,128,128)){struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
 gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
 gs_stage_texture(stage,gs_texrender_get_texture(t));uint8_t*p=nullptr;uint32_t pitch=0;if(gs_stagesurface_map(stage,&p,&pitch)){value=p[64*pitch+64*4];if(green)*green=p[64*pitch+64*4+1];gs_stagesurface_unmap(stage);}}
 gs_stagesurface_destroy(stage);gs_texrender_destroy(t);obs_leave_graphics();return value;
}
static const char* audioName(void*){return "Performance PCM fixture";}
static void* audioCreate(obs_data_t*,obs_source_t*){return new int(0);}
static void audioDestroy(void*p){delete static_cast<int*>(p);}
static double get(obs_source_t*s,const char*k){auto*d=obs_source_get_settings(s);double v=obs_data_get_double(d,k);obs_data_release(d);return v;}
static QString text(obs_source_t*s,const char*k){auto*d=obs_source_get_settings(s);QString v=QString::fromUtf8(obs_data_get_string(d,k));obs_data_release(d);return v;}
int main(int argc,char**argv){
 if(argc!=3)return 2;QApplication app(argc,argv);
 if(!obs_startup("en-US",nullptr,nullptr))return 3;
 obs_set_ui_task_handler(queue);
 obs_audio_info audioInfo{};audioInfo.samples_per_sec=48000;audioInfo.speakers=SPEAKERS_STEREO;
 if(!obs_reset_audio(&audioInfo))return 9;
 obs_source_info audioSource{};audioSource.id="hs_performance_pcm";audioSource.type=OBS_SOURCE_TYPE_INPUT;
 audioSource.output_flags=OBS_SOURCE_AUDIO;audioSource.get_name=audioName;audioSource.create=audioCreate;audioSource.destroy=audioDestroy;
 obs_register_source(&audioSource);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=128;v.base_height=v.output_height=128;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 4;
 obs_module_t*m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 5;
 auto make=[&](const char*name,const char*file){auto*d=obs_data_create();obs_data_set_string(d,"shader_file",file);obs_data_set_int(d,"source_width",128);obs_data_set_int(d,"source_height",128);auto*s=obs_source_create("hypershader_source",name,d,nullptr);obs_data_release(d);obs_source_inc_showing(s);return s;};
 auto*a=make("Test A","shaders/root/source.audio_spectrum_orbit.effect");
 auto*b=make("Test B","shaders/root/source.spectral_garden.effect");
 if(!a||!b)return 6;
 QString target=QString::fromUtf8(obs_source_get_uuid(a));bool ok=true;
 {
 ShaderPerformancePanel panel([&]{return target;});panel.resize(300,650);panel.show();
 auto settle=[&]{for(int i=0;i<60;i++){drain();render(a);render(b);std::this_thread::sleep_for(15ms);}panel.refresh(true);drain();};
 settle();
 auto*status=panel.findChild<QLabel*>("hsPerformanceStatus");
 auto*gain=panel.findChild<QWidget*>("hsLive_param_gain");
 auto*audio=panel.findChild<QWidget*>("hsLive_audio_source");
 bool controls=status&&status->text().contains("Showing")&&gain&&audio;
 auto before=get(a,"param_gain"),other=get(b,"param_audio_gain");
 auto*setA=panel.findChild<QPushButton*>("hsPerformanceCaptureA");
 auto*setB=panel.findChild<QPushButton*>("hsPerformanceCaptureB");
 auto*random=panel.findChild<QPushButton*>("hsPerformanceVary");
 auto*undo=panel.findChild<QPushButton*>("hsPerformanceUndo");
 auto*morph=panel.findChild<QSlider*>("hsPerformanceMorph");
 bool buttons=setA&&setB&&random&&undo&&morph&&random->isEnabled();
 if(!buttons||!controls){std::cerr<<"PANEL controls="<<controls<<" buttons="<<buttons<<" status="<<(status?status->text().toStdString():"missing")<<std::endl;return 7;}
 auto*spin=gain->findChild<QDoubleSpinBox*>();auto*lock=gain->findChild<QCheckBox*>();
 bool lockExists=spin&&lock;if(!lockExists)return 8;
 // External settings edits and explicit refresh must retain the actual editor
 // widgets when the compiled property schema is unchanged.
 QPointer<QWidget> originalRow=gain;
 QPointer<QDoubleSpinBox> originalSpin=spin;
 const double external=std::min(spin->maximum(),before+.25);
 auto*externalSettings=obs_source_get_settings(a);
 obs_data_set_double(externalSettings,"param_gain",external);
 obs_source_update(a,externalSettings);obs_data_release(externalSettings);
 if(auto*focus=QApplication::focusWidget())focus->clearFocus();
 panel.refresh(false);drain();
 auto*currentRow=panel.findChild<QWidget*>("hsLive_param_gain");
 auto*currentSpin=currentRow?currentRow->findChild<QDoubleSpinBox*>():nullptr;
 bool inPlace=originalRow&&originalSpin&&currentRow==originalRow&&currentSpin==originalSpin&&
   std::abs(currentSpin->value()-external)<.001;
 externalSettings=obs_source_get_settings(a);
 obs_data_set_double(externalSettings,"param_gain",before);
 obs_source_update(a,externalSettings);obs_data_release(externalSettings);
 panel.refresh(true);drain();
 gain=panel.findChild<QWidget*>("hsLive_param_gain");
 spin=gain->findChild<QDoubleSpinBox*>();lock=gain->findChild<QCheckBox*>();
 inPlace &= originalRow&&originalSpin&&gain==originalRow&&spin==originalSpin&&std::abs(spin->value()-before)<.001;
 std::cout<<"PERFORMANCE_IN_PLACE same_widgets="<<inPlace<<std::endl;
 setA->click();lock->setChecked(true);
 random->click();drain();bool locked=get(a,"param_gain")==before;
 gain=panel.findChild<QWidget*>("hsLive_param_gain");spin=gain->findChild<QDoubleSpinBox*>();lock=gain->findChild<QCheckBox*>();lock->setChecked(false);
 double end=std::min(spin->maximum(),before+1.0);if(end==before)end=spin->minimum();
 spin->setValue(end);QMetaObject::invokeMethod(spin,"editingFinished");drain();
 bool edit=std::abs(get(a,"param_gain")-end)<.001;
 setB->click();morph->setValue(50);drain();bool middle=std::abs(get(a,"param_gain")-(before+end)*.5)<.001;
 undo->click();drain();bool undoWorks=std::abs(get(a,"param_gain")-end)<.001;
 auto*modParam=panel.findChild<QComboBox*>("hsModParameter");auto*modDriver=panel.findChild<QComboBox*>("hsModDriver");
 auto*modBind=panel.findChild<QPushButton*>("hsModBind");
 bool modUi=modParam&&modDriver&&modBind;
 if(modUi){modParam->setCurrentIndex(modParam->findData("param_gain"));modDriver->setCurrentIndex(1);modBind->click();drain();
  modUi=text(a,"perf_mod_param")=="param_gain"&&get(a,"perf_mod_source")==1;
  auto*clear=panel.findChild<QPushButton*>("hsModClear");if(clear){clear->click();drain();modUi&=get(a,"perf_mod_source")==0;}else modUi=false;
 }
 auto*freeze=panel.findChild<QPushButton*>("hsPerformanceFreeze");freeze->click();bool paused=get(a,"speed")==0;freeze->click();bool resumed=get(a,"speed")>0;
 auto*bypass=panel.findChild<QPushButton*>("hsPerformanceBypass");bypass->click();bool disabled=!obs_source_enabled(a);bypass->click();bool enabled=obs_source_enabled(a);
 calldata_t cd;calldata_init(&cd);bool telemetry=proc_handler_call(obs_source_get_proc_handler(a),"hypershader_live_status",&cd)&&calldata_bool(&cd,"rendering");calldata_free(&cd);
 target=QString::fromUtf8(obs_source_get_uuid(b));panel.refresh(true);drain();
 bool switchWorks=!morph->isEnabled()&&get(b,"param_audio_gain")==other&&panel.findChild<QWidget*>("hsLive_param_audio_gain");
 // Actual plugin draw: modulated float must differ from saved base; stale
 // PCM and wrong shader identity must preserve the unmodulated value.
 auto*c=make("Modulation fixture","shaders/tests/performance_modulation_probe.effect");
 // libobs defers video-source updates until the next video tick. Wait for
 // its actual update signal before sampling a newly published render value.
 std::atomic<unsigned> applied{0};
 auto onUpdate=[](void*data,calldata_t*){static_cast<std::atomic<unsigned>*>(data)->fetch_add(1);};
 auto*sourceSignals=obs_source_get_signal_handler(c);
 signal_handler_connect(sourceSignals,"update",onUpdate,&applied);
 bool updateBoundary=true;
 auto apply=[&](obs_data_t*s){
   const unsigned before=applied.load();
   obs_source_update(c,s);obs_data_release(s);
   for(int i=0;i<100&&applied.load()==before;i++){drain();std::this_thread::sleep_for(5ms);}
   updateBoundary &= applied.load()!=before;
 };
 auto configure=[&](int mode,const char*path){auto*s=obs_source_get_settings(c);
 obs_data_set_double(s,"speed",0);obs_data_set_double(s,"param_amount",.25);
 obs_data_set_string(s,"perf_mod_shader",path);obs_data_set_string(s,"perf_mod_param","param_amount");
 obs_data_set_int(s,"perf_mod_source",mode);obs_data_set_double(s,"perf_mod_depth",.5);obs_data_set_double(s,"perf_mod_hz",1);
 apply(s);};
 configure(0,"shaders/tests/performance_modulation_probe.effect");
 for(int i=0;i<65;i++){drain();render(c);std::this_thread::sleep_for(15ms);}
 int baseline=red(c);
 auto changeBase=[&](double value){
   auto*d=obs_source_get_settings(c);obs_data_set_double(d,"param_amount",value);apply(d);return red(c);
 };
 int explicitZero=changeBase(0.0), changedBase=changeBase(.6), restoredBase=changeBase(.25);
 bool baseUpdates=updateBoundary&&explicitZero<=2&&std::abs(changedBase-153)<=2&&std::abs(restoredBase-baseline)<=2;
 std::cout<<"PERFORMANCE_CACHE explicit_zero="<<explicitZero<<" changed="<<changedBase<<" restored="<<restoredBase<<" PASS="<<baseUpdates<<std::endl;
 // Full tempo controls on real Qt dock: apply, show and restore source
 // settings without affecting the selected shader's artist values.
 target=QString::fromUtf8(obs_source_get_uuid(c));panel.refresh(true);drain();
 auto*tm=panel.findChild<QComboBox*>("hsTempoMode");
 auto*tb=panel.findChild<QDoubleSpinBox*>("hsTempoBpm");
 auto*tr=panel.findChild<QComboBox*>("hsTempoRate");
 auto*tf=panel.findChild<QPushButton*>("hsTempoPhaseForward");
 auto*tk=panel.findChild<QPushButton*>("hsTempoPhaseBack");
 auto*tz=panel.findChild<QPushButton*>("hsTempoPhaseReset");
 auto*tt=panel.findChild<QPushButton*>("hsTempoTap");
 auto*ts=panel.findChild<QLabel*>("hsTempoStatus");
 bool tempoUi=tm&&tb&&tr&&tf&&tk&&tz&&tt&&ts;
 if(tempoUi){
  tm->setCurrentIndex(1);tb->setValue(100);QMetaObject::invokeMethod(tb,"editingFinished");
  tr->setCurrentIndex(2);tf->click();tf->click();tk->click();
  for(int i=0;i<12;i++){drain();render(c);std::this_thread::sleep_for(15ms);}
  panel.refresh(true);drain();
  std::cout<<"PERFORMANCE_TEMPO_VALUES mode="<<get(c,"perf_tempo_mode")<<" bpm="<<get(c,"perf_tempo_bpm")<<" rate="<<get(c,"perf_tempo_rate")<<" nudge="<<get(c,"perf_tempo_nudge")<<" label="<<ts->text().toStdString()<<std::endl;
  tempoUi&=get(c,"perf_tempo_mode")==1&&get(c,"perf_tempo_bpm")==100&&get(c,"perf_tempo_rate")==2&&get(c,"perf_tempo_nudge")==1&&ts->text().contains("200.0 BPM");
  target=QString::fromUtf8(obs_source_get_uuid(b));panel.refresh(true);drain();
  std::cout<<"PERFORMANCE_TEMPO_PEER mode="<<tm->currentIndex()<<" rate="<<tr->currentIndex()<<std::endl;
  tempoUi&=tm->currentIndex()==0&&tr->currentIndex()==1;
  target=QString::fromUtf8(obs_source_get_uuid(c));panel.refresh(true);drain();
  std::cout<<"PERFORMANCE_TEMPO_RESTORE mode="<<tm->currentIndex()<<" rate="<<tr->currentIndex()<<" bpm="<<tb->value()<<std::endl;
  tempoUi&=tm->currentIndex()==1&&tr->currentIndex()==2&&tb->value()==100;
  tz->click();tr->setCurrentIndex(1);tm->setCurrentIndex(0);tt->click();
  std::this_thread::sleep_for(500ms);tt->click();
  for(int i=0;i<12;i++){drain();render(c);std::this_thread::sleep_for(15ms);}
  panel.refresh(true);drain();
  std::cout<<"PERFORMANCE_TEMPO_TAP mode="<<tm->currentIndex()<<" bpm="<<tb->value()<<" nudge="<<get(c,"perf_tempo_nudge")<<" label="<<ts->text().toStdString()<<std::endl;
  tempoUi&=tm->currentIndex()==1&&tb->value()>105&&tb->value()<125&&get(c,"perf_tempo_nudge")==0;
  tm->setCurrentIndex(0);drain();
 }
 std::cout<<"PERFORMANCE_TEMPO_UI PASS="<<tempoUi<<std::endl;
 // Named Looks use real source settings, survive the dock target switch
 // and actual libobs source serialization, and apply to rendered pixels.
 target=QString::fromUtf8(obs_source_get_uuid(c));panel.refresh(true);drain();
 auto*name=panel.findChild<QLineEdit*>("hsNamedLookName");
 auto*list=panel.findChild<QComboBox*>("hsNamedLookList");
 auto*save=panel.findChild<QPushButton*>("hsNamedLookSave");
 auto*recall=panel.findChild<QPushButton*>("hsNamedLookRecall");
 auto*erase=panel.findChild<QPushButton*>("hsNamedLookDelete");
 auto*slot=panel.findChild<QComboBox*>("hsLookHotkeySlot");
 auto*assign=panel.findChild<QPushButton*>("hsLookHotkeyBind");
 auto*unassign=panel.findChild<QPushButton*>("hsLookHotkeyClear");
 auto*slotLabel=panel.findChild<QLabel*>("hsLookHotkeyStatus");
 bool hotkeyUi=slot&&assign&&unassign&&slotLabel;
 bool named=name&&list&&save&&recall&&erase;
 if(named){
  name->setText("Soft");save->click();drain();
  named&=list->count()==1&&list->currentText()=="Soft";
  if(hotkeyUi){
   slot->setCurrentIndex(2);assign->click();drain();
   hotkeyUi&=text(c,"perf_hotkey_3_look")=="Soft"&&text(c,"perf_hotkey_3_shader")=="shaders/tests/performance_modulation_probe.effect"&&slotLabel->text().contains("Soft");
  }
  name->setText("soft");save->click();drain();named&=list->count()==1;
  changeBase(.6);recall->click();drain();
  for(int i=0;i<10;i++){drain();render(c);std::this_thread::sleep_for(15ms);}
  int recalled=red(c);
  named&=std::abs(recalled-64)<=2&&std::abs(get(c,"param_amount")-.25)<.001;
  undo->click();drain();
  for(int i=0;i<10;i++){drain();render(c);std::this_thread::sleep_for(15ms);}
  int undone=red(c);named&=std::abs(undone-153)<=2;
  if(hotkeyUi){
   auto findKey=[&](const char*name){
    struct Lookup{obs_source_t*src;const char*name;obs_hotkey_id id=OBS_INVALID_HOTKEY_ID;} k{c,name};
    obs_enum_hotkeys([](void*data,obs_hotkey_id id,obs_hotkey_t*key){
     auto*k=static_cast<Lookup*>(data);
     if(obs_hotkey_get_registerer_type(key)==OBS_HOTKEY_REGISTERER_SOURCE&&
      obs_weak_source_references_source(static_cast<obs_weak_source_t*>(obs_hotkey_get_registerer(key)),k->src)&&
      !strcmp(obs_hotkey_get_name(key),k->name))k->id=id;
     return true;
    },&k);return k.id;
   };
   obs_hotkey_enable_callback_rerouting(true);
   auto trigger=[&](const char*name){auto k=findKey(name);if(k==OBS_INVALID_HOTKEY_ID)return false;obs_hotkey_trigger_routed_callback(k,true);obs_hotkey_trigger_routed_callback(k,false);return true;};
   auto draw=[&](int n){for(int i=0;i<n;i++){drain();render(c);std::this_thread::sleep_for(15ms);}panel.refresh(true);drain();};
   auto*keyUndo=panel.findChild<QPushButton*>("hsLookHotkeyUndo");
   auto*stop=panel.findChild<QPushButton*>("hsTimedMorphStop");
   hotkeyUi&=keyUndo&&stop&&trigger("effect.look_3_recall");
   draw(12);hotkeyUi&=std::abs(red(c)-64)<=2&&keyUndo&&keyUndo->isEnabled();
   if(keyUndo)keyUndo->click();
   draw(12);hotkeyUi&=std::abs(red(c)-153)<=2&&keyUndo&&!keyUndo->isEnabled();
   hotkeyUi&=trigger("effect.look_3_morph");
   draw(22);const int mid=red(c);
   hotkeyUi&=mid>65&&mid<151&&stop&&stop->isEnabled();
   if(stop)stop->click();draw(12);
   hotkeyUi&=std::abs(red(c)-153)<=2&&stop&&!stop->isEnabled();
   hotkeyUi&=trigger("effect.look_3_recall");draw(12);
   changeBase(.6);panel.refresh(true);drain();
   hotkeyUi&=keyUndo&&!keyUndo->isEnabled()&&std::abs(red(c)-153)<=2;
   std::cout<<"PERFORMANCE_EXTERNAL_HOTKEY mid="<<mid<<" PASS="<<hotkeyUi<<std::endl;
  }
  target=QString::fromUtf8(obs_source_get_uuid(b));
  // A stale click must not write to the newly selected instance.
  recall->click();panel.refresh(true);drain();named&=list->count()==0;
  target=QString::fromUtf8(obs_source_get_uuid(c));panel.refresh(true);drain();
  named&=list->count()==1;
  auto*saved=obs_save_source(c);
  auto*decoded=obs_data_create_from_json(obs_data_get_json(saved));
  auto*loadedSettings=obs_data_get_obj(decoded,"settings");
  auto*d=obs_source_create("hypershader_source","Reloaded named look",loadedSettings,nullptr);
  obs_data_release(loadedSettings);obs_data_release(decoded);obs_data_release(saved);
  if(d){
   obs_source_inc_showing(d);
   target=QString::fromUtf8(obs_source_get_uuid(d));
   for(int i=0;i<50;i++){drain();render(d);std::this_thread::sleep_for(15ms);}
   panel.refresh(true);drain();
   named&=list->count()==1&&list->currentText()=="Soft";
   if(hotkeyUi){
    hotkeyUi&=text(d,"perf_hotkey_3_look")=="Soft"&&slotLabel->text().contains("Soft");
    unassign->click();drain();
    hotkeyUi&=text(d,"perf_hotkey_3_look").isEmpty()&&text(c,"perf_hotkey_3_look")=="Soft";
   }
   recall->click();drain();
   for(int i=0;i<10;i++){drain();render(d);std::this_thread::sleep_for(15ms);}
   int reloaded=red(d);named&=std::abs(reloaded-64)<=2;
   erase->click();drain();named&=list->count()==0;
   target=QString::fromUtf8(obs_source_get_uuid(c));panel.refresh(true);drain();
   named&=list->count()==1; // Independent persisted copy.
   std::cout<<"PERFORMANCE_NAMED_LOOK recalled="<<recalled<<" undo="<<undone<<" reloaded="<<reloaded<<" PASS="<<named<<std::endl;
   obs_source_dec_showing(d);obs_source_remove(d);obs_source_release(d);
  }else named=false;
  erase->click();drain();named&=list->count()==0;
  if(hotkeyUi){hotkeyUi&=slotLabel->text().contains("missing Look");unassign->click();drain();hotkeyUi&=text(c,"perf_hotkey_3_look").isEmpty();}
 }
 std::cout<<"PERFORMANCE_HOTKEY_UI PASS="<<hotkeyUi<<std::endl;
 changeBase(.25);
 // The actual native overlay must animate pixels without changing saved
 // controls or publishing per-frame OBS source updates.
 auto*duration=panel.findChild<QDoubleSpinBox*>("hsTimedMorphDuration");
 auto*beatMode=panel.findChild<QCheckBox*>("hsTimedMorphBeat");
 auto*playAB=panel.findChild<QPushButton*>("hsTimedMorphAB");
 auto*playBA=panel.findChild<QPushButton*>("hsTimedMorphBA");
 auto*stop=panel.findChild<QPushButton*>("hsTimedMorphStop");
 auto*timedStatus=panel.findChild<QLabel*>("hsTimedMorphStatus");
 bool timed=duration&&beatMode&&playAB&&playBA&&stop&&timedStatus;
 int middlePixel=-1,finalPixel=-1;
 auto pump=[&](int n){for(int i=0;i<n;i++){drain();render(c);std::this_thread::sleep_for(20ms);}};
 if(timed){
  panel.refresh(true);setA->click();changeBase(.85);panel.refresh(true);setB->click();
  changeBase(.25);panel.refresh(true);
  duration->setValue(.8);beatMode->setChecked(false);
  // Drain deferred setup updates before counting the animation interval.
  pump(12);
  unsigned updatesBefore=applied.load();
  playAB->click();pump(18);middlePixel=red(c);
  auto*midRow=panel.findChild<QWidget*>("hsLive_param_amount");
  QPointer<HSLiveSlider> morphMarker=midRow?dynamic_cast<HSLiveSlider*>(midRow->findChild<QSlider*>()):nullptr;
  const bool morphOverlay=morphMarker&&morphMarker->hasLiveValue()&&
    std::abs(morphMarker->liveValue()-middlePixel/255.)<.13&&morphMarker->value()==250;
  bool midOk=morphOverlay&&stop->isEnabled()&&middlePixel>75&&middlePixel<200&&std::abs(get(c,"param_amount")-.25)<.001&&applied.load()==updatesBefore;
  std::cout<<"PERFORMANCE_MORPH_MID stop="<<stop->isEnabled()<<" pixel="<<middlePixel<<" base="<<get(c,"param_amount")<<" updates="<<(applied.load()-updatesBefore)<<" PASS="<<midOk<<std::endl;timed&=midOk;
  pump(32);finalPixel=red(c);
  const bool morphCleared=morphMarker&&!morphMarker->hasLiveValue()&&morphMarker->value()==850;
  std::cout<<"PERFORMANCE_OVERLAY_MORPH intermediate="<<morphOverlay<<" cleared="<<morphCleared<<" PASS="<<(morphOverlay&&morphCleared)<<std::endl;
  bool endOk=morphCleared&&!stop->isEnabled()&&std::abs(finalPixel-217)<=2&&std::abs(get(c,"param_amount")-.85)<.001;
  std::cout<<"PERFORMANCE_MORPH_END stop="<<stop->isEnabled()<<" pixel="<<finalPixel<<" base="<<get(c,"param_amount")<<" PASS="<<endOk<<std::endl;timed&=endOk;
  undo->click();pump(5);std::cout<<"PERFORMANCE_MORPH_UNDO red="<<red(c)<<" base="<<get(c,"param_amount")<<std::endl;timed&=std::abs(red(c)-64)<=2;
  // Reverse can be stopped without committing any intermediate values.
  playBA->click();pump(9);stop->click();pump(5);
  std::cout<<"PERFORMANCE_MORPH_STOP red="<<red(c)<<" base="<<get(c,"param_amount")<<std::endl;timed&=std::abs(red(c)-64)<=2&&std::abs(get(c,"param_amount")-.25)<.001;
  playAB->click();pump(6);changeBase(.4);pump(7);
  std::cout<<"PERFORMANCE_MORPH_EXTERNAL stop="<<stop->isEnabled()<<" red="<<red(c)<<" base="<<get(c,"param_amount")<<std::endl;timed&=!stop->isEnabled()&&std::abs(red(c)-102)<=2;
  changeBase(.25);panel.refresh(true);
  beatMode->setChecked(true);playAB->click();pump(12);
  std::cout<<"PERFORMANCE_MORPH_WAIT stop="<<stop->isEnabled()<<" red="<<red(c)<<" status="<<timedStatus->text().toStdString()<<std::endl;timed&=stop->isEnabled()&&timedStatus->text().contains("Waiting")&&std::abs(red(c)-64)<=2;
  stop->click();beatMode->setChecked(false);
 }
 std::cout<<"PERFORMANCE_TIMED_MORPH mid="<<middlePixel<<" final="<<finalPixel<<" PASS="<<timed<<std::endl;
 configure(1,"shaders/tests/performance_modulation_probe.effect");int lfo=red(c);
 panel.refresh(true);drain();pump(8);
 auto*amountRow=panel.findChild<QWidget*>("hsLive_param_amount");
 auto*baseSlider=amountRow?amountRow->findChild<QSlider*>():nullptr;
 auto*baseSpin=amountRow?amountRow->findChild<QDoubleSpinBox*>():nullptr;
 auto liveCheck=[&](double expected){
  auto*row=panel.findChild<QWidget*>("hsLive_param_amount");
  auto*slider=row?row->findChild<QSlider*>():nullptr;
  auto*live=dynamic_cast<HSLiveSlider*>(slider);
  return live&&live->hasLiveValue()&&std::abs(live->liveValue()-expected)<.015;
 };
 bool overlay=baseSlider&&baseSpin&&liveCheck(.75)&&baseSlider->value()==250&&std::abs(baseSpin->value()-.25)<.001;
 QPointer<QSlider> sameSlider=baseSlider;
 unsigned overlayBefore=applied.load();
 pump(12);overlay&=liveCheck(.75)&&sameSlider&&applied.load()==overlayBefore;
 // A genuine drag changes only the editable handle; the live marker is read-only.
 if(sameSlider){sameSlider->setSliderDown(true);sameSlider->setSliderPosition(400);pump(5);
  overlay&=sameSlider->sliderPosition()==400&&liveCheck(.75)&&std::abs(get(c,"param_amount")-.25)<.001;
  {QSignalBlocker block(sameSlider);sameSlider->setSliderPosition(250);sameSlider->setSliderDown(false);}
 }
 panel.refresh(true);drain();
 // Expiry must reflect a stopped draw, not a synthesized oscillator.
 for(int i=0;i<22;i++){drain();std::this_thread::sleep_for(20ms);}
 auto*liveSlider=dynamic_cast<HSLiveSlider*>(sameSlider.data());
 bool expired=liveSlider&&!liveSlider->hasLiveValue();
 pump(8);
 bool recovered=liveCheck(.75);
 // Verify the actual paint-only marker changes pixels, not the thumb.
 HSLiveSlider paintProbe(0,1);paintProbe.setRange(0,1000);paintProbe.setValue(250);
 paintProbe.resize(180,22);paintProbe.show();drain();
 const auto ordinary=paintProbe.grab().toImage();
 paintProbe.setLiveValue(true,.75);drain();
 const auto annotated=paintProbe.grab().toImage();
 paintProbe.setLiveValue(false);drain();
 bool painted=ordinary!=annotated&&ordinary==paintProbe.grab().toImage()&&paintProbe.value()==250;
 paintProbe.hide();
 overlay&=expired&&recovered&&painted;
 std::cout<<"PERFORMANCE_OVERLAY_LIFECYCLE expired="<<expired<<" recovered="<<recovered<<" painted="<<painted<<" PASS="<<(expired&&recovered&&painted)<<std::endl;
 std::cout<<"PERFORMANCE_OVERLAY oscillator="<<liveCheck(.75)<<" base="<<get(c,"param_amount")<<" PASS="<<overlay<<std::endl;
 configure(2,"shaders/tests/performance_modulation_probe.effect");int absentAudio=red(c);
 auto*props=obs_source_properties(c);auto*ap=obs_properties_get(props,"audio_source");bool modPicker=ap&&obs_property_visible(ap);obs_properties_destroy(props);
 auto*pcm=obs_source_create("hs_performance_pcm","Performance tone",nullptr,nullptr);
 if(!pcm)return 10;
 obs_source_inc_showing(pcm);obs_set_output_source(1,pcm);
 auto*cfg=obs_source_get_settings(c);
 obs_data_set_string(cfg,"audio_source","Performance tone");obs_data_set_bool(cfg,"enable_sound",true);
 obs_data_set_double(cfg,"perf_mod_depth",1);
 auto*extraRoutes=obs_data_array_create();auto*route=obs_data_create();
 obs_data_set_string(route,"shader","shaders/tests/performance_modulation_probe.effect");
 obs_data_set_string(route,"param","param_extra");obs_data_set_int(route,"driver",1);
 obs_data_set_double(route,"depth",.4);obs_data_set_double(route,"hz",1);
 obs_data_array_push_back(extraRoutes,route);obs_data_release(route);
 obs_data_set_array(cfg,HS_MOD_EXTRA_KEY,extraRoutes);obs_data_array_release(extraRoutes);
 apply(cfg);
 // The waveform-trigger group is native properties mirrored in Play.
 panel.refresh(true);drain();
 auto chooseScope=[&](const char*key,long long value){
  auto*cbox=panel.findChild<QComboBox*>(QString("hsLive_")+key);
  if(!cbox)return false;
  int index=cbox->findData(QVariant::fromValue(qlonglong(value)));
  if(index<0)return false;
  cbox->setCurrentIndex(index);QMetaObject::invokeMethod(cbox,"activated",Q_ARG(int,index));drain();panel.refresh(true);drain();
  return get(c,key)==value;
 };
 auto scopeNumber=[&](const char*key,int value){
  auto*row=panel.findChild<QWidget*>(QString("hsLive_")+key);
  auto*spinbox=row?row->findChild<QDoubleSpinBox*>():nullptr;
  if(!spinbox)return false;
  spinbox->setValue(value);QMetaObject::invokeMethod(spinbox,"editingFinished");drain();panel.refresh(true);drain();
  return get(c,key)==value;
 };
 auto smoothingEditor=[&](){
  auto*row=panel.findChild<QWidget*>("hsLive_audio_smoothing");
  return row?row->findChild<QDoubleSpinBox*>():nullptr;
 };
 bool smoothingUi=smoothingEditor()&&std::abs(smoothingEditor()->value()-.25)<.001;
 if(auto*editor=smoothingEditor()){
  editor->setValue(.85);QMetaObject::invokeMethod(editor,"editingFinished");drain();panel.refresh(true);drain();
  smoothingUi&=std::abs(get(c,"audio_smoothing")-.85)<.001&&smoothingEditor()&&std::abs(smoothingEditor()->value()-.85)<.001;
  if(auto*restore=smoothingEditor()){restore->setValue(.25);QMetaObject::invokeMethod(restore,"editingFinished");drain();panel.refresh(true);drain();}
  smoothingUi&=std::abs(get(c,"audio_smoothing")-.25)<.001;
 }
 std::cout<<"PERFORMANCE_SMOOTHING_UI PASS="<<smoothingUi<<std::endl;
 auto*stereoCheck=panel.findChild<QCheckBox*>("hsLive_stereo_analysis");
 auto stereoSaved=[&]{auto*d=obs_source_get_settings(c);bool v=obs_data_get_bool(d,"stereo_analysis");obs_data_release(d);return v;};
 bool stereoUi=stereoCheck&&!stereoCheck->isChecked()&&!stereoSaved();
 if(stereoCheck){stereoCheck->setChecked(true);drain();panel.refresh(true);drain();stereoUi&=stereoSaved();}
 bool scopeUi=chooseScope("scope_trigger_mode",1)&&chooseScope("scope_trigger_samples",512)&&
  scopeNumber("scope_trigger_level",10)&&scopeNumber("scope_trigger_hysteresis",3)&&chooseScope("scope_trigger_fallback",1);
 double phase=0;int pcmPeak=0;bool simultaneous=false;
 for(int i=0;i<100;i++){
  std::array<float,1024> samples{};
  for(float&x:samples){x=.85f*std::sin(phase);phase+=6.28318530718*440./48000.;}
  obs_source_audio pcmData{};pcmData.frames=samples.size();pcmData.samples_per_sec=48000;
  pcmData.speakers=SPEAKERS_STEREO;pcmData.format=AUDIO_FORMAT_FLOAT_PLANAR;pcmData.timestamp=os_gettime_ns();
  pcmData.data[0]=pcmData.data[1]=reinterpret_cast<const uint8_t*>(samples.data());
  obs_source_output_audio(pcm,&pcmData);drain();int green=-1;int r=red(c,&green);pcmPeak=std::max(pcmPeak,r);
  simultaneous|=r>baseline+8&&std::abs(green-153)<=2;
  std::this_thread::sleep_for(22ms);
 }
 calldata_t live;calldata_init(&live);bool pcmLive=proc_handler_call(obs_source_get_proc_handler(c),"hypershader_live_status",&live)&&calldata_bool(&live,"audio");calldata_free(&live);
 panel.refresh(true);drain();
 auto*scopeLabel=panel.findChild<QLabel*>("hsPerformanceSignals");
 bool stereoLive=scopeLabel&&scopeLabel->text().contains("correlation 1.00");
 stereoUi&=stereoLive;
 bool scopeLocked=scopeLabel&&scopeLabel->text().contains("Scope: locked");
 scopeUi&=scopeLocked;
 for(int i=0;i<30;i++){drain();render(c);std::this_thread::sleep_for(18ms);}
 panel.refresh(true);drain();
 bool stereoWaiting=scopeLabel&&scopeLabel->text().contains("Stereo: waiting for PCM");
 stereoUi&=stereoWaiting;
 stereoCheck=panel.findChild<QCheckBox*>("hsLive_stereo_analysis");
 if(stereoCheck){stereoCheck->setChecked(false);drain();panel.refresh(true);drain();stereoUi&=!stereoSaved();}else stereoUi=false;
 std::cout<<"PERFORMANCE_STEREO_UI live="<<stereoLive<<" waiting="<<stereoWaiting<<" PASS="<<stereoUi<<std::endl;
 bool scopeWaiting=scopeLabel&&scopeLabel->text().contains("Scope: waiting for trigger");
 scopeUi&=scopeWaiting;
 scopeUi&=chooseScope("scope_trigger_mode",0)&&chooseScope("scope_trigger_samples",1024)&&
  scopeNumber("scope_trigger_level",0)&&scopeNumber("scope_trigger_hysteresis",2)&&chooseScope("scope_trigger_fallback",0);
 std::cout<<"PERFORMANCE_SCOPE_UI locked="<<scopeLocked<<" waiting="<<scopeWaiting<<" PASS="<<scopeUi<<std::endl;
 int staleGreen=-1;int stale=red(c,&staleGreen);
 bool mixedRoutes=simultaneous&&std::abs(stale-baseline)<3&&std::abs(staleGreen-153)<=2;
 std::cout<<"PERFORMANCE_MULTI_PCM simultaneous="<<simultaneous<<" stale_red="<<stale<<" oscillator_green="<<staleGreen<<" PASS="<<mixedRoutes<<std::endl;
 cfg=obs_source_get_settings(c);extraRoutes=obs_data_array_create();
 obs_data_set_array(cfg,HS_MOD_EXTRA_KEY,extraRoutes);obs_data_array_release(extraRoutes);apply(cfg);
 bool beatTimed=false;
 if(duration&&beatMode&&playAB&&stop&&timedStatus){
  configure(0,"shaders/tests/performance_modulation_probe.effect");
  // Keep audio routing explicit; warm the actual spectral timing estimator.
  auto*cfg2=obs_source_get_settings(c);obs_data_set_string(cfg2,"audio_source","Performance tone");obs_data_set_bool(cfg2,"enable_sound",true);apply(cfg2);
  target=QString::fromUtf8(obs_source_get_uuid(c));panel.refresh(true);drain();
  duration->setValue(.5);beatMode->setChecked(true);
  int beatMid=-1,beatEnd=-1;bool waiting=false,started=false;unsigned startPacket=0;
  double bassPhase=0;
  for(unsigned i=0;i<255;i++){
   if(i==135){playAB->click();waiting=timedStatus->text().contains("Waiting")&&stop->isEnabled();}
   std::array<float,1024> samples{};
   for(float&x:samples){x=(i%23<4?.95f:0.f)*std::sin(bassPhase);bassPhase+=6.28318530718*100./48000.;}
   obs_source_audio pd{};pd.frames=samples.size();pd.samples_per_sec=48000;pd.speakers=SPEAKERS_STEREO;pd.format=AUDIO_FORMAT_FLOAT_PLANAR;pd.timestamp=os_gettime_ns();
   pd.data[0]=pd.data[1]=reinterpret_cast<const uint8_t*>(samples.data());obs_source_output_audio(pcm,&pd);
   drain();int pixel=red(c);
   if(i>135&&pixel>70&&pixel<210&&!started){started=true;startPacket=i;beatMid=pixel;}
   if(started&&pixel>=215){beatEnd=pixel;if(!stop->isEnabled())break;}
   std::this_thread::sleep_for(22ms);
  }
  beatTimed=waiting&&started&&startPacket>=138&&std::abs(beatEnd-217)<=2&&std::abs(get(c,"param_amount")-.85)<.001;
  std::cout<<"PERFORMANCE_BEAT_MORPH waiting="<<waiting<<" started="<<started<<" packet="<<startPacket<<" mid="<<beatMid<<" end="<<beatEnd<<" PASS="<<beatTimed<<std::endl;
  if(stop->isEnabled())stop->click();
  beatMode->setChecked(false);
  changeBase(.25);pump(8);
  beatTimed&=std::abs(red(c)-64)<=2;
 }
 // Calibrate a separate real native Reactive Sprite without changing
 // the previous instance or introducing a synthetic reaction driver.
 auto*reactive=make("Reaction calibration","shaders/root/source.reactive_sprite.effect");
 auto*rcfg=obs_source_get_settings(reactive);
 obs_data_set_string(rcfg,"audio_source","Performance tone");obs_data_set_bool(rcfg,"enable_sound",true);
 obs_data_set_int(rcfg,"input_mode",0);obs_data_set_double(rcfg,"param_threshold",.015);
 obs_data_set_double(rcfg,"param_transition_width",.015);
 obs_source_update(reactive,rcfg);obs_data_release(rcfg);
 target=QString::fromUtf8(obs_source_get_uuid(reactive));panel.refresh(true);drain();
 auto*reactionBox=panel.findChild<QGroupBox*>("hsReactionPreview");
 auto*reactionLabel=panel.findChild<QLabel*>("hsReactionSignal");
 auto*edges=panel.findChild<QLabel*>("hsReactionThresholds");
 auto*gate=panel.findChild<QProgressBar*>("hsReactionGate0");
 auto*reactionMeter=panel.findChild<HSReactionMeter*>("hsReactionMeter");
 double rphase=0;
 for(int i=0;i<65;i++){
  std::array<float,1024> samples{};
  for(float&v:samples){v=.85f*std::sin(rphase);rphase+=6.28318530718*440./48000.;}
  obs_source_audio pd{};pd.frames=samples.size();pd.samples_per_sec=48000;pd.speakers=SPEAKERS_STEREO;pd.format=AUDIO_FORMAT_FLOAT_PLANAR;pd.timestamp=os_gettime_ns();
  pd.data[0]=pd.data[1]=reinterpret_cast<const uint8_t*>(samples.data());obs_source_output_audio(pcm,&pd);
  drain();render(reactive);std::this_thread::sleep_for(22ms);
 }
 panel.refresh(true);drain();
 bool reactionLive=reactionBox&&reactionBox->isVisible()&&reactionLabel&&reactionLabel->text().contains("Level")&&
  !reactionLabel->text().contains("no fresh")&&edges&&edges->text().contains("A 0.015")&&gate&&gate->value()>90&&reactionMeter&&!reactionMeter->grab().isNull();
 // No source packets: gate releases and meter reports stale PCM.
 for(int i=0;i<35;i++){drain();render(reactive);std::this_thread::sleep_for(25ms);}
 panel.refresh(true);drain();
 bool reactionStale=reactionLabel&&reactionLabel->text().contains("no fresh PCM")&&gate&&gate->value()<5;
 target=QString::fromUtf8(obs_source_get_uuid(c));panel.refresh(true);drain();
 bool reactionIsolation=reactionBox&&!reactionBox->isVisible();
 bool reactionUi=reactionLive&&reactionStale&&reactionIsolation;
 std::cout<<"PERFORMANCE_REACTION_PREVIEW live="<<reactionLive<<" stale="<<reactionStale<<" isolation="<<reactionIsolation<<" PASS="<<reactionUi<<std::endl;
 obs_source_dec_showing(reactive);obs_source_remove(reactive);obs_source_release(reactive);drain();
 cfg=obs_source_get_settings(c);obs_data_set_bool(cfg,"enable_sound",false);obs_data_set_string(cfg,"audio_source","");obs_source_update(c,cfg);obs_data_release(cfg);
 obs_set_output_source(1,nullptr);obs_source_dec_showing(pcm);obs_source_remove(pcm);obs_source_release(pcm);
 configure(1,"shaders/root/other.effect");int wrong=red(c);
 bool pcmWorks=pcmPeak>baseline+8&&pcmLive&&std::abs(stale-baseline)<3;
 std::cout<<"PERFORMANCE_PCM peak="<<pcmPeak<<" baseline="<<baseline<<" stale="<<stale<<" fresh="<<pcmLive<<" PASS="<<pcmWorks<<std::endl;
 bool modulated=updateBoundary&&baseUpdates&&pcmWorks&&baseline>55&&baseline<75&&lfo>baseline+80&&std::abs(absentAudio-baseline)<3&&std::abs(wrong-baseline)<3&&get(c,"param_amount")==.25&&modPicker;
 std::cout<<"PERFORMANCE_MODULATION base="<<baseline<<" lfo="<<lfo<<" missing_audio="<<absentAudio<<" wrong_shader="<<wrong<<" audio_picker="<<modPicker<<" PASS="<<modulated<<std::endl;
 // Exercise the actual route editor, including restoration after rebuild.
 configure(1,"shaders/tests/performance_modulation_probe.effect");panel.refresh(true);pump(5);
 auto*controllerParam=panel.findChild<QComboBox*>("hsModParameter");
 auto*controllerDriver=panel.findChild<QComboBox*>("hsModDriver");
 auto*controllerChannel=panel.findChild<QSpinBox*>("hsModChannel");
 auto*controllerNumber=panel.findChild<QSpinBox*>("hsModNumber");
 auto*controllerAge=panel.findChild<QSpinBox*>("hsModDataAge");
 auto*controllerBind=panel.findChild<QPushButton*>("hsModBind");
 bool controllerUi=controllerParam&&controllerDriver&&controllerChannel&&controllerNumber&&controllerAge&&controllerBind;
 if(controllerUi){
  controllerParam->setCurrentIndex(controllerParam->findData("param_amount"));
  controllerDriver->setCurrentIndex(9);controllerChannel->setValue(3);
  controllerNumber->setValue(74);controllerAge->setValue(2000);controllerBind->click();
  pump(8);
  auto*saved=obs_source_get_settings(c);struct hs_mod_route routes[HS_MOD_MAX_ROUTES]{};
  const size_t count=hs_mod_routes_read(saved,routes);
  controllerUi&=count==1&&routes[0].driver==9&&routes[0].channel==2&&routes[0].number==74&&routes[0].data.age_ms==2000;
  obs_data_release(saved);
  panel.refresh(true);drain();
  controllerDriver=panel.findChild<QComboBox*>("hsModDriver");
  controllerChannel=panel.findChild<QSpinBox*>("hsModChannel");
  controllerNumber=panel.findChild<QSpinBox*>("hsModNumber");
  controllerAge=panel.findChild<QSpinBox*>("hsModDataAge");
  controllerUi&=controllerDriver&&controllerChannel&&controllerNumber&&controllerAge&&controllerDriver->currentIndex()==9&&controllerChannel->value()==3&&controllerNumber->value()==74&&controllerAge->value()==2000;
  if(controllerDriver){
   controllerDriver->setCurrentIndex(11);
   controllerUi&=controllerChannel&&controllerChannel->isHidden()&&controllerNumber&&!controllerNumber->isHidden();
  }
  auto*clearController=panel.findChild<QPushButton*>("hsModClear");
  if(clearController){clearController->click();pump(5);}else controllerUi=false;
  controllerUi&=std::abs(red(c)-64)<=2;
 }
 std::cout<<"PERFORMANCE_CONTROLLER_UI PASS="<<controllerUi<<std::endl;
 // The actual Play picker must discover a real native non-video control source.
 auto*bus=obs_source_create("hypershader_control_bus","MMG fixture",nullptr,nullptr);
 bool busUi=bus!=nullptr;
 if(bus){
  panel.refresh(true);drain();
  auto*driver=panel.findChild<QComboBox*>("hsModDriver");
  auto*param=panel.findChild<QComboBox*>("hsModParameter");
  auto*picker=panel.findChild<QComboBox*>("hsModControlBus");
  auto*slot=panel.findChild<QSpinBox*>("hsModBusSlot");
  auto*bind=panel.findChild<QPushButton*>("hsModBind");
  auto*age=panel.findChild<QSpinBox*>("hsModDataAge");
  auto*bridge=panel.findChild<QPushButton*>("hsMidiBridge");
  const QString busUuid=QString::fromUtf8(obs_source_get_uuid(bus));
  busUi&=driver&&param&&picker&&slot&&bind&&age&&bridge&&picker->findData(busUuid)>0;
  if(busUi){
   param->setCurrentIndex(param->findData("param_amount"));
   driver->setCurrentIndex(12);picker->setCurrentIndex(picker->findData(busUuid));
   slot->setValue(4);busUi&=age->isHidden()&&!picker->isHidden()&&!bridge->isVisible();
   bind->click();pump(8);
   auto*cfg=obs_source_get_settings(c);hs_mod_route routes[HS_MOD_MAX_ROUTES]{};
   busUi&=hs_mod_routes_read(cfg,routes)==1&&routes[0].driver==12&&routes[0].number==3&&QString::fromUtf8(routes[0].data.uuid)==busUuid;
   obs_data_release(cfg);
   auto*d=obs_data_create();obs_data_set_double(d,"value_04",.6);obs_source_update(bus,d);obs_data_release(d);
   pump(8);
   busUi&=std::abs(red(c)-153)<=2&&liveCheck(.6)&&std::abs(get(c,"param_amount")-.25)<.001;
   auto*restoredPicker=panel.findChild<QComboBox*>("hsModControlBus");
   auto*restoredSlot=panel.findChild<QSpinBox*>("hsModBusSlot");
   busUi&=restoredPicker&&restoredSlot&&restoredPicker->currentData().toString()==busUuid&&restoredSlot->value()==4;
  }
  obs_source_remove(bus);obs_source_release(bus);pump(5);
  busUi&=std::abs(red(c)-64)<=2;
  if(auto*clear=panel.findChild<QPushButton*>("hsModClear")){clear->click();pump(5);}
  else busUi=false;
 }
 panel.refresh(true);drain();
 auto*exprDriver=panel.findChild<QComboBox*>("hsModDriver");
 auto*exprParam=panel.findChild<QComboBox*>("hsModParameter");
 auto*exprPicker=panel.findChild<QComboBox*>("hsModExpression");
 auto*exprDepth=panel.findChild<QDoubleSpinBox*>("hsModDepth");
 auto*exprBind=panel.findChild<QPushButton*>("hsModBind");
 bool exprUi=exprDriver&&exprParam&&exprPicker&&exprDepth&&exprBind&&exprPicker->count()==HS_EXPR_COUNT;
 if(exprUi){
  exprParam->setCurrentIndex(exprParam->findData("param_amount"));
  exprDriver->setCurrentIndex(HS_DRIVER_EXPRESSION);
  exprPicker->setCurrentIndex(HS_EXPR_JAW_OPEN);exprDepth->setValue(50);
  exprUi&=!exprPicker->isHidden()&&!exprDepth->isHidden()&&exprPicker->currentText()=="jawOpen";
  exprBind->click();pump(8);
  auto*cfg=obs_source_get_settings(c);hs_mod_route routes[HS_MOD_MAX_ROUTES]{};
  exprUi&=hs_mod_routes_read(cfg,routes)==1&&routes[0].driver==HS_DRIVER_EXPRESSION&&routes[0].number==HS_EXPR_JAW_OPEN&&std::abs(routes[0].depth-.5)<.001;
  obs_data_release(cfg);
  auto*restored=panel.findChild<QComboBox*>("hsModExpression");
  exprUi&=restored&&restored->currentText()=="jawOpen"&&std::abs(red(c)-64)<=2;
  if(auto*clear=panel.findChild<QPushButton*>("hsModClear")){clear->click();pump(5);}else exprUi=false;
 }
 std::cout<<"PERFORMANCE_EXPRESSION_UI PASS="<<exprUi<<std::endl;
 panel.refresh(true);pump(20);panel.refresh(true);
 auto*renderStats=panel.findChild<QLabel*>("hsRenderTelemetry");
 bool renderTelemetry=renderStats&&renderStats->text().contains("CPU ")&&renderStats->text().contains("GPU ")&&renderStats->text().contains("Graph reserved")&&renderStats->text().contains("100% scale")&&renderStats->text().contains(" ms");
 std::cout<<"PERFORMANCE_RENDER_TELEMETRY PASS="<<renderTelemetry<<std::endl;
 std::cout<<"PERFORMANCE_CONTROL_BUS_UI PASS="<<busUi<<std::endl;
 // Real attached filter, same output path as the OBS preview/program.
 auto*wipeConfig=obs_data_create();
 obs_data_set_string(wipeConfig,"shader_file","shaders/tests/performance_modulation_probe.effect");
 obs_data_set_double(wipeConfig,"param_amount",.75);obs_data_set_double(wipeConfig,"speed",0);
 auto*compareFilter=obs_source_create("hypershader_filter","Compare fixture",wipeConfig,nullptr);obs_data_release(wipeConfig);
 bool compareUi=compareFilter!=nullptr;
 if(compareFilter){
  configure(0,"shaders/tests/performance_modulation_probe.effect");pump(8);
  obs_source_filter_add(c,compareFilter);
  target=QString::fromUtf8(obs_source_get_uuid(compareFilter));
  for(int i=0;i<60;i++){drain();render(c);std::this_thread::sleep_for(15ms);}
  panel.refresh(true);drain();
  auto*mode=panel.findChild<QComboBox*>("hsCompareMode");
  auto*position=panel.findChild<QSlider*>("hsComparePosition");
  compareUi&=mode&&position&&mode->isVisible()&&std::abs(red(c)-191)<=2;
  if(mode&&position){
   mode->setCurrentIndex(1);position->setValue(1000);drain();
   compareUi&=mode->currentIndex()==1&&std::abs(red(c)-64)<=2;
   position->setValue(0);drain();compareUi&=std::abs(red(c)-191)<=2;
   position->setValue(1000);panel.hide();drain();
   compareUi&=mode->currentIndex()==0&&std::abs(red(c)-191)<=2;
   panel.show();panel.refresh(true);drain();
   mode->setCurrentIndex(2);position->setValue(1000);drain();
   compareUi&=std::abs(red(c)-64)<=2;
   target=QString::fromUtf8(obs_source_get_uuid(c));panel.refresh(true);drain();
   compareUi&=mode->currentIndex()==0&&!mode->isVisible()&&std::abs(red(c)-191)<=2;
  }
  obs_source_filter_remove(c,compareFilter);obs_source_remove(compareFilter);obs_source_release(compareFilter);pump(5);
 }
 std::cout<<"PERFORMANCE_COMPARE_UI PASS="<<compareUi<<std::endl;
 // Native output limiter control and live applied/bypass status.
 target=QString::fromUtf8(obs_source_get_uuid(c));panel.refresh(true);drain();
 auto limiterEditor=[&](){
  auto*row=panel.findChild<QWidget*>("hsLive_compose_change_limit");
  return row?row->findChild<QDoubleSpinBox*>():nullptr;
 };
 bool limiterUi=limiterEditor()&&limiterEditor()->value()==0.;
 if(auto*editor=limiterEditor()){
  editor->setValue(1.);QMetaObject::invokeMethod(editor,"editingFinished");pump(12);panel.refresh(true);drain();
  auto*limiterLabel=panel.findChild<QLabel*>("hsPerformanceSignals");
  limiterUi&=get(c,"compose_change_limit")==1.&&limiterLabel&&limiterLabel->text().contains("Output limiter: active");
  if(auto*restore=limiterEditor()){restore->setValue(0.);QMetaObject::invokeMethod(restore,"editingFinished");pump(12);panel.refresh(true);drain();}
  else limiterUi=false;
  limiterUi&=get(c,"compose_change_limit")==0.&&limiterLabel&&!limiterLabel->text().contains("Output limiter:");
 }
 std::cout<<"PERFORMANCE_LIMITER_UI PASS="<<limiterUi<<std::endl;
 // Verify the native generation guard and immediate target isolation.
 configure(1,"shaders/tests/performance_modulation_probe.effect");panel.refresh(true);pump(8);
 auto*rowBefore=panel.findChild<QWidget*>("hsLive_param_amount");
 QPointer<HSLiveSlider> oldMarker=rowBefore?dynamic_cast<HSLiveSlider*>(rowBefore->findChild<QSlider*>()):nullptr;
 bool beforeSwitch=oldMarker&&oldMarker->hasLiveValue();
 hs_live_control_values badGeneration{};
 calldata_t bad;calldata_init(&bad);calldata_set_int(&bad,"generation",-1);
 calldata_set_ptr(&bad,"buffer",&badGeneration);calldata_set_int(&bad,"size",sizeof badGeneration);
 bool rejected=proc_handler_call(obs_source_get_proc_handler(c),"hypershader_live_control_values",&bad)&&!calldata_bool(&bad,"valid");calldata_free(&bad);
 target=QString::fromUtf8(obs_source_get_uuid(b));pump(6);
 bool isolated=!oldMarker||!oldMarker->hasLiveValue();
 panel.refresh(true);drain();
 bool noOldField=!panel.findChild<QWidget*>("hsLive_param_amount");
 overlay&=beforeSwitch&&rejected&&isolated&&noOldField;
 std::cout<<"PERFORMANCE_OVERLAY_TARGET before="<<beforeSwitch<<" stale_generation="<<rejected<<" isolated="<<isolated<<" switched="<<noOldField<<" PASS="<<(beforeSwitch&&rejected&&isolated&&noOldField)<<std::endl;
 signal_handler_disconnect(sourceSignals,"update",onUpdate,&applied);
 obs_source_dec_showing(c);obs_source_remove(c);obs_source_release(c);
 ok=exprUi&&reactionUi&&limiterUi&&smoothingUi&&stereoUi&&scopeUi&&tempoUi&&hotkeyUi&&compareUi&&renderTelemetry&&busUi&&controllerUi&&overlay&&mixedRoutes&&timed&&beatTimed&&named&&inPlace&&modulated&&modUi&&controls&&buttons&&locked&&edit&&middle&&undoWorks&&paused&&resumed&&disabled&&enabled&&telemetry&&switchWorks;
 std::cout<<"PERFORMANCE_PANEL controls="<<controls<<" locked="<<locked<<" edit="<<edit<<" morph="<<middle<<" undo="<<undoWorks<<" pause="<<paused<<" resume="<<resumed<<" bypass="<<(disabled&&enabled)<<" telemetry="<<telemetry<<" mod_ui="<<modUi<<" target_switch="<<switchWorks<<" PASS="<<ok<<std::endl;
 }
 obs_source_dec_showing(a);obs_source_dec_showing(b);obs_source_remove(a);obs_source_remove(b);obs_source_release(a);obs_source_release(b);drain();obs_wait_for_destroy_queue();drain();obs_shutdown();return ok?0:1;
}
