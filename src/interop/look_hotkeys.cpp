#include <obs-module.h>
#include <util/platform.h>
#include "ui/shader_named_looks.hpp"
#include "shader/morph-clock.h"
#include <QCoreApplication>
#include <QTimer>
#include <QThread>
#ifdef HS_LOOK_HOTKEYS_FRONTEND
#include <obs-frontend-api.h>
#endif
#include <QQueue>
#include <mutex>
#include <memory>
#include <vector>
namespace {
using Source=std::unique_ptr<obs_source_t,decltype(&obs_source_release)>;
using Weak=std::unique_ptr<obs_weak_source_t,decltype(&obs_weak_source_release)>;
using Data=std::unique_ptr<obs_data_t,decltype(&obs_data_release)>;
struct Event{obs_weak_source_t*source;uint64_t generation;unsigned slot;bool morph;uint64_t time;};
struct Morph{
 Weak weak{nullptr,obs_weak_source_release};QString path;long long revision=0;uint64_t generation=0,token=0;
 QVector<HSPerformanceField> fields;HSLook initial,end;
};
std::mutex mutex;
QTimer*timer=nullptr;
bool accepting=false;
#ifdef HS_LOOK_HOTKEYS_FRONTEND
bool registered=false;
#endif
QQueue<Event> queue;
std::vector<Morph> active;
struct Undo {Weak weak{nullptr,obs_weak_source_release};QString path;long long revision=0;uint64_t generation=0;QVector<HSPerformanceField> fields;HSLook before,after;};
std::vector<Undo> undo;
void stopCurrent(obs_source_t*s){
 calldata_t cd;calldata_init(&cd);calldata_set_bool(&cd,"cancel",true);
 proc_handler_call(obs_source_get_proc_handler(s),"hypershader_morph_current",&cd);calldata_free(&cd);
}
void remember(obs_source_t*s,const QString&path,long long rev,uint64_t gen,const QVector<HSPerformanceField>&fields,const HSLook&before,const HSLook&after){
 auto*w=obs_source_get_weak_source(s);
 undo.erase(std::remove_if(undo.begin(),undo.end(),[&](const auto&u){return u.weak.get()==w||obs_weak_source_expired(u.weak.get());}),undo.end());
 if(undo.size()>=32)undo.erase(undo.begin());
 Undo u;u.weak.reset(w);u.path=path;u.revision=rev;u.generation=gen;u.fields=fields;u.before=before;u.after=after;
 undo.push_back(std::move(u));
}
QString str(obs_data_t*s,const char*k){return QString::fromUtf8(obs_data_get_string(s,k));}
uint64_t generation(obs_source_t*s){
 calldata_t cd;calldata_init(&cd);
 auto n=proc_handler_call(obs_source_get_proc_handler(s),"hypershader_hotkey_generation",&cd)?uint64_t(calldata_int(&cd,"generation")):0;
 calldata_free(&cd);return n;
}
bool identity(obs_source_t*src,obs_data_t*s,QString path,long long revision,uint64_t gen){
 if(!src||obs_source_removed(src)||!obs_source_enabled(src)||!gen||generation(src)!=gen)return false;
 Data p(obs_source_get_private_settings(src),obs_data_release);
 return !path.isEmpty()&&str(s,"shader_file")==path&&str(p.get(),"hypershader_live_path")==path&&
  str(p.get(),"hypershader_live_state")=="ready"&&obs_data_get_int(p.get(),"hypershader_live_revision")==revision;
}
QVector<HSPerformanceField> schema(obs_source_t*s){
 std::unique_ptr<obs_properties_t,decltype(&obs_properties_destroy)> p(obs_source_properties(s),obs_properties_destroy);
 return hsPerformanceFields(p.get());
}
int status(obs_source_t*s,uint64_t token,bool cancel=false,bool finish=false){
 calldata_t cd;calldata_init(&cd);calldata_set_int(&cd,"token",token);calldata_set_bool(&cd,"cancel",cancel);calldata_set_bool(&cd,"finish",finish);
 int state=proc_handler_call(obs_source_get_proc_handler(s),"hypershader_morph_status",&cd)?int(calldata_int(&cd,"state")):HS_MORPH_CANCELLED;
 calldata_free(&cd);return state;
}
bool sameFields(const QVector<HSPerformanceField>&a,const QVector<HSPerformanceField>&b){
 for(const auto&f:a)if(std::none_of(b.begin(),b.end(),[&](const auto&g){return f.key==g.key&&f.min==g.min&&f.max==g.max&&f.step==g.step;}))return false;
 return true;
}
void poll(){
 for(auto it=active.begin();it!=active.end();){
  auto&m=*it;Source src(obs_weak_source_get_source(m.weak.get()),obs_source_release);
  if(src){
   Data s(obs_source_get_settings(src.get()),obs_data_release);
   if(identity(src.get(),s.get(),m.path,m.revision,m.generation)&&hsCaptureLook(m.fields,s.get())==m.initial){
    const int state=status(src.get(),m.token);
    if(state==HS_MORPH_RUNNING||state==HS_MORPH_WAITING){++it;continue;}
    if(state==HS_MORPH_DONE&&sameFields(m.fields,schema(src.get()))&&
       identity(src.get(),s.get(),m.path,m.revision,m.generation)&&hsCaptureLook(m.fields,s.get())==m.initial&&
       status(src.get(),m.token,false,true)==HS_MORPH_DONE){
     remember(src.get(),m.path,m.revision,m.generation,m.fields,m.initial,m.end);
     hsWriteLook(m.fields,s.get(),m.end);obs_source_update(src.get(),s.get());
     it=active.erase(it);continue;
    }
   }
   status(src.get(),m.token,true);
  }
  it=active.erase(it);
 }
}
bool undoLook(obs_source_t*src,bool apply){
 if(!src||obs_source_removed(src)||!obs_source_enabled(src))return false;
 Weak weak(obs_source_get_weak_source(src),obs_weak_source_release);
 auto u=std::find_if(undo.begin(),undo.end(),[&](const auto&v){return v.weak.get()==weak.get();});
 if(u==undo.end())return false;
 Data s(obs_source_get_settings(src),obs_data_release);
 if(!identity(src,s.get(),u->path,u->revision,u->generation)||hsCaptureLook(u->fields,s.get())!=u->after){
  undo.erase(u);return false;
 }
 if(!apply)return true;
 if(!sameFields(u->fields,schema(src))||!identity(src,s.get(),u->path,u->revision,u->generation)){undo.erase(u);return false;}
 stopCurrent(src);hsWriteLook(u->fields,s.get(),u->before);obs_source_update(src,s.get());undo.erase(u);return true;
}
void run(Event e){
 Weak weak(e.source,obs_weak_source_release);
 Source src(obs_weak_source_get_source(weak.get()),obs_source_release);
 if(!src||obs_source_removed(src.get())||os_gettime_ns()-e.time>UINT64_C(1000000000))return;
 if(e.slot==5){stopCurrent(src.get());return;}
 Data s(obs_source_get_settings(src.get()),obs_data_release),p(obs_source_get_private_settings(src.get()),obs_data_release);
 const auto path=str(s.get(),"shader_file");const auto rev=obs_data_get_int(p.get(),"hypershader_live_revision");
 if(!identity(src.get(),s.get(),path,rev,e.generation))return;
 if(e.slot==6){undoLook(src.get(),true);return;}
 const auto prefix=QString("perf_hotkey_%1_").arg(e.slot).toUtf8();
 if(str(s.get(),(prefix+"shader").constData())!=path)return;
 const auto name=str(s.get(),(prefix+"look").constData());
 if(name.isEmpty()||name.size()>80)return;
 const auto fields=schema(src.get());
 if(fields.size()>256||!identity(src.get(),s.get(),path,rev,e.generation))return;
 auto end=hsNamedLook(s.get(),path,name,fields);
 if(end.isEmpty())return;
 auto existing=std::find_if(active.begin(),active.end(),[&](const auto&m){return m.weak.get()==weak.get();});
 if(existing!=active.end()){status(src.get(),existing->token,true);active.erase(existing);}
 if(!e.morph){
  stopCurrent(src.get());
  QVector<HSPerformanceField> changed;
  for(const auto&f:fields)if(end.contains(f.key))changed.push_back(f);
  remember(src.get(),path,rev,e.generation,changed,hsCaptureLook(changed,s.get()),end);
  hsWriteLook(fields,s.get(),end);obs_source_update(src.get(),s.get());return;
 }
 if(active.size()>=8)return;
 double seconds=obs_data_get_double(s.get(),(prefix+"seconds").constData());
 if(!std::isfinite(seconds)||seconds<.1||seconds>60)return;
 const bool beat=obs_data_get_bool(s.get(),(prefix+"beat").constData());
 Morph m;m.weak=std::move(weak);m.path=path;m.revision=rev;m.generation=e.generation;m.end=end;
 QJsonObject pairs;auto origin=hsCaptureLook(fields,s.get());
 for(const auto&f:fields)if(end.contains(f.key)&&origin.contains(f.key)){
  m.fields.push_back(f);pairs.insert(f.key,QJsonObject{{"a",origin[f.key]},{"b",end[f.key]}});
 }
 if(pairs.isEmpty())return;
 m.initial=hsCaptureLook(m.fields,s.get());
 auto raw=QJsonDocument(pairs).toJson(QJsonDocument::Compact);
 calldata_t cd;calldata_init(&cd);calldata_set_string(&cd,"values",raw.constData());calldata_set_string(&cd,"path",path.toUtf8().constData());
 calldata_set_int(&cd,"revision",rev);calldata_set_float(&cd,"seconds",seconds);calldata_set_bool(&cd,"beat",beat);
 if(proc_handler_call(obs_source_get_proc_handler(src.get()),"hypershader_morph_start",&cd))m.token=calldata_int(&cd,"token");
 calldata_free(&cd);if(m.token)active.push_back(std::move(m));
}
void tick(){
 Event e{};bool has=false;
 {std::lock_guard<std::mutex> lock(mutex);
  if(!queue.isEmpty()){e=queue.dequeue();has=true;}
  else if(active.empty()&&timer)timer->stop();}
 if(has)run(e);
 poll();
}
#ifdef HS_LOOK_HOTKEYS_FRONTEND
void frontendEvent(enum obs_frontend_event event,void*){
 if(event==OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED){
  std::lock_guard<std::mutex> lock(mutex);accepting=timer!=nullptr;return;
 }
 if(event!=OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING&&event!=OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN&&event!=OBS_FRONTEND_EVENT_EXIT)return;
 {std::lock_guard<std::mutex> lock(mutex);accepting=false;
  if(timer)timer->stop();
  while(!queue.isEmpty())obs_weak_source_release(queue.dequeue().source);
 }
 for(auto&m:active){Source src(obs_weak_source_get_source(m.weak.get()),obs_source_release);if(src)status(src.get(),m.token,true);}
 active.clear();undo.clear();
 if(event==OBS_FRONTEND_EVENT_EXIT)registered=false;
}
#endif

}
extern "C" void hs_look_hotkeys_init(){
 if(!QCoreApplication::instance()||QThread::currentThread()!=QCoreApplication::instance()->thread())return;
 std::lock_guard<std::mutex> lock(mutex);
 if(timer)return;
 timer=new QTimer;timer->setInterval(25);QObject::connect(timer,&QTimer::timeout,timer,[]{tick();});active.reserve(8);accepting=true;
#ifdef HS_LOOK_HOTKEYS_FRONTEND
 obs_frontend_add_event_callback(frontendEvent,nullptr);registered=true;
#endif
}
extern "C" void hs_look_hotkeys_free(){
#ifdef HS_LOOK_HOTKEYS_FRONTEND
 if(registered){obs_frontend_remove_event_callback(frontendEvent,nullptr);registered=false;}
#endif
 {std::lock_guard<std::mutex> lock(mutex);
  accepting=false;
  if(timer){timer->stop();delete timer;timer=nullptr;}
  while(!queue.isEmpty())obs_weak_source_release(queue.dequeue().source);
 }
 active.clear();undo.clear();
}
extern "C" bool hs_look_hotkeys_enqueue(obs_source_t*source,uint64_t gen,unsigned slot,bool morph){
 if(!source||(!gen&&slot!=5)||slot<1||slot>6)return false;
 std::lock_guard<std::mutex> lock(mutex);
 if(!accepting||!timer||queue.size()>=32)return false;
 if(queue.isEmpty()&&!QMetaObject::invokeMethod(timer,[clock=timer]{if(!clock->isActive())clock->start();},Qt::QueuedConnection))return false;
 queue.enqueue({obs_source_get_weak_source(source),gen,slot,morph,os_gettime_ns()});return true;
}

extern "C" bool hs_look_hotkeys_undo(obs_source_t*src,bool apply){
 if(!QCoreApplication::instance()||QThread::currentThread()!=QCoreApplication::instance()->thread())return false;
 return undoLook(src,apply);
}
