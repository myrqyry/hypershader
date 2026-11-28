#include <obs-module.h>
#include <obs-websocket-api.h>
#include <QApplication>
#ifdef HS_TEST_CONTROLLERS
#include <QUdpSocket>
#include <alsa/asoundlib.h>
#endif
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
static int pixel(obs_source_t*src,int *green=nullptr,int *blue=nullptr){
 int v=-1;
 obs_enter_graphics();
 auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(128,128,GS_RGBA);
 if(gs_texrender_begin(t,128,128)){
  struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);
  obs_source_video_render(src);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
  gs_stage_texture(stage,gs_texrender_get_texture(t));uint8_t*p=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&p,&pitch)){v=p[64*pitch+64*4];if(green)*green=p[64*pitch+64*4+1];if(blue)*blue=p[64*pitch+64*4+2];gs_stagesurface_unmap(stage);}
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
 // A request enables a short GPU sampling lease. Render several
 // frames, then read the actual native vendor telemetry snapshot.
 auto telemetry=[&](){return call({{"operation","GetState"},{"sourceUuid",uuid}}).value("telemetry").toObject();};
 auto metric=telemetry();
 bool gpu=false;
 QElapsedTimer perf;perf.start();
 while(perf.elapsed()<2200){
  pump();pixel(src);metric=telemetry();
  if(metric.value("gpuValid").toBool()){gpu=true;break;}
 }
 check("RENDER_TELEMETRY",metric.value("cpuValid").toBool()&&metric.value("cpuMs").toDouble()>=0&&
       metric.value("graphReservedBytes").toDouble()==0&&metric.value("graphBudgetBytes").toDouble()>0&&gpu&&metric.value("gpuMs").toDouble()>=0);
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
 // Stable native OBS key IDs and source-local named Look slot mapping.
 auto keyFor=[](obs_source_t*source,const char*name){
  struct Search{obs_source_t*src;const char*name;obs_hotkey_id id=OBS_INVALID_HOTKEY_ID;} k{source,name};
  obs_enum_hotkeys([](void*data,obs_hotkey_id id,obs_hotkey_t*key){
   auto*k=static_cast<Search*>(data);
   if(obs_hotkey_get_registerer_type(key)==OBS_HOTKEY_REGISTERER_SOURCE&&
      obs_weak_source_references_source(static_cast<obs_weak_source_t*>(obs_hotkey_get_registerer(key)),k->src)&&
      !strcmp(obs_hotkey_get_name(key),k->name))k->id=id;
   return true;
  },&k);return k.id;
 };
 auto bindSlot=[&](obs_source_t*source,int slot,const char*look){
  auto*s=obs_source_get_settings(source);
  const auto prefix=QString("perf_hotkey_%1_").arg(slot).toUtf8();
  obs_data_set_string(s,(prefix+"shader").constData(),path.toUtf8().constData());
  obs_data_set_string(s,(prefix+"look").constData(),look);
  obs_data_set_double(s,(prefix+"seconds").constData(),.6);
  obs_source_update(source,s);obs_data_release(s);
 };
 obs_hotkey_enable_callback_rerouting(true);
 auto fire=[](obs_hotkey_id key){
  if(key==OBS_INVALID_HOTKEY_ID)return false;
  std::thread worker([&]{obs_hotkey_trigger_routed_callback(key,true);obs_hotkey_trigger_routed_callback(key,false);});worker.join();return true;
 };
 const auto recallKey=keyFor(src,"effect.look_1_recall"),morphKey=keyFor(src,"effect.look_2_morph");
 bindSlot(src,1,"A");bindSlot(src,2,"B");
 bool hotkeys=fire(recallKey)&&waitPixel(64)&&fire(morphKey);
 QElapsedTimer hk;hk.start();bool hotkeyIntermediate=false;
 while(hk.elapsed()<1000){pump();int r=pixel(src);hotkeyIntermediate|=r>85&&r<170;}
 hotkeys&=hotkeyIntermediate&&waitPixel(191);
 auto*hkSettings=obs_source_get_settings(src);hotkeys&=std::abs(obs_data_get_double(hkSettings,"param_amount")-.75)<.001;obs_data_release(hkSettings);
 // Explicit next-beat hotkey must wait, and a same-instance recall
 // cancels the hotkey-owned run without a queued endpoint write.
 auto*beatCfg=obs_source_get_settings(src);
 obs_data_set_bool(beatCfg,"perf_hotkey_1_beat",true);
 obs_source_update(src,beatCfg);obs_data_release(beatCfg);
 bool beatKey=fire(keyFor(src,"effect.look_1_morph"));
 for(int i=0;i<30;i++){pump();beatKey&=std::abs(pixel(src)-191)<=2;}
 beatKey&=fire(recallKey)&&waitPixel(64);
 for(int i=0;i<70;i++){pump();beatKey&=std::abs(pixel(src)-64)<=2;}
 beatKey&=fire(morphKey)&&waitPixel(191);
 for(int i=0;i<15;i++){pump();pixel(src);}
 check("HOTKEY_BEAT_CANCEL",beatKey);
 bool stopUndo=fire(recallKey)&&waitPixel(64);
 stopUndo&=fire(keyFor(src,"effect.look_undo"))&&waitPixel(191);
 stopUndo&=fire(recallKey)&&waitPixel(64)&&fire(morphKey);
 QElapsedTimer st;st.start();bool moving=false;
 while(st.elapsed()<400){pump();auto r=pixel(src);if(r>85&&r<170){moving=true;break;}}
 stopUndo&=moving&&fire(keyFor(src,"effect.morph_stop"))&&waitPixel(64);
 for(int i=0;i<70;i++){pump();stopUndo&=std::abs(pixel(src)-64)<=2;}
 check("HOTKEY_STOP_UNDO",stopUndo);
 stopUndo=fire(morphKey)&&waitPixel(191);
 for(int i=0;i<20;i++){pump();pixel(src);}
 stopUndo&=fire(keyFor(src,"effect.look_undo"))&&waitPixel(64);
 check("HOTKEY_MORPH_UNDO",stopUndo);
 bool cross=fire(morphKey);
 for(int i=0;i<15;i++){pump();pixel(src);}
 cross&=call(command("StopMorph")).value("ok").toBool()&&waitPixel(64);
 for(int i=0;i<70;i++){pump();cross&=std::abs(pixel(src)-64)<=2;}
 cross&=fire(morphKey)&&waitPixel(191);
 for(int i=0;i<20;i++){pump();pixel(src);}
 cross&=call(command("SetControls",{{"values",QJsonObject{{"param_amount",.4}}}})).value("ok").toBool()&&waitPixel(102);
 cross&=fire(keyFor(src,"effect.look_undo"));
 for(int i=0;i<20;i++){pump();cross&=std::abs(pixel(src)-102)<=2;}
 check("HOTKEY_CROSS_OWNER_STALE_UNDO",cross);

 fire(morphKey);waitPixel(191);for(int i=0;i<15;i++){pump();pixel(src);}
 check("LOOK_HOTKEYS",hotkeys);
 check("RECALL",call(command("RecallLook",{{"name","A"}})).value("ok").toBool()&&waitPixel(64));
 auto morph=submit(command("MorphLooks",{{"name","B"},{"seconds",.6}}));
 QElapsedTimer t;t.start();bool intermediate=false;
 while(t.elapsed()<1300){pump();int r=pixel(src);intermediate|=r>85&&r<170;if(request("GetResult",{{"ticket",morph.value("ticket")}}).value("done").toBool())break;}
 check("MORPH",intermediate&&await(morph).value("ok").toBool()&&waitPixel(191));
 check("ROUTE",call(command("SetModulation",{{"key","param_amount"},{"driver",1},{"depth",.2},{"hz",1}})).value("ok").toBool()&&waitPixel(242));
 check("CLEAR_ROUTE",call(command("SetModulation",{{"key","param_amount"},{"driver",0}})).value("ok").toBool()&&waitPixel(191));
 check("EXPRESSION_ROUTE",call(command("SetModulation",{{"key","param_amount"},{"driver",13},{"number",25},{"depth",.5}})).value("ok").toBool()&&waitPixel(191));
 check("EXPRESSION_REJECT",!call(command("SetModulation",{{"key","param_amount"},{"driver",13},{"number",52}})).value("ok").toBool());
 check("EXPRESSION_CLEAR",call(command("SetModulation",{{"key","param_amount"},{"driver",0}})).value("ok").toBool()&&waitPixel(191));
 auto waiting=submit(command("MorphLooks",{{"name","A"},{"seconds",.5},{"nextBeat",true}}));
 for(int i=0;i<10;i++){pump();pixel(src);}
 check("BEAT_WAIT",request("GetResult",{{"ticket",waiting.value("ticket")}}).value("state").toString()=="waiting"&&waitPixel(191));
 check("STOP",call(command("StopMorph")).value("ok").toBool()&&!await(waiting).value("ok").toBool()&&waitPixel(191));
 check("RESET",call(command("ResetHistory")).value("ok").toBool());
 check("BYPASS",call(command("SetEnabled",{{"enabled",false}})).value("ok").toBool()&&!obs_source_enabled(src));
 check("ENABLE",call(command("SetEnabled",{{"enabled",true}})).value("ok").toBool()&&obs_source_enabled(src));
 check("DELETE",call(command("DeleteLook",{{"name","B"}})).value("ok").toBool());
#ifdef HS_TEST_CONTROLLERS
 auto bridge=[&](int action,int port=0){
  calldata_t cd;calldata_init(&cd);calldata_set_int(&cd,"action",action);calldata_set_int(&cd,"port",port);
  const bool called=proc_handler_call(obs_get_proc_handler(),"hypershader_controller_bridge",&cd);
  QJsonObject answer{{"ok",called&&calldata_bool(&cd,"ok")},{"midi",int(calldata_int(&cd,"midi_client"))},
    {"midiPort",int(calldata_int(&cd,"midi_port"))},{"osc",int(calldata_int(&cd,"osc_port"))}};
  calldata_free(&cd);return answer;
 };
 check("CONTROLLERS_OFF",bridge(0).value("midi").toInt()==-1&&bridge(0).value("osc").toInt()==0);
 QUdpSocket sender;
 // Reserve an ephemeral local port, then release it immediately before binding.
 QUdpSocket reservation;reservation.bind(QHostAddress::LocalHost,0,QUdpSocket::DontShareAddress);
 const int port=reservation.localPort();reservation.close();
 check("OSC_START",bridge(3,port).value("ok").toBool());
 auto oscRoute=command("SetModulation",{{"key","param_amount"},{"driver",11},{"number",7},{"ageMs",500}});
 check("OSC_BIND",call(oscRoute).value("ok").toBool());
 auto sendOsc=[&](const QByteArray&address,float value){
  QByteArray packet=address;packet.append('\0');while(packet.size()%4)packet.append('\0');
  packet.append(",f",2);packet.append('\0');packet.append('\0');
  uint32_t bits;memcpy(&bits,&value,4);
  for(int i=3;i>=0;--i)packet.append(char(bits>>(i*8)));
  return sender.writeDatagram(packet,QHostAddress::LocalHost,quint16(port))==packet.size();
 };
 check("OSC_PIXEL",sendOsc("/hypershader/7",.4f)&&waitPixel(102));
 check("OSC_ZERO",sendOsc("/hypershader/7",0.f)&&waitPixel(0));
 check("OSC_EXPIRE",waitPixel(191));
 check("OSC_WRONG_SLOT",sendOsc("/hypershader/8",.4f)&&waitPixel(191));
 check("OSC_STOP_CLEAR",sendOsc("/hypershader/7",.4f)&&waitPixel(102)&&bridge(4).value("ok").toBool()&&waitPixel(191));
 auto midi=bridge(1);
 const int targetClient=midi.value("midi").toInt(),targetPort=midi.value("midiPort").toInt();
 check("MIDI_START",midi.value("ok").toBool()&&targetClient>=0&&targetPort>=0);
 snd_seq_t *out=nullptr;
 int outPort=-1;
 if(snd_seq_open(&out,"default",SND_SEQ_OPEN_OUTPUT,SND_SEQ_NONBLOCK)>=0)
  outPort=snd_seq_create_simple_port(out,"HyperShader test sender",SND_SEQ_PORT_CAP_READ|SND_SEQ_PORT_CAP_SUBS_READ,SND_SEQ_PORT_TYPE_APPLICATION);
 auto sendMidi=[&](int type,int channel,int number,int value){
  if(!out||outPort<0||targetClient<0)return false;
  snd_seq_event_t ev;snd_seq_ev_clear(&ev);snd_seq_ev_set_source(&ev,outPort);
  snd_seq_ev_set_dest(&ev,targetClient,targetPort);snd_seq_ev_set_direct(&ev);
  if(type==0)snd_seq_ev_set_controller(&ev,channel,number,value);
  else if(type==1)snd_seq_ev_set_noteon(&ev,channel,number,value);
  else snd_seq_ev_set_noteoff(&ev,channel,number,value);
  return snd_seq_event_output_direct(out,&ev)>=0;
 };
 auto cc=command("SetModulation",{{"key","param_amount"},{"driver",9},{"channel",2},{"number",74},{"ageMs",1000}});
 check("MIDI_BIND",call(cc).value("ok").toBool());
 check("MIDI_CC",sendMidi(0,1,74,64)&&waitPixel(129));
 check("MIDI_WRONG_CHANNEL",sendMidi(0,0,74,127)&&waitPixel(129));
 auto note=command("SetModulation",{{"key","param_amount"},{"driver",10},{"channel",2},{"number",60},{"ageMs",1000}});
 check("MIDI_NOTE",call(note).value("ok").toBool()&&sendMidi(1,1,60,127)&&waitPixel(255));
 check("MIDI_NOTE_OFF",sendMidi(2,1,60,0)&&waitPixel(0));
 // Concurrent transport inputs must use separate cached route samples,
 // with no update to the stored artist controls.
 auto badChannel=cc;badChannel.insert("channel",17);
 check("MIDI_INVALID_CHANNEL",call(badChannel).value("error").toString()=="invalid_midi_channel");
 check("OSC_RESTART",bridge(3,port).value("ok").toBool());
 auto extraRoute=command("SetModulation",{{"key","param_extra"},{"driver",11},{"number",12},{"ageMs",1500}});
 check("CONTROLLER_EXTRA_ROUTE",call(extraRoute).value("ok").toBool());
 auto current=call({{"operation","GetState"},{"sourceUuid",uuid}});
 bool midiState=false,oscState=false;
 for(const auto&entry:current.value("modulation").toArray()){
  auto r=entry.toObject();
  midiState|=r.value("driver").toInt()==10&&r.value("channel").toInt()==2&&r.value("number").toInt()==60;
  oscState|=r.value("driver").toInt()==11&&r.value("number").toInt()==12;
 }
 check("CONTROLLER_STATE",midiState&&oscState);
 bool simultaneous=false;
 if(sendMidi(1,1,60,64)&&sendOsc("/hypershader/12",.8f)){
  for(int i=0;i<20;i++){pump();int g=-1,r=pixel(src,&g);if(abs(r-129)<=2&&abs(g-204)<=2){simultaneous=true;break;}}
 }
 auto*cfg=obs_source_get_settings(src);
 bool savedBase=abs(obs_data_get_double(cfg,"param_amount")-.75)<.001&&abs(obs_data_get_double(cfg,"param_extra")-.2)<.001;
 obs_data_release(cfg);
 check("CONTROLLER_SIMULTANEOUS",simultaneous&&savedBase);
 check("OSC_STOP_ONLY",bridge(4).value("ok").toBool());
 bool independent=false;
 for(int i=0;i<15;i++){pump();int g=-1,r=pixel(src,&g);if(abs(r-129)<=2&&abs(g-51)<=2){independent=true;break;}}
 check("CONTROLLER_INDEPENDENT_STOP",independent);
 check("CONTROLLER_CLEAR_EXTRA",call(command("SetModulation",{{"key","param_extra"},{"driver",0}})).value("ok").toBool());
 check("MIDI_STOP_CLEAR",bridge(2).value("ok").toBool()&&waitPixel(191));
 if(out)snd_seq_close(out);
 check("CONTROLLER_CLEAR",call(command("SetModulation",{{"key","param_amount"},{"driver",0}})).value("ok").toBool());
#endif
 // obs-midi-mg selects public input sources by UUID and maps native
 // OBS float properties; its execute path serializes current settings
 // to JSON and calls obs_source_update. Use that exact public boundary.
 auto*bus=obs_source_create("hypershader_control_bus","MIDI mapping bus",nullptr,nullptr);
 bool busOk=bus&&obs_source_get_type(bus)==OBS_SOURCE_TYPE_INPUT&&obs_source_get_output_flags(bus)!=0;
 if(bus){
  auto*props=obs_source_properties(bus);auto*field=obs_properties_get(props,"value_01");
  busOk&=field&&obs_property_get_type(field)==OBS_PROPERTY_FLOAT&&obs_property_float_min(field)==0&&obs_property_float_max(field)==1;
  obs_properties_destroy(props);
  const auto busUuid=QString::fromUtf8(obs_source_get_uuid(bus));
  auto route=command("SetModulation",{{"key","param_amount"},{"driver",12},{"providerUuid",busUuid},{"number",0},{"ageMs",100}});
  busOk&=call(route).value("ok").toBool();
  auto applyBus=[&](double v){
   auto*old=obs_source_get_settings(bus);auto*next=obs_data_create_from_json(obs_data_get_json(old));obs_data_release(old);
   obs_data_set_double(next,"value_01",v);obs_source_update(bus,next);obs_data_release(next);
  };
  std::thread sender([&]{applyBus(.4);});sender.join();busOk&=waitPixel(102);
  for(int i=0;i<65;i++){pump();pixel(src);}
  busOk&=waitPixel(102);
  applyBus(0);busOk&=waitPixel(0);
  auto*cfg=obs_source_get_settings(src);busOk&=std::abs(obs_data_get_double(cfg,"param_amount")-.75)<.001;obs_data_release(cfg);
  obs_source_set_enabled(bus,false);busOk&=waitPixel(191);
  obs_source_set_enabled(bus,true);busOk&=waitPixel(0);
  applyBus(.6);busOk&=waitPixel(153);
  // A second source with the same control key must not overwrite this UUID.
  auto*other=obs_source_create("hypershader_control_bus","Other MIDI bus",nullptr,nullptr);
  if(other){
   auto*o=obs_data_create();obs_data_set_double(o,"value_01",1);obs_source_update(other,o);obs_data_release(o);
   busOk&=waitPixel(153);
   obs_source_remove(other);obs_source_release(other);
  }else busOk=false;
  auto*disabled=obs_data_create();obs_data_set_bool(disabled,"bus_active",false);obs_source_update(bus,disabled);obs_data_release(disabled);
  busOk&=waitPixel(191);
  auto*active=obs_data_create();obs_data_set_bool(active,"bus_active",true);obs_source_update(bus,active);obs_data_release(active);
  busOk&=waitPixel(153);
  auto*saved=obs_save_source(bus);
  obs_source_remove(bus);busOk&=waitPixel(191);obs_source_release(bus);bus=nullptr;
  pump();obs_wait_for_destroy_queue();pump();
  auto*restored=obs_load_source(saved);obs_data_release(saved);
  busOk&=restored&&QString::fromUtf8(obs_source_get_uuid(restored))==busUuid&&waitPixel(153);
  if(restored){obs_source_remove(restored);obs_source_release(restored);}
  busOk&=waitPixel(191);
  busOk&=call(command("SetModulation",{{"key","param_amount"},{"driver",0}})).value("ok").toBool();
 }
 check("EXTERNAL_CONTROL_BUS",busOk);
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
  // Same native key name on another source, including private filter.
  auto saveFilter=change;saveFilter.insert("operation","SaveLook");saveFilter.insert("name","Filter Look");
  bool filterKeys=call(saveFilter).value("ok").toBool();
  bindSlot(filter,1,"Filter Look");
  auto changeFilter=change;changeFilter.insert("values",QJsonObject{{"param_amount",.1}});
  filterKeys&=call(changeFilter).value("ok").toBool();
  auto privateKey=keyFor(filter,"effect.look_1_recall");
  filterKeys&=privateKey!=recallKey&&fire(privateKey);
  for(int i=0;i<15;i++){pump();pixel(src);}
  cfg=obs_source_get_settings(filter);filterKeys&=std::abs(obs_data_get_double(cfg,"param_amount")-.6)<.001;obs_data_release(cfg);
  cfg=obs_source_get_settings(src);filterKeys&=std::abs(obs_data_get_double(cfg,"param_amount")-.75)<.001;obs_data_release(cfg);
  obs_key_combination_t combo{0,OBS_KEY_F9};obs_hotkey_load_bindings(privateKey,&combo,1);
  auto*hotkeyData=obs_hotkeys_save_source(filter);
  auto*binding=obs_data_get_array(hotkeyData,"effect.look_1_recall");
  filterKeys&=binding&&obs_data_array_count(binding)==1;obs_data_array_release(binding);obs_data_release(hotkeyData);
  check("PRIVATE_LOOK_HOTKEY",filterKeys);
  fire(privateKey); // remove before queued execution
  auto removal=submit(change);
  obs_source_filter_remove(src,filter);obs_source_remove(filter);obs_source_release(filter);
  filterOk=listed&&fs.value("ready").toBool()&&fresult.value("ok").toBool()&&fvalue&&parent&&
     await(removal).value("error").toString()=="source_not_found";
 }
 check("FILTER_UUID",filterOk);
 // Manual clock must drive actual shader uniforms even without PCM,
 // and @audio bpm aliases must agree while real transients remain zero.
 auto*tcfg=obs_data_create();
 obs_data_set_string(tcfg,"shader_file","shaders/tests/tempo_probe.effect");
 obs_data_set_int(tcfg,"source_width",128);obs_data_set_int(tcfg,"source_height",128);
 obs_data_set_int(tcfg,"perf_tempo_mode",1);obs_data_set_double(tcfg,"perf_tempo_bpm",120);
 auto*tempo=obs_source_create("hypershader_source","Tempo fixture",tcfg,nullptr);obs_data_release(tcfg);
 bool tempoOk=tempo!=nullptr;
 if(tempo){
  obs_source_inc_showing(tempo);
  auto*props=obs_source_properties(tempo);
  auto*group=obs_properties_get(props,"tempo_grid_group");
  auto*grid=group?obs_property_group_content(group):nullptr;
  auto*mode=grid?obs_properties_get(grid,"perf_tempo_mode"):nullptr;
  auto*bpm=grid?obs_properties_get(grid,"perf_tempo_bpm"):nullptr;
  auto*rate=grid?obs_properties_get(grid,"perf_tempo_rate"):nullptr;
  auto*nudge=grid?obs_properties_get(grid,"perf_tempo_nudge"):nullptr;
  const bool nativeTempo=mode&&bpm&&rate&&nudge&&obs_property_get_type(mode)==OBS_PROPERTY_LIST&&obs_property_get_type(bpm)==OBS_PROPERTY_FLOAT&&obs_property_get_type(rate)==OBS_PROPERTY_LIST&&obs_property_get_type(nudge)==OBS_PROPERTY_INT;
  check("TEMPO_NATIVE_PROPERTIES",nativeTempo);tempoOk&=nativeTempo;
  obs_properties_destroy(props);
  auto getTempo=[&](){
   calldata_t cd;calldata_init(&cd);
   bool called=proc_handler_call(obs_source_get_proc_handler(tempo),"hypershader_tempo_status",&cd);
   QJsonObject m{{"valid",called&&calldata_bool(&cd,"valid")},{"bpm",calldata_float(&cd,"bpm")},{"phase",calldata_float(&cd,"phase")},{"bar",calldata_float(&cd,"bar")}};
   calldata_free(&cd);return m;
  };
  auto waitTempo=[&](double bpm){
   QElapsedTimer t;t.start();
   while(t.elapsed()<2500){
    pump();int green=-1,blue=-1;int red=pixel(tempo,&green,&blue);
    const auto m=getTempo();
    if(m.value("valid").toBool()&&std::abs(m.value("bpm").toDouble()-bpm)<.02&&
       std::abs(red-bpm*255/480)<=2&&std::abs(green-m.value("phase").toDouble()*255)<=2&&blue<=2)return true;
   }return false;
  };
  auto setTempo=[&](int mode,double bpm,int rate,int nudge){
   auto*d=obs_source_get_settings(tempo);obs_data_set_int(d,"perf_tempo_mode",mode);obs_data_set_double(d,"perf_tempo_bpm",bpm);
   obs_data_set_int(d,"perf_tempo_rate",rate);obs_data_set_int(d,"perf_tempo_nudge",nudge);obs_source_update(tempo,d);obs_data_release(d);
  };
  tempoOk&=waitTempo(120);
  const auto a=getTempo().value("phase").toDouble();
  QThread::msleep(110);pump();pixel(tempo);
  const auto b=getTempo().value("phase").toDouble();
  double delta=b-a;if(delta<0)delta+=1;
  tempoOk&=delta>.15&&delta<.45;
  setTempo(1,120,0,0);tempoOk&=waitTempo(60);
  setTempo(1,120,2,0);tempoOk&=waitTempo(240);
  setTempo(1,60,0,0);tempoOk&=waitTempo(30);
  double oldPhase=getTempo().value("phase").toDouble();
  setTempo(1,60,0,8);tempoOk&=waitTempo(30);
  // Wait a video tick so the new nudge has reached the graphics cache.
  for(int i=0;i<6;i++){pump();pixel(tempo);}
  double shift=getTempo().value("phase").toDouble()-oldPhase;if(shift<0)shift+=1;
  tempoOk&=shift>.45&&shift<.7;
  std::cout<<"VENDOR_TEMPO_PHASE_NUDGE="<<shift<<std::endl;
  setTempo(0,120,1,0);
  for(int i=0;i<12;i++){pump();pixel(tempo);}
  tempoOk&=pixel(tempo)==0&&!getTempo().value("valid").toBool();
  auto tap=[&](){
   calldata_t cd;calldata_init(&cd);
   bool called=proc_handler_call(obs_source_get_proc_handler(tempo),"hypershader_tempo_tap",&cd);
   const double bpm=called&&calldata_bool(&cd,"ready")?calldata_float(&cd,"bpm"):0;
   calldata_free(&cd);return bpm;
  };
  tempoOk&=tap()==0;QThread::msleep(500);double tapped=tap();
  tempoOk&=tapped>=110&&tapped<=125&&waitTempo(tapped);
  auto*d=obs_source_get_settings(tempo);
  tempoOk&=obs_data_get_int(d,"perf_tempo_mode")==1&&std::abs(obs_data_get_double(d,"perf_tempo_bpm")-tapped)<.01;
  obs_data_release(d);
  std::cout<<"VENDOR_TEMPO_TAPPED_BPM="<<tapped<<std::endl;
  obs_source_dec_showing(tempo);obs_source_remove(tempo);obs_source_release(tempo);
 }
 check("TEMPO_NATIVE_UNIFORMS",tempoOk);
 // A next-beat morph runs against the locked clock even in silence.
 auto*gridCfg=obs_source_get_settings(src);
 obs_data_set_int(gridCfg,"perf_tempo_mode",1);obs_data_set_double(gridCfg,"perf_tempo_bpm",120);
 obs_source_update(src,gridCfg);obs_data_release(gridCfg);
 for(int i=0;i<12;i++){pump();pixel(src);}
 auto gridMorph=submit(command("MorphLooks",{{"name","A"},{"seconds",.4},{"nextBeat",true}}));
 bool gridOk=await(gridMorph,2500).value("ok").toBool()&&waitPixel(64);
 check("TEMPO_LOCKED_NEXT_BEAT",gridOk);
 // Fill without pumping: bounded admission must reject excess work.
 std::vector<QJsonObject> tickets;
 for(int i=0;i<32;i++)tickets.push_back(submit({{"operation","ListInstances"}}));
 check("BACKPRESSURE",std::all_of(tickets.begin(),tickets.end(),[](const auto&j){return j.value("ok").toBool();})&&
   submit({{"operation","ListInstances"}}).value("error").toString()=="queue_full");
 for(auto&ticket:tickets)ok&=await(ticket).value("ok").toBool();
 obs_source_dec_showing(src);obs_source_remove(src);obs_source_release(src);pump();obs_wait_for_destroy_queue();pump();
 obs_shutdown();proc_handler_destroy(vendorPh);std::cout<<"VENDOR_PASS="<<ok<<std::endl;return ok?0:1;
}
