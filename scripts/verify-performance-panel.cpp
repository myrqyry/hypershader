#include "ui/shader_performance_panel.hpp"
#include <QApplication>
#include <QTest>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <util/platform.h>
#include <array>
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
static int red(obs_source_t*s){
 int value=-1;obs_enter_graphics();auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(128,128,GS_RGBA);
 if(gs_texrender_begin(t,128,128)){struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
 gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
 gs_stage_texture(stage,gs_texrender_get_texture(t));uint8_t*p=nullptr;uint32_t pitch=0;if(gs_stagesurface_map(stage,&p,&pitch)){value=p[64*pitch+64*4];gs_stagesurface_unmap(stage);}}
 gs_stagesurface_destroy(stage);gs_texrender_destroy(t);obs_leave_graphics();return value;
}
static const char* audioName(void*){return "Performance PCM fixture";}
static void* audioCreate(obs_data_t*,obs_source_t*){return new int(0);}
static void audioDestroy(void*p){delete static_cast<int*>(p);}
static double get(obs_source_t*s,const char*k){auto*d=obs_source_get_settings(s);double v=obs_data_get_double(d,k);obs_data_release(d);return v;}
static QString text(obs_source_t*s,const char*k){auto*d=obs_source_get_settings(s);QString v=QString::fromUtf8(obs_data_get_string(d,k));obs_data_release(d);return v;}
int main(int argc,char**argv){
 if(argc!=4)return 2;QApplication app(argc,argv);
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
 bool lockLabel=lock->text()=="Lock"&&!lock->accessibleName().isEmpty();
 auto*slider=gain->findChild<QSlider*>();
 bool interaction=false;
 if(slider){
  QPointer<QSlider> retained=slider;
  slider->setFocus();slider->setSliderDown(true);
  auto*d=obs_source_get_settings(a);
  obs_data_set_double(d,"param_gain",before+.1);obs_source_update(a,d);obs_data_release(d);
  panel.refresh(false);drain();
  interaction=retained&&retained->isSliderDown();
  if(retained)retained->setSliderDown(false);
  d=obs_source_get_settings(a);obs_data_set_double(d,"param_gain",before);obs_source_update(a,d);obs_data_release(d);
  panel.refresh(true);drain();
  gain=panel.findChild<QWidget*>("hsLive_param_gain");spin=gain->findChild<QDoubleSpinBox*>();lock=gain->findChild<QCheckBox*>();
 }
 // Real keyboard focus and a visible combo popup must survive external
 // value changes and the ordinary polling refresh. Commit a spin edit
 // separately to check focus restoration across an intentional rebuild.
 auto external=[&](double value){
  auto*d=obs_source_get_settings(a);
  obs_data_set_double(d,"param_gain",value);obs_source_update(a,d);obs_data_release(d);
 };
 panel.activateWindow();spin->setFocus();QTest::qWait(80);
 QPointer<QDoubleSpinBox> retainedSpin=spin;
 bool focused=spin->hasFocus();
 external(before+.1);panel.refresh(false);drain();
 bool keyboard=focused&&retainedSpin&&retainedSpin->hasFocus();
 external(before);panel.refresh(true);drain();
 gain=panel.findChild<QWidget*>("hsLive_param_gain");spin=gain->findChild<QDoubleSpinBox*>();lock=gain->findChild<QCheckBox*>();
 auto*combo=panel.findChild<QComboBox*>("hsLive_audio_source");
 bool popup=false;
 if(combo){
  QPointer<QComboBox> retainedCombo=combo;
  combo->showPopup();QTest::qWait(60);
  bool shown=combo->view()->isVisible();
  external(before+.2);panel.refresh(false);drain();
  popup=shown&&retainedCombo&&retainedCombo->view()->isVisible();
  if(retainedCombo)retainedCombo->hidePopup();
 }
 external(before);panel.refresh(true);drain();
 gain=panel.findChild<QWidget*>("hsLive_param_gain");spin=gain->findChild<QDoubleSpinBox*>();lock=gain->findChild<QCheckBox*>();
 spin->setFocus();QTest::qWait(30);
 bool hadFocus=spin->hasFocus();
 const double desired=std::min(spin->maximum(),before+.3);
 spin->setValue(desired);
 QTest::keyClick(spin,Qt::Key_Return);drain();
 auto*afterRow=panel.findChild<QWidget*>("hsLive_param_gain");
 auto*afterSpin=afterRow?afterRow->findChild<QDoubleSpinBox*>():nullptr;
 bool committedFocus=hadFocus&&afterSpin&&afterSpin->hasFocus()&&std::abs(get(a,"param_gain")-desired)<.001;
 external(before);panel.refresh(true);drain();
 gain=panel.findChild<QWidget*>("hsLive_param_gain");spin=gain->findChild<QDoubleSpinBox*>();lock=gain->findChild<QCheckBox*>();
 std::cout<<"PERFORMANCE_PANEL_INTERACTION lock_label="<<lockLabel<<" active_drag="<<interaction<<" keyboard="<<keyboard<<" popup="<<popup<<" commit_focus="<<committedFocus<<std::endl;
 ok &= lockLabel&&interaction&&keyboard&&popup&&committedFocus;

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
  auto*formulaDriver=panel.findChild<QComboBox*>("hsModDriver");
  auto*expression=panel.findChild<QLineEdit*>("hsModFormula");
  auto*bind=panel.findChild<QPushButton*>("hsModBind");
  bool formulaUi=formulaDriver&&expression&&bind&&formulaDriver->count()==HS_MOD_FORMULA+1;
  if(formulaUi){
   formulaDriver->setCurrentIndex(HS_MOD_FORMULA);
   expression->setText("sqrt(-1)");
   formulaUi=expression->isVisible()&&!bind->isEnabled()&&get(a,"perf_mod_source")==1;
   expression->setText("sin(2*pi*p)^3");
   formulaUi=formulaUi&&bind->isEnabled();
   bind->click();drain();
   auto*restored=panel.findChild<QLineEdit*>("hsModFormula");
   formulaUi=formulaUi&&get(a,"perf_mod_source")==HS_MOD_FORMULA&&text(a,"perf_mod_formula")=="sin(2*pi*p)^3"&&restored&&restored->text()=="sin(2*pi*p)^3";
  }
  std::cout<<"PERFORMANCE_FORMULA_UI PASS="<<formulaUi<<std::endl;
  modUi=modUi&&formulaUi;
  auto*clear=panel.findChild<QPushButton*>("hsModClear");if(clear){clear->click();drain();modUi&=get(a,"perf_mod_source")==0;}else modUi=false;
 }
 auto*freeze=panel.findChild<QPushButton*>("hsPerformanceFreeze");freeze->click();bool paused=get(a,"speed")==0;freeze->click();bool resumed=get(a,"speed")>0;
 auto*bypass=panel.findChild<QPushButton*>("hsPerformanceBypass");bypass->click();bool disabled=!obs_source_enabled(a);bypass->click();bool enabled=obs_source_enabled(a);
 // The preceding UI-only interactions can exceed the one-second freshness window.
 drain();render(a);
 calldata_t cd;calldata_init(&cd);bool telemetry=proc_handler_call(obs_source_get_proc_handler(a),"hypershader_live_status",&cd)&&calldata_bool(&cd,"rendering");calldata_free(&cd);
 target=QString::fromUtf8(obs_source_get_uuid(b));panel.refresh(true);drain();
 bool switchWorks=!morph->isEnabled()&&get(b,"param_audio_gain")==other&&panel.findChild<QWidget*>("hsLive_param_audio_gain");
 // Real installed relighting schema, two actual filters; only selected target changes.
 auto makeLight=[&](const char*name,obs_source_t*parent){
  auto*d=obs_data_create();obs_data_set_string(d,"shader_file","shaders/root/filter.sight_relight.effect");
  obs_data_set_bool(d,"sight_use_tracking",true);obs_data_set_double(d,"param_light_x",.18);obs_data_set_double(d,"param_light_y",.22);
  auto*f=obs_source_create("hypershader_filter",name,d,nullptr);obs_data_release(d);
  if(f)obs_source_filter_add(parent,f);return f;
 };
 auto*light=makeLight("Key light A",a),*otherLight=makeLight("Key light B",b);
 bool lightPad=false;
 if(light&&otherLight){
  target=QString::fromUtf8(obs_source_get_uuid(light));settle();
  auto*pad=panel.findChild<QWidget*>("hsLightPositionPad");
  if(pad){
   // A position inside the frame maps through the off-frame -1..2 range.
   QPoint pos(qRound(pad->width()*.70),qRound(pad->height()*.35));
   const double beforeX=get(light,"param_light_x"),beforeY=get(light,"param_light_y");
   QTest::mousePress(pad,Qt::LeftButton,Qt::NoModifier,pos);
   panel.refresh(false); // periodic refresh must not replace the in-flight editor
   bool pending=get(light,"param_light_x")==beforeX&&get(light,"param_light_y")==beforeY;
   QTest::mouseRelease(pad,Qt::LeftButton,Qt::NoModifier,pos);drain();
   bool moved=get(light,"param_light_x")>1.0&&get(light,"param_light_x")<1.4&&get(light,"param_light_y")>-.15&&get(light,"param_light_y")<.25;
   bool isolated=get(otherLight,"param_light_x")==.18&&get(otherLight,"param_light_y")==.22;
   undo->click();drain();
   bool restored=std::abs(get(light,"param_light_x")-beforeX)<.001&&std::abs(get(light,"param_light_y")-beforeY)<.001;
   auto currentPad=[&]()->QWidget*{
    for(auto*w:panel.findChildren<QWidget*>("hsLightPositionPad"))if(w->isVisible())return w;
    return nullptr;
   };
   bool keyboard=false,staleDrag=false;
   if(auto*current=currentPad()){
    current->setFocus();
    QTest::keyClick(current,Qt::Key_Right,Qt::ShiftModifier);drain();
    if(auto*next=currentPad()){
     QTest::keyClick(next,Qt::Key_Down);drain();
     keyboard=std::abs(get(light,"param_light_x")-(beforeX+.1))<.001&&std::abs(get(light,"param_light_y")-(beforeY+.01))<.001;
    }
   }
   if(auto*current=currentPad()){
    const double oldX=get(light,"param_light_x"),oldY=get(light,"param_light_y");
    QPointer<QWidget> old(current);
    QPoint p(qRound(current->width()*.9),qRound(current->height()*.9));
    QTest::mousePress(current,Qt::LeftButton,Qt::NoModifier,p);
    target=QString::fromUtf8(obs_source_get_uuid(otherLight));panel.refresh(true);
    if(old)QTest::mouseRelease(old,Qt::LeftButton,Qt::NoModifier,p);
    drain();
    staleDrag=get(light,"param_light_x")==oldX&&get(light,"param_light_y")==oldY&&get(otherLight,"param_light_x")==.18&&get(otherLight,"param_light_y")==.22;
   }
   target=QString::fromUtf8(obs_source_get_uuid(light));panel.refresh(true);drain();
   // Optional peer absent, then load a wire-compatible provider and apply
   // explicit samples to the actual shader's native color settings.
   auto colorButton=[&](const QString&name)->QPushButton*{
    for(auto*w:panel.findChildren<QPushButton*>(name))if(w->isVisible())return w;
    return nullptr;
   };
   auto colorValue=[&](obs_source_t*f,const char*k){auto*d=obs_source_get_settings(f);auto v=obs_data_get_int(d,k);obs_data_release(d);return v;};
   auto oldKeyColor=colorValue(light,"param_key_color");
   auto otherKeyColor=colorValue(otherLight,"param_key_color");
   bool colorBridge=false;
   if(auto*button=colorButton("hsPicked_param_key_color")){
    button->click();drain();
    bool absent=colorValue(light,"param_key_color")==oldKeyColor;
    obs_module_t*peer=nullptr;
    if(obs_open_module(&peer,argv[3],".")==MODULE_SUCCESS&&obs_init_module(peer)){
     auto set=reinterpret_cast<void(*)(int32_t)>(os_dlsym(obs_get_module_lib(peer),"fixture_program_color"));
     if(set){
      set(-1);button->click();drain();
      bool invalid=colorValue(light,"param_key_color")==oldKeyColor;
      set(0x1264d8);
      if(auto*current=colorButton("hsPicked_param_key_color"))current->click();drain();
      bool key=colorValue(light,"param_key_color")==0xffd86412u&&colorValue(otherLight,"param_key_color")==otherKeyColor;
      set(0x56b012);
      if(auto*current=colorButton("hsPicked_param_fill_color"))current->click();drain();
      bool fill=colorValue(light,"param_fill_color")==0xff12b056u&&colorValue(light,"param_key_color")==0xffd86412u;
      set(0);
      if(auto*current=colorButton("hsPicked_param_rim_color"))current->click();drain();
      bool black=colorValue(light,"param_rim_color")==0xff000000u;
      set(0x1000000);
      if(auto*current=colorButton("hsPicked_param_rim_color"))current->click();drain();
      bool rejected=colorValue(light,"param_rim_color")==0xff000000u;
      colorBridge=absent&&invalid&&key&&fill&&black&&rejected;
      std::cout<<"LIGHT_PAD_COLOR absent="<<absent<<" invalid="<<invalid<<" key="<<key<<" fill="<<fill<<" black="<<black<<" rejected="<<rejected<<" PASS="<<colorBridge<<std::endl;
     }
    }
   }
   auto matrixFor=[](obs_source_t *src){auto *cfg=obs_source_get_settings(src);auto m=hs_mod_read(cfg);obs_data_release(cfg);return m;};
   auto *preset=panel.findChild<QComboBox*>("hsLightingRhythmSource");
   auto *bind=colorButton("hsLightingRhythmBind");
   bool rhythm=false;
   if(preset&&bind){
    auto*cfg=obs_source_get_settings(light);
    hs_mod_matrix initial{};hs_mod_route route{};
    strcpy(route.param,"param_relief");route.driver=1;route.depth=.12;route.hz=.5;
    hs_mod_upsert(&initial,&route);hs_mod_write(cfg,"shaders/root/filter.sight_relight.effect",&initial);
    obs_source_update(light,cfg);obs_data_release(cfg);panel.refresh(true);drain();
    const double key=get(light,"param_key_strength"),fill=get(light,"param_fill_strength"),rim=get(light,"param_rim_strength");
    if(auto *current=colorButton("hsLightingRhythmBind"))current->click();drain();
    auto m=matrixFor(light);
    const auto check=[&](const hs_mod_matrix &mat,const char *param,int driver,double depth){
     int i=hs_mod_find(&mat,param);return i>=0&&mat.routes[i].driver==driver&&std::abs(mat.routes[i].depth-depth)<.0001;
    };
    bool timeline=m.count==4&&check(m,"param_key_strength",11,.15)&&check(m,"param_fill_strength",15,.15)&&check(m,"param_rim_strength",12,.20)&&check(m,"param_relief",1,.12);
    bool bases=get(light,"param_key_strength")==key&&get(light,"param_fill_strength")==fill&&get(light,"param_rim_strength")==rim&&matrixFor(otherLight).count==0;
    if(auto *current=colorButton("hsLightingRhythmBind"))current->click();drain();
    bool idempotent=matrixFor(light).count==4;
    cfg=obs_source_get_settings(light);m=hs_mod_read(cfg);
    hs_mod_remove(&m,"param_key_strength");hs_mod_remove(&m,"param_fill_strength");hs_mod_remove(&m,"param_rim_strength");
    strcpy(route.param,"param_fill_strength");route.driver=1;hs_mod_upsert(&m,&route);
    hs_mod_write(cfg,"shaders/root/filter.sight_relight.effect",&m);obs_source_update(light,cfg);obs_data_release(cfg);
    panel.refresh(true);drain();
    if(auto *current=colorButton("hsLightingRhythmBind"))current->click();drain();
    m=matrixFor(light);
    bool conflict=m.count==2&&check(m,"param_fill_strength",1,.12)&&hs_mod_find(&m,"param_key_strength")<0;
    auto setMatrix=[&](const hs_mod_matrix &mat,bool sound=false){
     auto *d=obs_source_get_settings(light);
     hs_mod_write(d,"shaders/root/filter.sight_relight.effect",&mat);
     obs_data_set_bool(d,"enable_sound",sound);
     obs_data_set_string(d,"audio_source",sound?"Rhythm test tone":"");
     obs_source_update(light,d);obs_data_release(d);panel.refresh(true);drain();
    };
    auto chooseAudio=[&]{
     for(auto *w:panel.findChildren<QComboBox*>("hsLightingRhythmSource"))
      if(w->isVisible()){w->setCurrentIndex(1);return true;}
     return false;
    };
    hs_mod_matrix full{};
    for(int i=0;i<HS_MOD_MAX_ROUTES-2;++i){snprintf(route.param,sizeof route.param,"param_test_%d",i);hs_mod_upsert(&full,&route);}
    setMatrix(full);
    if(auto *current=colorButton("hsLightingRhythmBind"))current->click();drain();
    m=matrixFor(light);bool capacity=m.count==full.count&&hs_mod_find(&m,"param_key_strength")<0;
    hs_mod_matrix empty{};setMatrix(empty);
    if(chooseAudio())if(auto *current=colorButton("hsLightingRhythmBind"))current->click();drain();
    bool noAudio=matrixFor(light).count==0;
    auto *tone=obs_source_create("hs_performance_pcm","Rhythm test tone",nullptr,nullptr);
    setMatrix(empty,true);
    if(chooseAudio())if(auto *current=colorButton("hsLightingRhythmBind"))current->click();drain();
    m=matrixFor(light);
    bool pcm=m.count==3&&check(m,"param_key_strength",5,.15)&&check(m,"param_fill_strength",3,.15)&&check(m,"param_rim_strength",4,.20);
    setMatrix(empty);if(tone){obs_source_remove(tone);obs_source_release(tone);}
    rhythm=timeline&&bases&&idempotent&&conflict&&capacity&&noAudio&&pcm;
    std::cout<<"LIGHT_PAD_RHYTHM_AUDIO capacity="<<capacity<<" missing="<<noAudio<<" pcm="<<pcm<<" PASS="<<(capacity&&noAudio&&pcm)<<std::endl;
    std::cout<<"LIGHT_PAD_RHYTHM timeline="<<timeline<<" base="<<bases<<" repeat="<<idempotent<<" conflict="<<conflict<<" PASS="<<rhythm<<std::endl;
   }
   auto currentFill=[&]()->QWidget*{
    for(auto*w:panel.findChildren<QWidget*>("hsFillPositionPad"))if(w->isVisible())return w;
    return nullptr;
   };
   bool fillMode=!currentFill()&&get(light,"param_fill_mode")==0;
   auto *fillCfg=obs_source_get_settings(light);obs_data_set_int(fillCfg,"param_fill_mode",2);
   obs_source_update(light,fillCfg);obs_data_release(fillCfg);settle();
   auto visibleControl=[&](const QString &name)->QWidget*{
    for(auto*w:panel.findChildren<QWidget*>(name))if(w->isVisible())return w;
    return nullptr;
   };
   bool fillShadowUi=false;
   if(auto*row=visibleControl("hsLive_param_fill_shadow_strength")){
    auto*spin=row->findChild<QDoubleSpinBox*>();
    if(spin&&visibleControl("hsLive_param_shadow_radius")){
     spin->setValue(.65);QMetaObject::invokeMethod(spin,"editingFinished");drain();
     fillShadowUi=std::abs(get(light,"param_fill_shadow_strength")-.65)<.001&&get(light,"param_shadow_strength")==0&&get(otherLight,"param_fill_shadow_strength")==0;
    }
   }
   bool fillMove=false;
   if(auto*f=currentFill()){
    const auto keyX=get(light,"param_light_x"),keyY=get(light,"param_light_y");
    const auto oldFillX=get(light,"param_fill_x"),oldFillY=get(light,"param_fill_y");
    const QPoint p(qRound(f->width()*.70),qRound(f->height()*.35));
    QTest::mouseClick(f,Qt::LeftButton,Qt::NoModifier,p);drain();
    fillMove=get(light,"param_fill_x")>1.0&&get(light,"param_fill_x")<1.4&&get(light,"param_fill_y")>-.15&&get(light,"param_fill_y")<.25&&
       get(light,"param_light_x")==keyX&&get(light,"param_light_y")==keyY&&get(otherLight,"param_fill_mode")==0;
    undo->click();drain();
    fillMove=fillMove&&std::abs(get(light,"param_fill_x")-oldFillX)<.001&&std::abs(get(light,"param_fill_y")-oldFillY)<.001;
   }
   fillCfg=obs_source_get_settings(light);obs_data_set_int(fillCfg,"param_fill_mode",0);
   obs_source_update(light,fillCfg);obs_data_release(fillCfg);settle();
   fillMode=fillMode&&!currentFill();
   fillShadowUi=fillShadowUi&&!visibleControl("hsLive_param_fill_shadow_strength");
   std::cout<<"LIGHT_PAD_FILL_SHADOW controls="<<fillShadowUi<<" PASS="<<fillShadowUi<<std::endl;
   std::cout<<"LIGHT_PAD_FILL mode="<<fillMode<<" independent="<<fillMove<<" PASS="<<(fillMode&&fillMove)<<std::endl;
   target=QString::fromUtf8(obs_source_get_uuid(b));panel.refresh(true);drain();
   lightPad=rhythm&&colorBridge&&fillShadowUi&&fillMode&&fillMove&&pending&&moved&&isolated&&restored&&keyboard&&staleDrag&&!currentPad();
   std::cout<<"LIGHT_PAD_EXTRA keyboard="<<keyboard<<" stale_drag="<<staleDrag<<std::endl;
   std::cout<<"LIGHT_PAD pending="<<pending<<" moved="<<moved<<" isolated="<<isolated<<" undo="<<restored<<" PASS="<<lightPad<<std::endl;
  }
  obs_source_filter_remove(a,light);obs_source_filter_remove(b,otherLight);
 }
 if(light)obs_source_release(light);if(otherLight)obs_source_release(otherLight);
 // Actual plugin draw: modulated float must differ from saved base; stale
 // PCM and wrong shader identity must preserve the unmodulated value.
 auto*c=make("Modulation fixture","shaders/tests/performance_modulation_probe.effect");
 auto configure=[&](int mode,const char*path){auto*s=obs_source_get_settings(c);
 obs_data_set_double(s,"speed",0);obs_data_set_double(s,"param_amount",.25);
 obs_data_set_string(s,"perf_mod_shader",path);obs_data_set_string(s,"perf_mod_param","param_amount");
 obs_data_set_int(s,"perf_mod_source",mode);obs_data_set_double(s,"perf_mod_depth",.5);obs_data_set_double(s,"perf_mod_hz",1);
 obs_source_update(c,s);obs_data_release(s);};
 configure(0,"shaders/tests/performance_modulation_probe.effect");
 for(int i=0;i<65;i++){drain();render(c);std::this_thread::sleep_for(15ms);}
 int baseline=red(c);
 configure(1,"shaders/tests/performance_modulation_probe.effect");int lfo=red(c);
 configure(2,"shaders/tests/performance_modulation_probe.effect");int absentAudio=red(c);
 auto*props=obs_source_properties(c);auto*ap=obs_properties_get(props,"audio_source");bool modPicker=ap&&obs_property_visible(ap);obs_properties_destroy(props);
 auto*pcm=obs_source_create("hs_performance_pcm","Performance tone",nullptr,nullptr);
 if(!pcm)return 10;
 obs_source_inc_showing(pcm);obs_set_output_source(1,pcm);
 auto*cfg=obs_source_get_settings(c);
 obs_data_set_string(cfg,"audio_source","Performance tone");obs_data_set_bool(cfg,"enable_sound",true);
 obs_data_set_double(cfg,"perf_mod_depth",1);obs_source_update(c,cfg);obs_data_release(cfg);
 double phase=0;int pcmPeak=0;
 for(int i=0;i<100;i++){
  std::array<float,1024> samples{};
  for(float&x:samples){x=.85f*std::sin(phase);phase+=6.28318530718*440./48000.;}
  obs_source_audio pcmData{};pcmData.frames=samples.size();pcmData.samples_per_sec=48000;
  pcmData.speakers=SPEAKERS_STEREO;pcmData.format=AUDIO_FORMAT_FLOAT_PLANAR;pcmData.timestamp=os_gettime_ns();
  pcmData.data[0]=pcmData.data[1]=reinterpret_cast<const uint8_t*>(samples.data());
  obs_source_output_audio(pcm,&pcmData);drain();pcmPeak=std::max(pcmPeak,red(c));std::this_thread::sleep_for(22ms);
 }
 calldata_t live;calldata_init(&live);bool pcmLive=proc_handler_call(obs_source_get_proc_handler(c),"hypershader_live_status",&live)&&calldata_bool(&live,"audio");calldata_free(&live);
 for(int i=0;i<30;i++){drain();render(c);std::this_thread::sleep_for(18ms);}
 int stale=red(c);
 cfg=obs_source_get_settings(c);obs_data_set_bool(cfg,"enable_sound",false);obs_data_set_string(cfg,"audio_source","");obs_source_update(c,cfg);obs_data_release(cfg);
 obs_set_output_source(1,nullptr);obs_source_dec_showing(pcm);obs_source_remove(pcm);obs_source_release(pcm);
 // Constant custom formula must survive save/reload and change real pixels.
 auto formula=[&](const char*text){
  auto*settings=obs_source_get_settings(c);
  obs_data_set_string(settings,"perf_mod_formula",text);
  obs_source_update(c,settings);obs_data_release(settings);
  for(int i=0;i<25;++i){drain();render(c);std::this_thread::sleep_for(8ms);}
  return red(c);
 };
 configure(19,"shaders/tests/performance_modulation_probe.effect");
 int custom=formula("0.5"), invalidFormula=formula("sqrt(-1)"), negative=formula("-0.25");
 bool formulaOk=std::abs(custom-128)<=3&&std::abs(invalidFormula-baseline)<=3&&std::abs(negative-32)<=3;
 std::cout<<"PERFORMANCE_FORMULA custom="<<custom<<" invalid="<<invalidFormula<<" negative="<<negative<<" PASS="<<formulaOk<<std::endl;
 ok=ok&&formulaOk;
 configure(1,"shaders/root/other.effect");int wrong=red(c);
 bool pcmWorks=pcmPeak>baseline+8&&pcmLive&&std::abs(stale-baseline)<3;
 std::cout<<"PERFORMANCE_PCM peak="<<pcmPeak<<" baseline="<<baseline<<" stale="<<stale<<" fresh="<<pcmLive<<" PASS="<<pcmWorks<<std::endl;
 bool modulated=pcmWorks&&baseline>55&&baseline<75&&lfo>baseline+80&&std::abs(absentAudio-baseline)<3&&std::abs(wrong-baseline)<3&&get(c,"param_amount")==.25&&modPicker;
 std::cout<<"PERFORMANCE_MODULATION base="<<baseline<<" lfo="<<lfo<<" missing_audio="<<absentAudio<<" wrong_shader="<<wrong<<" audio_picker="<<modPicker<<" PASS="<<modulated<<std::endl;
 obs_source_dec_showing(c);obs_source_remove(c);obs_source_release(c);
 ok=ok&&lightPad&&modulated&&modUi&&controls&&buttons&&locked&&edit&&middle&&undoWorks&&paused&&resumed&&disabled&&enabled&&telemetry&&switchWorks;
 std::cout<<"PERFORMANCE_PANEL controls="<<controls<<" locked="<<locked<<" edit="<<edit<<" morph="<<middle<<" undo="<<undoWorks<<" pause="<<paused<<" resume="<<resumed<<" bypass="<<(disabled&&enabled)<<" telemetry="<<telemetry<<" mod_ui="<<modUi<<" target_switch="<<switchWorks<<" PASS="<<ok<<std::endl;
 }
 obs_source_dec_showing(a);obs_source_dec_showing(b);obs_source_remove(a);obs_source_remove(b);obs_source_release(a);obs_source_release(b);drain();obs_wait_for_destroy_queue();drain();obs_shutdown();return ok?0:1;
}
