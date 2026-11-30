#include <obs-module.h>
#if defined(HS_ENABLE_WEBSOCKET_VENDOR) && __has_include(<obs-websocket-api.h>)
#include <obs-websocket-api.h>
#include <obs-frontend-api.h>
#include "ui/shader_named_looks.hpp"
#include "ui/shader_modulation_model.hpp"
#include "shader/morph-clock.h"
#include <QCoreApplication>
#include <QTimer>
#include <QQueue>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QThread>
#include <mutex>
#include <memory>
#include <vector>
#include <limits>

namespace {
using Source=std::unique_ptr<obs_source_t,decltype(&obs_source_release)>;
using Data=std::unique_ptr<obs_data_t,decltype(&obs_data_release)>;
using Props=std::unique_ptr<obs_properties_t,decltype(&obs_properties_destroy)>;
constexpr int MaxPending=32,MaxResults=128,MaxMorphs=8,MaxRequestBytes=128*1024,MaxResultBytes=256*1024;
const QStringList operations={"ListInstances","GetState","SetControls","SaveLook","RecallLook","DeleteLook",
                             "SetModulation","MorphLooks","StopMorph","ResetHistory","SetEnabled"};
struct Job {QString id;QJsonObject request;};
struct Morph {
 QString id,uuid,path;long long revision=0;quint64 token=0;
 QVector<HSPerformanceField> fields;
 HSLook initial,end;
};
std::mutex mutex;
QQueue<Job> queue;
QMap<QString,QJsonObject> results;
QQueue<QString> completed;
std::vector<Morph> morphs; // UI thread only
quint64 serial=0;
int pending=0;
bool accepting=false;
QTimer *timer=nullptr;
obs_websocket_vendor vendor=nullptr;
bool frontendRegistered=false;

QJsonObject success(QJsonObject data={}){
 data.insert("ok",true);return data;
}
QJsonObject failure(const char *code){return {{"ok",false},{"error",QString::fromLatin1(code)}};}
void reply(obs_data_t*out,const QJsonObject&body){
 auto raw=QJsonDocument(body).toJson(QJsonDocument::Compact);
 Data decoded(obs_data_create_from_json(raw.constData()),obs_data_release);
 if(decoded)obs_data_apply(out,decoded.get());
}
bool isHyper(obs_source_t *src){
 if(!src||obs_source_removed(src))return false;
 const char *id=obs_source_get_id(src);
 return id&&(!strcmp(id,"hypershader_source")||!strcmp(id,"hypershader_filter")||!strcmp(id,"hypershader_transition"));
}
QString str(obs_data_t *s,const char *key){return QString::fromUtf8(obs_data_get_string(s,key));}
bool exactInt(const QJsonValue&v,long long lo,long long hi){
 if(!v.isDouble())return false;
 const double x=v.toDouble();
 return std::isfinite(x)&&x>=double(lo)&&x<=double(hi)&&std::floor(x)==x;
}
bool number(const QJsonValue&v,double lo,double hi){
 return v.isDouble()&&std::isfinite(v.toDouble())&&v.toDouble()>=lo&&v.toDouble()<=hi;
}
bool boundedString(const QJsonValue&v,int max){
 return v.isString()&&!v.toString().isEmpty()&&v.toString().size()<=max&&!v.toString().contains(QChar(0));
}
bool ready(obs_data_t*s,obs_data_t*p){
 return !str(s,"shader_file").isEmpty()&&str(s,"shader_file")==str(p,"hypershader_live_path")&&
        str(p,"hypershader_live_state")=="ready";
}
bool identity(obs_source_t*src,obs_data_t*s,const QString&path,long long revision){
 if(!isHyper(src))return false;
 Data p(obs_source_get_private_settings(src),obs_data_release);
 return ready(s,p.get())&&str(s,"shader_file")==path&&obs_data_get_int(p.get(),"hypershader_live_revision")==revision;
}
QJsonObject describe(obs_source_t*src,obs_data_t*s,obs_data_t*p){
 return {{"sourceUuid",QString::fromUtf8(obs_source_get_uuid(src))},
         {"name",QString::fromUtf8(obs_source_get_name(src))},
         {"kind",QString::fromUtf8(obs_source_get_id(src))},
         {"shaderPath",str(s,"shader_file")},{"revision",double(obs_data_get_int(p,"hypershader_live_revision"))},
         {"ready",ready(s,p)},{"enabled",obs_source_enabled(src)}};
}
QJsonObject listInstances(){
 struct List {std::vector<Source> sources;bool truncated=false;} list;
 obs_enum_all_sources([](void *opaque,obs_source_t*src){
  auto&l=*static_cast<List*>(opaque);
  if(!isHyper(src))return true;
  if(l.sources.size()>=256){l.truncated=true;return false;}
  if(auto*ref=obs_source_get_ref(src))l.sources.emplace_back(ref,obs_source_release);
  return true;
 },&list);
 QJsonArray entries;
 for(auto&src:list.sources)if(isHyper(src.get())){
  Data s(obs_source_get_settings(src.get()),obs_data_release),p(obs_source_get_private_settings(src.get()),obs_data_release);
  entries.append(describe(src.get(),s.get(),p.get()));
 }
 return success({{"instances",entries},{"truncated",list.truncated}});
}
QVector<HSPerformanceField> schema(obs_source_t*src){
 Props props(obs_source_properties(src),obs_properties_destroy);
 return hsPerformanceFields(props.get());
}
bool sameFields(const QVector<HSPerformanceField>&old,const QVector<HSPerformanceField>&current){
 for(const auto&f:old){
  const auto it=std::find_if(current.begin(),current.end(),[&](const auto&g){
   return f.key==g.key&&f.min==g.min&&f.max==g.max&&f.step==g.step;
  });
  if(it==current.end())return false;
 }
 return true;
}
QJsonObject getState(obs_source_t*src,obs_data_t*s,obs_data_t*p){
 auto result=describe(src,s,p);
 QJsonArray controls,looks,modulation;
 if(ready(s,p)){
  for(const auto&f:schema(src)){
   if(controls.size()>=256)break;
   controls.append(QJsonObject{{"key",f.key},{"min",f.min},{"max",f.max},{"step",f.step},
                    {"value",hsBound(f,obs_data_get_double(s,f.key.toUtf8().constData()))}});
  }
  QJsonArray stored;
  result.insert("looksValid",hsNamedLookRead(s,stored));
  for(const auto&name:hsNamedLookNames(s,str(s,"shader_file")))looks.append(QJsonObject{{"name",name}});
  struct hs_mod_route routes[HS_MOD_MAX_ROUTES]{};
  const auto n=hs_mod_routes_read(s,routes);
  for(size_t i=0;i<n;i++){
   const auto&r=routes[i];
   modulation.append(QJsonObject{{"key",QString::fromUtf8(r.param)},{"driver",r.driver},
    {"depth",double(r.depth)},{"hz",double(r.hz)},{"providerUuid",QString::fromUtf8(r.data.uuid)},{"ageMs",r.data.age_ms},{"channel",int(r.channel)+1},{"number",int(r.number)}});
  }
 }
 calldata_t cd;calldata_init(&cd);
 if(proc_handler_call(obs_source_get_proc_handler(src),"hypershader_live_status",&cd)){
  result.insert("rendering",calldata_bool(&cd,"rendering"));
  result.insert("audio",calldata_bool(&cd,"audio"));
 }
 calldata_free(&cd);
 calldata_init(&cd);
 if(proc_handler_call(obs_source_get_proc_handler(src),"hypershader_render_telemetry",&cd)){
  QJsonObject telemetry{
   {"cpuValid",calldata_bool(&cd,"cpu_valid")},{"gpuValid",calldata_bool(&cd,"gpu_valid")},
   {"graphReservedBytes",double(calldata_int(&cd,"graph_reserved_bytes"))},
   {"graphTotalBytes",double(calldata_int(&cd,"graph_total_bytes"))},
   {"graphBudgetBytes",double(calldata_int(&cd,"graph_budget_bytes"))},
   {"renderScale",int(calldata_int(&cd,"render_scale"))},{"graphRejection",int(calldata_int(&cd,"graph_rejection"))}};
  if(calldata_bool(&cd,"cpu_valid"))telemetry.insert("cpuMs",calldata_float(&cd,"cpu_ms"));
  if(calldata_bool(&cd,"gpu_valid"))telemetry.insert("gpuMs",calldata_float(&cd,"gpu_ms"));
  result.insert("telemetry",telemetry);
 }
 calldata_free(&cd);
 result.insert("controls",controls);result.insert("looks",looks);result.insert("modulation",modulation);
 return success(result);
}
void finish(const QString&id,QJsonObject body){
 if(QJsonDocument(body).toJson(QJsonDocument::Compact).size()>MaxResultBytes)
  body=failure("result_too_large");
 std::lock_guard<std::mutex> lock(mutex);
 auto it=results.find(id);
 if(it==results.end()||it->value("done").toBool())return;
 body.insert("done",true);body.insert("ticket",id);
 *it=std::move(body);--pending;completed.enqueue(id);
 while(completed.size()>MaxResults)results.remove(completed.dequeue());
}
int morphCall(obs_source_t*src,quint64 token,bool cancel,bool complete,double*progress=nullptr){
 calldata_t cd;calldata_init(&cd);
 calldata_set_int(&cd,"token",static_cast<long long>(token));
 calldata_set_bool(&cd,"cancel",cancel);calldata_set_bool(&cd,"finish",complete);
 const bool called=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_morph_status",&cd);
 int state=called?int(calldata_int(&cd,"state")):HS_MORPH_CANCELLED;
 if(progress)*progress=called?calldata_float(&cd,"progress"):0;
 calldata_free(&cd);return state;
}
bool stopCurrent(obs_source_t*src){
 calldata_t cd;calldata_init(&cd);calldata_set_bool(&cd,"cancel",true);
 bool called=proc_handler_call(obs_source_get_proc_handler(src),"hypershader_morph_current",&cd);
 bool stopped=called&&calldata_bool(&cd,"stopped");calldata_free(&cd);return stopped;
}
void pollMorphs(){
 for(auto it=morphs.begin();it!=morphs.end();){
  auto&m=*it;
  Source src(obs_get_source_by_uuid(m.uuid.toUtf8().constData()),obs_source_release);
  QJsonObject result;
  if(!isHyper(src.get()))result=failure("source_removed");
  else{
   Data s(obs_source_get_settings(src.get()),obs_data_release);
   if(!identity(src.get(),s.get(),m.path,m.revision)||!obs_source_enabled(src.get())||hsCaptureLook(m.fields,s.get())!=m.initial){
    morphCall(src.get(),m.token,true,false);result=failure("morph_cancelled");
   }else{
    double progress=0;
    const int state=morphCall(src.get(),m.token,false,false,&progress);
    if(state==HS_MORPH_WAITING||state==HS_MORPH_RUNNING){
     std::lock_guard<std::mutex> lock(mutex);
     auto r=results.find(m.id);
     if(r!=results.end()){r->insert("state",state==HS_MORPH_WAITING?"waiting":"running");r->insert("progress",progress);}
     ++it;continue;
    }
    if(state==HS_MORPH_DONE&&sameFields(m.fields,schema(src.get()))&&
       identity(src.get(),s.get(),m.path,m.revision)&&hsCaptureLook(m.fields,s.get())==m.initial&&
       morphCall(src.get(),m.token,false,true)==HS_MORPH_DONE){
     hsWriteLook(m.fields,s.get(),m.end);obs_source_update(src.get(),s.get());
     result=success({{"state","completed"}});
    }else{morphCall(src.get(),m.token,true,false);result=failure("morph_cancelled");}
   }
  }
  finish(m.id,result);it=morphs.erase(it);
 }
}
QJsonObject run(const Job&job,bool&deferred){
 const auto&r=job.request;const auto op=r.value("operation").toString();
 if(op=="ListInstances")return listInstances();
 if(!boundedString(r.value("sourceUuid"),36)||r.value("sourceUuid").toString().size()!=36)return failure("invalid_source_uuid");
 const QString uuid=r.value("sourceUuid").toString();
 Source src(obs_get_source_by_uuid(uuid.toUtf8().constData()),obs_source_release);
 if(!isHyper(src.get()))return failure("source_not_found");
 Data s(obs_source_get_settings(src.get()),obs_data_release),p(obs_source_get_private_settings(src.get()),obs_data_release);
 if(op=="GetState")return getState(src.get(),s.get(),p.get());
 if(!boundedString(r.value("shaderPath"),4096)||!exactInt(r.value("revision"),1,9007199254740991LL))
  return failure("identity_required");
 const QString path=r.value("shaderPath").toString();const auto revision=static_cast<long long>(r.value("revision").toDouble());
 if(!identity(src.get(),s.get(),path,revision))return failure("stale_shader_identity");
 if(op=="ResetHistory"){
  calldata_t cd;calldata_init(&cd);
  const bool called=proc_handler_call(obs_source_get_proc_handler(src.get()),"hypershader_reset_history",&cd);
  calldata_free(&cd);return called?success({{"state","queued_for_render"}}):failure("unsupported_operation");
 }
 if(op=="SetEnabled"){
  if(!r.value("enabled").isBool())return failure("invalid_enabled");
  obs_source_set_enabled(src.get(),r.value("enabled").toBool());return success();
 }
 if(op=="StopMorph"){
  auto it=std::find_if(morphs.begin(),morphs.end(),[&](const auto&m){return m.uuid==uuid&&m.path==path&&m.revision==revision;});
  const bool stopped=stopCurrent(src.get());
  if(it!=morphs.end()){finish(it->id,failure("morph_cancelled"));morphs.erase(it);return success();}
  return stopped?success():failure("no_active_morph");
 }
 const auto fields=schema(src.get());
 if(fields.size()>256)return failure("control_limit");
 if(!identity(src.get(),s.get(),path,revision))return failure("stale_shader_identity");
 if(op=="SetControls"){
  if(!r.value("values").isObject())return failure("invalid_values");
  const auto values=r.value("values").toObject();
  if(values.isEmpty()||values.size()>256)return failure("invalid_values");
  HSLook look;
  for(auto i=values.begin();i!=values.end();++i){
   auto f=std::find_if(fields.begin(),fields.end(),[&](const auto&v){return v.key==i.key();});
   if(f==fields.end()||!number(i.value(),f->min,f->max))return failure("invalid_control_or_value");
   look[i.key()]=i.value().toDouble();
  }
  stopCurrent(src.get());hsWriteLook(fields,s.get(),look);obs_source_update(src.get(),s.get());return success();
 }
 if(op=="SetModulation"){
  const auto key=r.value("key").toString();
  if(std::none_of(fields.begin(),fields.end(),[&](const auto&f){return f.key==key;})||!exactInt(r.value("driver"),0,HS_DRIVER_NEURAL_TENSOR))
   return failure("invalid_route");
  const int driver=r.value("driver").toInt();
  double depth=.25,hz=.5;int age=5000,channel=0,controlNumber=0;QString provider;
  if(driver&&r.contains("depth")){if(!number(r.value("depth"),0,1))return failure("invalid_depth");depth=r.value("depth").toDouble();}
  if(driver==1&&r.contains("hz")){if(!number(r.value("hz"),.01,10))return failure("invalid_frequency");hz=r.value("hz").toDouble();}
  if(driver==8||driver==HS_DRIVER_OBS_BUS||driver==HS_DRIVER_NEURAL_TENSOR){
   if(!boundedString(r.value("providerUuid"),36)||r.value("providerUuid").toString().size()!=36)return failure("invalid_provider");
   provider=r.value("providerUuid").toString();
   Source input(obs_get_source_by_uuid(provider.toUtf8().constData()),obs_source_release);
   if(!input||obs_source_removed(input.get())||!obs_source_get_id(input.get()))return failure("invalid_provider");
   const char* type=obs_source_get_id(input.get());
   if(driver==HS_DRIVER_NEURAL_TENSOR){
    if(!exactInt(r.value("channel"),1,7)||!hs_tensor_source_accepts(type,r.value("channel").toInt()))return failure("invalid_tensor_provider");
   }else if(strcmp(type,driver==8?"url_source":HS_BUS_SOURCE_ID))return failure("invalid_provider");
   if(r.contains("ageMs")){if(!exactInt(r.value("ageMs"),100,60000))return failure("invalid_age");age=r.value("ageMs").toInt();}
  }
  if(driver>=HS_DRIVER_MIDI_CC){
   if(!exactInt(r.value("number"),0,driver==HS_DRIVER_NEURAL_TENSOR?99:driver==HS_DRIVER_EXPRESSION?HS_EXPR_COUNT-1:driver==HS_DRIVER_OBS_BUS?HS_BUS_VALUES-1:127))return failure("invalid_controller_number");
   controlNumber=r.value("number").toInt();
   if(driver==HS_DRIVER_NEURAL_TENSOR){
    if(!exactInt(r.value("channel"),1,7))return failure("invalid_tensor_kind");
    if(r.value("channel").toInt()==7&&controlNumber>7)return failure("invalid_tensor_descriptor");
    channel=r.value("channel").toInt()-1;age=std::min(age,1000);
   }else if(driver<HS_DRIVER_OSC){
    if(!exactInt(r.value("channel"),1,16))return failure("invalid_midi_channel");
    channel=r.value("channel").toInt()-1;
   }
   if(r.contains("ageMs")){if(!exactInt(r.value("ageMs"),100,60000))return failure("invalid_age");age=r.value("ageMs").toInt();}
  }
  if(driver==HS_DRIVER_NEURAL_TENSOR)age=std::min(age,1000);
  if(!hsEditModRoute(s.get(),path,key,driver,depth,hz,provider,age,channel,controlNumber))return failure("route_storage_full");
  obs_source_update(src.get(),s.get());return success();
 }
 if(!boundedString(r.value("name"),80))return failure("invalid_look_name");
 const auto name=r.value("name").toString();
 if(op=="SaveLook"){
  if(!hsSaveNamedLook(s.get(),path,name,hsCaptureLook(fields,s.get())))return failure("look_save_rejected");
  obs_source_update(src.get(),s.get());return success();
 }
 if(op=="DeleteLook"){
  if(!hsDeleteNamedLook(s.get(),path,name))return failure("look_not_found");
  obs_source_update(src.get(),s.get());return success();
 }
 const auto destination=hsNamedLook(s.get(),path,name,fields);
 if(destination.isEmpty())return failure("look_not_found");
 if(op=="RecallLook"){
  stopCurrent(src.get());hsWriteLook(fields,s.get(),destination);obs_source_update(src.get(),s.get());return success();
 }
 if(op!="MorphLooks")return failure("unknown_operation");
 if(!number(r.value("seconds"),.1,60)||(r.contains("nextBeat")&&!r.value("nextBeat").isBool()))return failure("invalid_timing");
 if(morphs.size()>=MaxMorphs||std::any_of(morphs.begin(),morphs.end(),[&](const auto&m){return m.uuid==uuid;}))
  return failure("morph_busy");
 auto origin=hsCaptureLook(fields,s.get());
 if(r.contains("fromLook")){
  if(!boundedString(r.value("fromLook"),80))return failure("invalid_look_name");
  origin=hsNamedLook(s.get(),path,r.value("fromLook").toString(),fields);
  if(origin.isEmpty())return failure("look_not_found");
 }
 Morph m;m.id=job.id;m.uuid=uuid;m.path=path;m.revision=revision;
 QJsonObject pairs;
 for(const auto&f:fields)if(origin.contains(f.key)&&destination.contains(f.key)){
  pairs.insert(f.key,QJsonObject{{"a",origin[f.key]},{"b",destination[f.key]}});
  m.fields.push_back(f);m.end[f.key]=destination[f.key];
 }
 if(pairs.isEmpty())return failure("no_common_controls");
 m.initial=hsCaptureLook(m.fields,s.get());
 auto raw=QJsonDocument(pairs).toJson(QJsonDocument::Compact);
 calldata_t cd;calldata_init(&cd);
 calldata_set_string(&cd,"values",raw.constData());calldata_set_string(&cd,"path",path.toUtf8().constData());
 calldata_set_int(&cd,"revision",revision);calldata_set_float(&cd,"seconds",r.value("seconds").toDouble());
 calldata_set_bool(&cd,"beat",r.value("nextBeat").toBool());
 const bool called=proc_handler_call(obs_source_get_proc_handler(src.get()),"hypershader_morph_start",&cd);
 m.token=called?quint64(calldata_int(&cd,"token")):0;calldata_free(&cd);
 if(!m.token)return failure("morph_rejected");
 morphs.push_back(std::move(m));deferred=true;return {};
}
void tick(){
 pollMorphs();
 // One queued command per timer tick. No caller or video thread waits.
 Job job;
 {
  std::lock_guard<std::mutex> lock(mutex);
  if(!accepting||queue.isEmpty()){
   if(timer&&(!accepting||!pending))timer->stop();
   return;
  }
  job=queue.dequeue();
 }
 bool deferred=false;
 try{auto result=run(job,deferred);if(!deferred)finish(job.id,result);}
 catch(...){finish(job.id,failure("internal_error"));}
}
void submit(obs_data_t*in,obs_data_t*out,void*){
 try{
  const char*raw=obs_data_get_json(in);
  if(!raw||strlen(raw)>MaxRequestBytes){reply(out,failure("request_too_large"));return;}
  const auto doc=QJsonDocument::fromJson(raw);
  if(!doc.isObject()||!operations.contains(doc.object().value("operation").toString())){reply(out,failure("unknown_operation"));return;}
  QJsonObject answer;
  {
   std::lock_guard<std::mutex> lock(mutex);
   if(!accepting)answer=failure("unavailable");
   else if(pending>=MaxPending)answer=failure("queue_full");
   else{
    // Schedule the first tick without a cross-thread wait. The mutex
    // protects the timer lifetime until this queued invocation is posted.
    if(!pending&&(!timer||!QMetaObject::invokeMethod(timer,[clock=timer]{
       if(!clock->isActive())clock->start();
      },Qt::QueuedConnection))){
     answer=failure("unavailable");
    }else{
    const QString id=QString::number(++serial);
    queue.enqueue({id,doc.object()});++pending;
    results.insert(id,{{"ticket",id},{"done",false},{"state","queued"}});
    answer=success({{"ticket",id},{"done",false}});
    }
   }
  }
  reply(out,answer);
 }catch(...){reply(out,failure("internal_error"));}
}
void getResult(obs_data_t*in,obs_data_t*out,void*){
 const QString id=str(in,"ticket");
 QJsonObject answer;
 {
  std::lock_guard<std::mutex> lock(mutex);
  answer=id.size()<=20?results.value(id,failure("ticket_not_found")):failure("ticket_not_found");
 }
 reply(out,answer);
}
void capabilities(obs_data_t*,obs_data_t*out,void*){
 QJsonArray ops;
 for(const auto&op:operations)ops.append(QJsonObject{{"operation",op}});
 reply(out,success({{"apiVersion",1},{"operations",ops},{"maxPending",MaxPending},{"retainedResults",MaxResults},{"maxRequestBytes",MaxRequestBytes},{"maxResultBytes",MaxResultBytes}}));
}
void shutdown(bool unregister){
 {std::lock_guard<std::mutex> lock(mutex);accepting=false;queue.clear();results.clear();completed.clear();pending=0;}
 if(timer){timer->stop();delete timer;timer=nullptr;}
 morphs.clear(); // host is shutting down; no source access during module unload
 if(unregister&&vendor){
  obs_websocket_vendor_unregister_request(vendor,"Submit");
  obs_websocket_vendor_unregister_request(vendor,"GetResult");
  obs_websocket_vendor_unregister_request(vendor,"GetCapabilities");
 }
 vendor=nullptr;
}
void cancelCollection(){
 QQueue<Job> cancelled;
 {
  std::lock_guard<std::mutex> lock(mutex);
  accepting=false;cancelled.swap(queue);
 }
 if(timer)timer->stop();
 while(!cancelled.isEmpty())finish(cancelled.dequeue().id,failure("scene_collection_changed"));
 for(auto&m:morphs){
  Source src(obs_get_source_by_uuid(m.uuid.toUtf8().constData()),obs_source_release);
  if(isHyper(src.get()))morphCall(src.get(),m.token,true,false);
  finish(m.id,failure("scene_collection_changed"));
 }
 morphs.clear();
}
void frontendExit(enum obs_frontend_event event,void*){
 if(event==OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING&&timer)cancelCollection();
 if(event==OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED&&timer){
  std::lock_guard<std::mutex> lock(mutex);accepting=true;
 }
 if(event==OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN||event==OBS_FRONTEND_EVENT_EXIT)shutdown(true);
 if(event==OBS_FRONTEND_EVENT_EXIT)frontendRegistered=false;
}
}
extern "C" void hs_vendor_post_load(void){
 if(timer||!QCoreApplication::instance()||QThread::currentThread()!=QCoreApplication::instance()->thread())return;
 vendor=obs_websocket_register_vendor("hypershader");
 if(!vendor)return;
 const bool a=obs_websocket_vendor_register_request(vendor,"Submit",submit,nullptr);
 const bool b=obs_websocket_vendor_register_request(vendor,"GetResult",getResult,nullptr);
 const bool c=obs_websocket_vendor_register_request(vendor,"GetCapabilities",capabilities,nullptr);
 if(!a||!b||!c){
  if(a)obs_websocket_vendor_unregister_request(vendor,"Submit");
  if(b)obs_websocket_vendor_unregister_request(vendor,"GetResult");
  if(c)obs_websocket_vendor_unregister_request(vendor,"GetCapabilities");
  vendor=nullptr;return;
 }
 timer=new QTimer;
 timer->setInterval(25);
 QObject::connect(timer,&QTimer::timeout,timer,[]{tick();});
 {std::lock_guard<std::mutex> lock(mutex);accepting=true;}
 // No periodic polling when there are no queued or active operations.
 morphs.reserve(MaxMorphs);
 obs_frontend_add_event_callback(frontendExit,nullptr);frontendRegistered=true;
 blog(LOG_INFO,"[hypershader] WebSocket vendor API v1 registered");
}
extern "C" void hs_vendor_unload(void){
 // The provider may already have unloaded; only use its API at frontend EXIT.
 shutdown(false);
 if(frontendRegistered){obs_frontend_remove_event_callback(frontendExit,nullptr);frontendRegistered=false;}
}
#else
extern "C" void hs_vendor_post_load(void){
#ifdef HS_ENABLE_WEBSOCKET_VENDOR
 blog(LOG_INFO,"[hypershader] WebSocket vendor API unavailable: SDK header missing");
#endif
}
extern "C" void hs_vendor_unload(void){}
#endif
