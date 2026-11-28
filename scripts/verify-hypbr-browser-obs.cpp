#include "ui/shader_performance_panel.hpp"
#include <QApplication>
#include <QTemporaryDir>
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
 if(argc!=3)return 2;QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);QApplication app(argc,argv);
 if(!obs_startup("en-US",nullptr,nullptr))return 3;
 obs_set_ui_task_handler(queue);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=128;v.base_height=v.output_height=128;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 4;
 obs_module_t*m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 5;
 auto*d=obs_data_create();obs_data_set_string(d,"shader_file","shaders/tests/material_input_probe.effect");obs_data_set_int(d,"source_width",128);obs_data_set_int(d,"source_height",128);
 auto*source=obs_source_create("hypershader_source","Material source",d,nullptr);obs_data_release(d);
 auto make=[&](const char*name){auto*s=obs_data_create();obs_data_set_string(s,"shader_file","shaders/root/filter.sight_baked_pbr.effect");auto*f=obs_source_create("hypershader_filter",name,s,nullptr);obs_data_release(s);return f;};
 auto*filter=make("Material filter");auto*peer=make("Peer filter");if(!source||!filter||!peer)return 6;
 obs_source_filter_add(source,filter);obs_source_inc_showing(source);obs_set_output_source(0,source);
 QTemporaryDir external;QDir externalDir(external.path()),bundle(QString::fromUtf8(argv[2])+"/materials/classic_red_brick");
 if(!external.isValid())return 7;
 for(const auto&name:{"material.json","albedo_delit.png","normal.png","orm.png","atlas.png"})
  if(!QFile::copy(bundle.filePath(name),externalDir.filePath(name)))return 8;
 QString target=QString::fromUtf8(obs_source_get_uuid(filter));bool ok=false;
 {
 ShaderPerformancePanel panel([&]{return target;});panel.resize(380,750);panel.show();
 auto pump=[&](int count=60){for(int i=0;i<count;i++){drain();render(source);std::this_thread::sleep_for(15ms);}panel.refresh(true);drain();};
 pump();
 auto open=[&](int mode){
  auto*b=panel.findChild<QPushButton*>("hsHypbrBrowse");if(!b||!b->isEnabled())return false;
  bool seen=false,verified=false;int ticks=0;QTimer t;t.setInterval(30);
  QObject::connect(&t,&QTimer::timeout,&panel,[&]{
   // QFileDialog may be a window-modal child rather than the app's
   // current modal widget in the isolated Qt/libobs test host.
   for(auto*w:QApplication::topLevelWidgets()){
    auto*file=qobject_cast<QFileDialog*>(w);
    if(!file||!file->isVisible())continue;
    if(++ticks>250){file->reject();return;}
    if(mode==4){
     file->setDirectory(external.path());file->selectFile("material.json");
     if(auto*edit=file->findChild<QLineEdit*>("fileNameEdit"))edit->setText(externalDir.filePath("material.json"));
     if(auto*box=file->findChild<QDialogButtonBox*>()){
      for(auto*b:box->buttons())if(box->buttonRole(b)==QDialogButtonBox::AcceptRole){
       if(b->isEnabled()){b->click();break;}
      }
     }
    }
    return;
   }
   auto*dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
   if(!dialog)return;
   auto*list=dialog->findChild<QComboBox*>("hsHypbrCatalog");
   auto*apply=dialog->findChild<QPushButton*>("hsHypbrApply");
   auto*status=dialog->findChild<QLabel*>("hsHypbrStatus");
   if(++ticks>250){dialog->reject();return;}
   if(!seen&&list&&apply&&list->count()>1){
    seen=true;
    if(mode==4){
     if(auto*open=dialog->findChild<QPushButton*>("hsHypbrOpenManifest"))open->click();
    }else{list->setCurrentIndex(1);QMetaObject::invokeMethod(list,"activated",Q_ARG(int,1));}
    if(mode==1){dialog->reject();return;}
   }
   if(seen&&apply&&apply->isEnabled()){
    verified=status&&status->text().contains("Verified atlas");
    if(mode==2){target=QString::fromUtf8(obs_source_get_uuid(peer));panel.refresh(true);}
    if(mode==3){auto*d=obs_source_get_settings(filter);obs_data_set_string(d,"channel0_file","external-change.png");obs_source_update(filter,d);obs_data_release(d);}
    apply->click();
   }
  });
  t.start();b->click();
  for(int i=0;i<600;i++){drain();std::this_thread::sleep_for(15ms);if(seen&&!QApplication::activeModalWidget())break;}
  t.stop();pump(8);
  if(mode==4)std::cout<<"HYPBR_IMPORT_TRACE seen="<<seen<<" verified="<<verified<<" ticks="<<ticks<<" actual="<<text(filter,"channel0_file").toStdString()<<" expected="<<externalDir.filePath("atlas.png").toStdString()<<std::endl;
  return seen&&(mode==1||verified);
 };
 bool canceled=open(1)&&get(filter,"channel0_type")==0;
 bool guarded=open(2)&&get(filter,"channel0_type")==0&&get(peer,"channel0_type")==0;
 target=QString::fromUtf8(obs_source_get_uuid(filter));pump(8);
 bool conflict=open(3)&&get(filter,"channel0_type")==0&&text(filter,"channel0_file")=="external-change.png";
 bool applied=open(0)&&get(filter,"channel0_type")==1&&QFileInfo(text(filter,"channel0_file")).isFile()&&get(peer,"channel0_type")==0;
 bool imported=open(4)&&text(filter,"channel0_file")==externalDir.filePath("atlas.png");
 // Assign three distinct verified bundles through the actual Play dialog.
 auto*multi=panel.findChild<QPushButton*>("hsHypbrMultiBrowse");
 bool assigned=false,packed=false;int row=0;bool requested=false;QTimer mt;mt.setInterval(30);
 QObject::connect(&mt,&QTimer::timeout,&panel,[&]{
  auto*dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
  auto*list=dialog->findChild<QComboBox*>("hsHypbrCatalog");
  auto*assign=dialog->findChild<QPushButton*>("hsHypbrApply");
  auto*build=dialog->findChild<QPushButton*>("hsHypbrBuild");
  auto*rows=dialog->findChild<QComboBox*>("hsHypbrRow");
  if(!list||!assign||!build||!rows||list->count()<4)return;
  if(row<3){
   if(!requested&&list->isEnabled()){
    rows->setCurrentIndex(row);list->setCurrentIndex(row+1);
    QMetaObject::invokeMethod(list,"activated",Q_ARG(int,row+1));requested=true;
   }else if(requested&&assign->isEnabled()){
    assign->click();
    if(!rows->itemText(row).contains("unassigned")){row++;requested=false;}
   }
  }else if(build->isEnabled()){
   assigned=true;build->click();
  }
 });
 if(multi){mt.start();multi->click();
  for(int i=0;i<600;i++){drain();std::this_thread::sleep_for(15ms);if(assigned&&!QApplication::activeModalWidget())break;}
  mt.stop();pump(12);
  QImage composed(text(filter,"channel0_file"));
  packed=assigned&&composed.size()==QSize(1542,1542)&&text(filter,"channel0_file").contains("multi-v1-");
  QDir catalog(QString::fromUtf8(argv[2])+"/materials");
  const char*names[]={"classic_red_brick","z_test_green","z_test_blue"};
  // The two z fixtures are enumerated alphabetically: blue then green.
  const char*ordered[]={names[0],names[2],names[1]};
  for(int i=0;i<3&&packed;i++){
   QImage expected(catalog.filePath(QString(ordered[i])+"/atlas.png"));
   packed=composed.copy(0,i*514,1542,514).convertToFormat(QImage::Format_RGB32)==expected.convertToFormat(QImage::Format_RGB32);
  }
 }
 pump(20);
 calldata_t cd;calldata_init(&cd);bool live=proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_live_status",&cd)&&(calldata_int(&cd,"signals")&256);calldata_free(&cd);
 // The same native input path must survive settings serialization, and
 // carry the actual image dimensions and sampled texel into a real shader.
 auto*cfg=obs_source_get_settings(filter);auto*saved=obs_data_create_from_json(obs_data_get_json(cfg));obs_data_release(cfg);
 bool persisted=saved&&obs_data_get_int(saved,"channel0_type")==1&&QString::fromUtf8(obs_data_get_string(saved,"channel0_file"))==text(filter,"channel0_file");
 if(saved)obs_data_release(saved);
 auto*settings=obs_source_get_settings(filter);obs_data_set_string(settings,"shader_file","shaders/tests/material_input_probe.effect");obs_source_update(filter,settings);obs_data_release(settings);
 pump(60);int g=-1;int r=red(source,&g);
 bool pixels=std::abs(r-191)<=2&&std::abs(g-64)<=2;
 bool hidden=panel.findChild<QPushButton*>("hsHypbrBrowse")==nullptr;
 ok=canceled&&guarded&&conflict&&applied&&imported&&packed&&live&&persisted&&pixels&&hidden;
 std::cout<<"HYPBR_UI canceled="<<canceled<<" target_guard="<<guarded<<" conflict="<<conflict<<" applied="<<applied<<" imported="<<imported<<" multi_assigned="<<assigned<<" multi_packed="<<packed<<" live="<<live<<" persisted="<<persisted<<" pixel="<<r<<","<<g<<" sampled="<<pixels<<" hidden="<<hidden<<" PASS="<<ok<<std::endl;
 }
 obs_set_output_source(0,nullptr);obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(peer);obs_source_release(source);obs_wait_for_destroy_queue();drain();obs_shutdown();return ok?0:1;
}
