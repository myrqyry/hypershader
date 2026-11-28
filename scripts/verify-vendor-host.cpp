// Test-only OBS module: drives the actual bundled obs-websocket
// CallVendorRequest implementation in-process with networking disabled.
#include <obs-module.h>
#include <obs-websocket-api.h>
#include <obs-frontend-api.h>
#include <QWidget>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QElapsedTimer>
#include <QFile>
#include <cstdlib>
OBS_DECLARE_MODULE()
namespace {
QTimer *timer=nullptr;
QElapsedTimer elapsed;
QString ticket,uuid;
obs_source_t *source=nullptr;
int phase=0,revision=0;
obs_hotkey_id recallKey=OBS_INVALID_HOTKEY_ID;
QJsonObject call(const char *type,QJsonObject body={}){
 QJsonObject envelope{{"vendorName","hypershader"},{"requestType",type},{"requestData",body}};
 auto bytes=QJsonDocument(envelope).toJson(QJsonDocument::Compact);
 auto*data=obs_data_create_from_json(bytes.constData());
 auto*response=obs_websocket_call_request("CallVendorRequest",data);
 obs_data_release(data);
 QJsonObject result;
 if(response&&response->status_code==100&&response->response_data)
  result=QJsonDocument::fromJson(response->response_data).object().value("responseData").toObject();
 obs_websocket_request_response_free(response);
 return result;
}
void finish(bool ok){
 if(timer)timer->stop();
 if(source){obs_source_dec_showing(source);obs_source_remove(source);obs_source_release(source);source=nullptr;}
 blog(LOG_INFO,"VENDOR_HOST_PASS=%d",ok);
 QFile result(QString::fromUtf8(std::getenv("HS_VENDOR_HOST_RESULT")));
 if(result.open(QIODevice::WriteOnly|QIODevice::Truncate))result.write(ok?"PASS\n":"FAIL\n");
 QTimer::singleShot(0,[]{if(auto*w=static_cast<QWidget*>(obs_frontend_get_main_window()))w->close();});
}
void tick(){
 if(elapsed.elapsed()>12000){finish(false);return;}
 if(phase==0){
  auto caps=call("GetCapabilities");
  if(caps.value("apiVersion").toInt()!=1)return;
  blog(LOG_INFO,"VENDOR_HOST_CAPABILITIES=1");
  auto*bus=obs_source_create("hypershader_control_bus","Vendor Host Control Bus",nullptr,nullptr);
  auto*sceneSource=obs_frontend_get_current_scene();
  auto*scene=sceneSource?obs_scene_from_source(sceneSource):nullptr;
  auto*item=bus&&scene?obs_scene_add(scene,bus):nullptr;
  bool discoverable=false;
  if(bus)obs_enum_all_sources([](void*arg,obs_source_t*s){
   auto*found=static_cast<bool*>(arg);
   if(!obs_obj_is_private(s)&&obs_source_get_type(s)==OBS_SOURCE_TYPE_INPUT&&
      obs_source_get_output_flags(s)&&!strcmp(obs_source_get_name(s),"Vendor Host Control Bus"))*found=true;
   return true;
  },&discoverable);
  const bool noAV=bus&&!(obs_source_get_output_flags(bus)&(OBS_SOURCE_AUDIO|OBS_SOURCE_VIDEO));
  blog(LOG_INFO,"VENDOR_HOST_CONTROL_BUS scene_item=%d discoverable=%d no_av=%d",!!item,discoverable,noAV);
  if(item)obs_sceneitem_remove(item);
  if(sceneSource)obs_source_release(sceneSource);
  if(bus){obs_source_remove(bus);obs_source_release(bus);}
  if(!item||!discoverable||!noAV){finish(false);return;}
  auto*d=obs_data_create();obs_data_set_string(d,"shader_file","shaders/tests/vendor_probe.effect");
  obs_data_set_int(d,"source_width",128);obs_data_set_int(d,"source_height",128);
  obs_data_set_double(d,"param_amount",.25);obs_data_set_double(d,"speed",0);
  source=obs_source_create_private("hypershader_source","Vendor Host fixture",d);obs_data_release(d);
  if(!source){finish(false);return;}
  obs_source_inc_showing(source);
  uuid=QString::fromUtf8(obs_source_get_uuid(source));phase=1;
 }else if(phase==1){
  auto*p=obs_source_get_private_settings(source);
  const bool ready=!strcmp(obs_data_get_string(p,"hypershader_live_state"),"ready");
  revision=int(obs_data_get_int(p,"hypershader_live_revision"));obs_data_release(p);
  if(!ready)return;
  ticket=call("Submit",{{"operation","SetControls"},{"sourceUuid",uuid},
    {"shaderPath","shaders/tests/vendor_probe.effect"},{"revision",revision},
    {"values",QJsonObject{{"param_amount",.75}}}}).value("ticket").toString();
  if(ticket.isEmpty()){finish(false);return;}
  phase=2;
 }else if(phase==2){
  auto reply=call("GetResult",{{"ticket",ticket}});
  if(!reply.value("done").toBool())return;
  if(!reply.value("ok").toBool()){finish(false);return;}
  auto*s=obs_source_get_settings(source);double value=obs_data_get_double(s,"param_amount");obs_data_release(s);
  blog(LOG_INFO,"VENDOR_HOST_SET=%f",value);
  ticket=call("Submit",{{"operation","GetState"},{"sourceUuid",uuid}}).value("ticket").toString();
  if(ticket.isEmpty()||std::abs(value-.75)>.001){finish(false);return;}
  phase=3;
 }else if(phase==3){
  auto reply=call("GetResult",{{"ticket",ticket}});
  if(!reply.value("done").toBool())return;
  bool found=false;
  for(const auto&entry:reply.value("controls").toArray()){
   const auto control=entry.toObject();
   if(control.value("key").toString()=="param_amount"&&std::abs(control.value("value").toDouble()-.75)<.001)found=true;
  }
  blog(LOG_INFO,"VENDOR_HOST_STATE=%d",found);
  if(!reply.value("ok").toBool()||!found){finish(false);return;}
  auto*s=obs_source_get_settings(source);
  obs_data_set_string(s,"perf_named_looks",R"({"version":1,"looks":[{"shader":"shaders/tests/vendor_probe.effect","name":"Host Look","values":{"param_amount":0.25}}]})");
  obs_data_set_string(s,"perf_hotkey_1_shader","shaders/tests/vendor_probe.effect");
  obs_data_set_string(s,"perf_hotkey_1_look","Host Look");
  obs_source_update(source,s);obs_data_release(s);
  obs_enum_hotkeys([](void*,obs_hotkey_id id,obs_hotkey_t*key){
   if(obs_hotkey_get_registerer_type(key)==OBS_HOTKEY_REGISTERER_SOURCE&&
      obs_weak_source_references_source(static_cast<obs_weak_source_t*>(obs_hotkey_get_registerer(key)),source)&&
      !strcmp(obs_hotkey_get_name(key),"effect.look_1_recall"))recallKey=id;
   return true;
  },nullptr);
  if(recallKey==OBS_INVALID_HOTKEY_ID){finish(false);return;}
  obs_hotkey_trigger_routed_callback(recallKey,true);obs_hotkey_trigger_routed_callback(recallKey,false);
  phase=30;
 }else if(phase==30){
  auto*s=obs_source_get_settings(source);const bool recalled=std::abs(obs_data_get_double(s,"param_amount")-.25)<.001;
  if(!recalled){obs_data_release(s);return;}
  blog(LOG_INFO,"VENDOR_HOST_LOOK_HOTKEY=1");
  obs_data_set_double(s,"param_amount",.75);obs_source_update(source,s);obs_data_release(s);
  obs_hotkey_trigger_routed_callback(recallKey,true);obs_hotkey_trigger_routed_callback(recallKey,false);
  // Switch only the disposable host's scene collection while a ticket
  // is pending. Old collection work must not be replayed into the new one.
  ticket=call("Submit",{{"operation","ListInstances"}}).value("ticket").toString();
  if(ticket.isEmpty()||!obs_frontend_add_scene_collection("Vendor Host fixture")){finish(false);return;}
  auto cancelled=call("GetResult",{{"ticket",ticket}});
  bool safe=cancelled.value("done").toBool()&&cancelled.value("error").toString()=="scene_collection_changed";
  blog(LOG_INFO,"VENDOR_HOST_COLLECTION_CANCEL=%d",safe);
  if(!safe){finish(false);return;}
  ticket=call("Submit",{{"operation","ListInstances"}}).value("ticket").toString();
  if(ticket.isEmpty()){finish(false);return;}
  phase=4;
 }else if(phase==4){
  auto reply=call("GetResult",{{"ticket",ticket}});
  if(!reply.value("done").toBool())return;
  blog(LOG_INFO,"VENDOR_HOST_COLLECTION_RESUME=%d",reply.value("ok").toBool());
  auto*s=obs_source_get_settings(source);
  bool cancelled=std::abs(obs_data_get_double(s,"param_amount")-.75)<.001;obs_data_release(s);
  blog(LOG_INFO,"VENDOR_HOST_LOOK_COLLECTION_CANCEL=%d",cancelled);
  finish(reply.value("ok").toBool()&&cancelled);
 }
}
void event(enum obs_frontend_event e,void*){
 if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING){
  timer=new QTimer;timer->setInterval(50);QObject::connect(timer,&QTimer::timeout,timer,tick);elapsed.start();timer->start();
 }else if(e==OBS_FRONTEND_EVENT_EXIT&&timer){timer->stop();delete timer;timer=nullptr;}
}
}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){if(timer){timer->stop();delete timer;timer=nullptr;}}
