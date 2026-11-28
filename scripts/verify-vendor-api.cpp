#include <obs-module.h>
#include <obs-websocket-api.h>
#include <QApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <QElapsedTimer>
#include <QJsonArray>
#include <thread>
#include <cmath>
#include <mutex>
#include <vector>
#include <map>
#include <iostream>
#include <cassert>
#include <util/platform.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
using Callback=obs_websocket_request_callback;
static std::map<std::string,Callback> callbacks;
static proc_handler_t *vendorPh;
static std::mutex uiMutex;
static std::vector<std::pair<obs_task_t,void*>> uiTasks;
static void queueUI(obs_task_t task,void*arg,bool wait){
 if(wait)std::abort();std::lock_guard<std::mutex> lock(uiMutex);uiTasks.emplace_back(task,arg);
}
static void pump(){
 std::vector<std::pair<obs_task_t,void*>> local;
 {std::lock_guard<std::mutex> lock(uiMutex);local.swap(uiTasks);}
 for(auto&t:local)t.first(t.second);
 QApplication::processEvents();
 QThread::msleep(10);
}
static int pixel(obs_source_t*src){
 int v=-1;
 obs_enter_graphics();
 auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(128,128,GS_RGBA);
 if(gs_texrender_begin(t,128,128)){
  struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);
  obs_source_video_render(src);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
  gs_stage_texture(stage,gs_texrender_get_texture(t));uint8_t*p=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&p,&pitch)){v=p[64*pitch+64*4];gs_stagesurface_unmap(stage);}
 }
 gs_stagesurface_destroy(stage);gs_texrender_destroy(t);obs_leave_graphics();return v;
}
static void getPh(void*,calldata_t*cd){calldata_set_ptr(cd,"ph",vendorPh);}
static void registerVendor(void*,calldata_t*cd){
 if(!strcmp(calldata_string(cd,"name"),"hypershader"))calldata_set_ptr(cd,"vendor",&callbacks);
}
static void registerRequest(void*,calldata_t*cd){
 auto*cb=static_cast<Callback*>(calldata_ptr(cd,"callback"));
 const char*name=calldata_string(cd,"type");
 calldata_set_bool(cd,"success",cb&&name&&callbacks.emplace(name,*cb).second);
}
static void unregisterRequest(void*,calldata_t*cd){calldata_set_bool(cd,"success",callbacks.erase(calldata_string(cd,"type"))==1);}
static QJsonObject request(const char*name,const QJsonObject&body){
 auto found=callbacks.find(name);if(found==callbacks.end())return {};
 const auto bytes=QJsonDocument(body).toJson(QJsonDocument::Compact);
 auto*in=obs_data_create_from_json(bytes.constData());auto*out=obs_data_create();
 found->second.callback(in,out,found->second.priv_data);
 const auto result=QJsonDocument::fromJson(obs_data_get_json(out)).object();
 obs_data_release(in);obs_data_release(out);return result;
}
int main(int argc,char**argv){
 QApplication app(argc,argv);
 if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 vendorPh=proc_handler_create();
 proc_handler_add(obs_get_proc_handler(),"bool obs_websocket_api_get_ph(out ptr ph)",getPh,nullptr);
 proc_handler_add(vendorPh,"bool vendor_register(in string name,out ptr vendor)",registerVendor,nullptr);
 proc_handler_add(vendorPh,"bool vendor_request_register(in ptr vendor,in string type,in ptr callback,out bool success)",registerRequest,nullptr);
 proc_handler_add(vendorPh,"bool vendor_request_unregister(in ptr vendor,in string type,out bool success)",unregisterRequest,nullptr);
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;vi.base_width=vi.output_width=128;vi.base_height=vi.output_height=128;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t*module=nullptr;
 if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 4;
 obs_post_load_modules();
 bool registered=callbacks.count("Submit")&&callbacks.count("GetResult")&&callbacks.count("GetCapabilities");
 bool ok=registered;
 auto check=[&](const char*name,bool pass){std::cout<<"VENDOR_"<<name<<"="<<pass<<std::endl;ok&=pass;};
 check("REGISTERED",registered);
 if(!registered){obs_shutdown();proc_handler_destroy(vendorPh);return 1;}
 auto caps=request("GetCapabilities",{});
 check("CAPABILITIES",caps.value("apiVersion").toInt()==1&&caps.value("operations").toArray().size()==11);
 auto*d=obs_data_create();
 const QString path="shaders/tests/vendor_probe.effect";
 obs_data_set_string(d,"shader_file",path.toUtf8().constData());
 obs_data_set_int(d,"source_width",128);obs_data_set_int(d,"source_height",128);
 obs_data_set_double(d,"param_amount",.25);obs_data_set_double(d,"speed",0);
 auto*src=obs_source_create("hypershader_source","Vendor test",d,nullptr);obs_data_release(d);
 if(!src)return 5;obs_source_inc_showing(src);
 auto waitPixel=[&](int desired){QElapsedTimer t;t.start();while(t.elapsed()<2500){pump();if(std::abs(pixel(src)-desired)<=2)return true;}return false;};
 check("BASE_PIXEL",waitPixel(64));
 const QString uuid=QString::fromUtf8(obs_source_get_uuid(src));
 auto submit=[&](QJsonObject body){
  // Actual callback invocation from a worker, with the UI event loop stopped
  // until it returns. Any synchronous UI wait would hang this regression.
  QJsonObject answer;
  std::thread worker([&]{answer=request("Submit",body);});worker.join();
  return answer;
 };
 auto await=[&](const QJsonObject&accepted,int timeout=3500){
  auto ticket=accepted.value("ticket").toString();if(ticket.isEmpty())return accepted;
  QElapsedTimer elapsed;elapsed.start();
  while(elapsed.elapsed()<timeout){
   pump();pixel(src);
   const auto result=request("GetResult",{{"ticket",ticket}});
   if(result.value("done").toBool()||result.contains("error"))return result;
  }return QJsonObject{};
 };
 auto call=[&](QJsonObject body){return await(submit(body));};
 auto state=call({{"operation","GetState"},{"sourceUuid",uuid}});
 const int revision=state.value("revision").toInt();
 check("STATE",state.value("ok").toBool()&&state.value("ready").toBool()&&revision>0&&state.value("controls").toArray().size()==2);
 auto list=call({{"operation","ListInstances"}});
 bool found=false;for(const auto&entry:list.value("instances").toArray())found|=entry.toObject().value("sourceUuid").toString()==uuid;
 check("LIST",found);
 auto command=[&](const char*op,QJsonObject extra=QJsonObject{}){
  extra.insert("operation",op);extra.insert("sourceUuid",uuid);extra.insert("shaderPath",path);extra.insert("revision",revision);return extra;
 };
 auto bad=command("SetControls",{{"values",QJsonObject{{"param_amount",.9}}}});bad.insert("revision",revision+1);
 check("STALE",!call(bad).value("ok").toBool()&&waitPixel(64));
 check("ATOMIC_REJECT",!call(command("SetControls",{{"values",QJsonObject{{"param_amount",.9},{"speed",1}}}})).value("ok").toBool()&&waitPixel(64));
 check("SAVE_A",call(command("SaveLook",{{"name","A"}})).value("ok").toBool());
 auto accepted=submit(command("SetControls",{{"values",QJsonObject{{"param_amount",.75}}}}));
 auto pendingResult=request("GetResult",{{"ticket",accepted.value("ticket")}});
 check("QUEUED",accepted.value("ok").toBool()&&!pendingResult.value("done").toBool()&&pixel(src)<70);
 check("SET",await(accepted).value("ok").toBool()&&waitPixel(191));
 check("SAVE_B",call(command("SaveLook",{{"name","B"}})).value("ok").toBool());
 check("RECALL",call(command("RecallLook",{{"name","A"}})).value("ok").toBool()&&waitPixel(64));
 auto morph=submit(command("MorphLooks",{{"name","B"},{"seconds",.6}}));
 QElapsedTimer t;t.start();bool intermediate=false;
 while(t.elapsed()<1300){pump();int r=pixel(src);intermediate|=r>85&&r<170;if(request("GetResult",{{"ticket",morph.value("ticket")}}).value("done").toBool())break;}
 check("MORPH",intermediate&&await(morph).value("ok").toBool()&&waitPixel(191));
 check("ROUTE",call(command("SetModulation",{{"key","param_amount"},{"driver",1},{"depth",.2},{"hz",1}})).value("ok").toBool()&&waitPixel(242));
 check("CLEAR_ROUTE",call(command("SetModulation",{{"key","param_amount"},{"driver",0}})).value("ok").toBool()&&waitPixel(191));
 auto waiting=submit(command("MorphLooks",{{"name","A"},{"seconds",.5},{"nextBeat",true}}));
 for(int i=0;i<10;i++){pump();pixel(src);}
 check("BEAT_WAIT",request("GetResult",{{"ticket",waiting.value("ticket")}}).value("state").toString()=="waiting"&&waitPixel(191));
 check("STOP",call(command("StopMorph")).value("ok").toBool()&&!await(waiting).value("ok").toBool()&&waitPixel(191));
 check("RESET",call(command("ResetHistory")).value("ok").toBool());
 check("BYPASS",call(command("SetEnabled",{{"enabled",false}})).value("ok").toBool()&&!obs_source_enabled(src));
 check("ENABLE",call(command("SetEnabled",{{"enabled",true}})).value("ok").toBool()&&obs_source_enabled(src));
 check("DELETE",call(command("DeleteLook",{{"name","B"}})).value("ok").toBool());
 // Attached filters are private OBS sources; UUID addressing must not
 // fall back to display names or accidentally edit the parent.
 d=obs_data_create();obs_data_set_string(d,"shader_file",path.toUtf8().constData());
 obs_data_set_double(d,"param_amount",.2);auto*filter=obs_source_create_private("hypershader_filter","Vendor filter",d);obs_data_release(d);
 bool filterOk=false;
 if(filter){
  obs_source_filter_add(src,filter);
  const QString filterUuid=QString::fromUtf8(obs_source_get_uuid(filter));
  QElapsedTimer ft;ft.start();QJsonObject fs;
  while(ft.elapsed()<2500){
   pump();fs=call({{"operation","GetState"},{"sourceUuid",filterUuid}});
   if(fs.value("ready").toBool())break;
  }
  auto change=QJsonObject{{"operation","SetControls"},{"sourceUuid",filterUuid},{"shaderPath",path},
   {"revision",fs.value("revision")},{"values",QJsonObject{{"param_amount",.6}}}};
  auto fl=call({{"operation","ListInstances"}});
  bool listed=false;
  for(const auto&entry:fl.value("instances").toArray())listed|=entry.toObject().value("sourceUuid").toString()==filterUuid;
  auto fresult=call(change);
  auto*cfg=obs_source_get_settings(filter);const bool fvalue=std::abs(obs_data_get_double(cfg,"param_amount")-.6)<.001;obs_data_release(cfg);
  cfg=obs_source_get_settings(src);const bool parent=std::abs(obs_data_get_double(cfg,"param_amount")-.75)<.001;obs_data_release(cfg);
  auto removal=submit(change);
  obs_source_filter_remove(src,filter);obs_source_remove(filter);obs_source_release(filter);
  filterOk=listed&&fs.value("ready").toBool()&&fresult.value("ok").toBool()&&fvalue&&parent&&
     await(removal).value("error").toString()=="source_not_found";
 }
 check("FILTER_UUID",filterOk);
 // Fill without pumping: bounded admission must reject excess work.
 std::vector<QJsonObject> tickets;
 for(int i=0;i<32;i++)tickets.push_back(submit({{"operation","ListInstances"}}));
 check("BACKPRESSURE",std::all_of(tickets.begin(),tickets.end(),[](const auto&j){return j.value("ok").toBool();})&&
   submit({{"operation","ListInstances"}}).value("error").toString()=="queue_full");
 for(auto&ticket:tickets)ok&=await(ticket).value("ok").toBool();
 obs_source_dec_showing(src);obs_source_remove(src);obs_source_release(src);pump();obs_wait_for_destroy_queue();pump();
 obs_shutdown();proc_handler_destroy(vendorPh);std::cout<<"VENDOR_PASS="<<ok<<std::endl;return ok?0:1;
}
