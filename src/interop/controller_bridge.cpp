#include <obs-module.h>
#include <util/platform.h>
#include <QCoreApplication>
#include <QThread>
#include <QTimer>
#include "controller_signals.h"
#ifdef HS_CONTROLLER_OSC
#include <QUdpSocket>
#include <QHostAddress>
#endif
#ifdef HS_CONTROLLER_ALSA
#include <alsa/asoundlib.h>
#endif
namespace {
QTimer *timer=nullptr;
int midiClient=-1,midiPort=-1,oscPort=0;
#ifdef HS_CONTROLLER_ALSA
snd_seq_t *midi=nullptr;
#endif
#ifdef HS_CONTROLLER_OSC
QUdpSocket *osc=nullptr;
#endif
void stopMidi(){
#ifdef HS_CONTROLLER_ALSA
 if(midi){snd_seq_close(midi);midi=nullptr;}
#endif
 midiClient=midiPort=-1;
 hs_controller_clear(HS_DRIVER_MIDI_CC);hs_controller_clear(HS_DRIVER_MIDI_NOTE);
}
void stopOsc(){
#ifdef HS_CONTROLLER_OSC
 delete osc;osc=nullptr;
#endif
 oscPort=0;hs_controller_clear(HS_DRIVER_OSC);
}
void tick(){
#if defined(HS_CONTROLLER_ALSA) || defined(HS_CONTROLLER_OSC)
 const auto now=os_gettime_ns()/1000000;
#endif
#ifdef HS_CONTROLLER_ALSA
 if(midi)for(int i=0;i<64;i++){
  snd_seq_event_t *event=nullptr;
  const int result=snd_seq_event_input(midi,&event);
  if(result<0){if(result!=-EAGAIN)stopMidi();break;}
  if(!event)break;
  if(event->type==SND_SEQ_EVENT_CONTROLLER&&event->data.control.param<128&&event->data.control.value>=0&&event->data.control.value<=127)
   hs_controller_publish(HS_DRIVER_MIDI_CC,event->data.control.channel,event->data.control.param,event->data.control.value/127.f,now);
  else if(event->type==SND_SEQ_EVENT_NOTEON||event->type==SND_SEQ_EVENT_NOTEOFF)
   hs_controller_publish(HS_DRIVER_MIDI_NOTE,event->data.note.channel,event->data.note.note,
     event->type==SND_SEQ_EVENT_NOTEOFF?0.f:event->data.note.velocity/127.f,now);
  snd_seq_free_event(event);
 }
#endif
#ifdef HS_CONTROLLER_OSC
 if(osc)for(int i=0;i<64&&osc->hasPendingDatagrams();i++){
  unsigned char packet[256];QHostAddress sender;
  const auto size=osc->pendingDatagramSize();
  const auto got=osc->readDatagram(reinterpret_cast<char*>(packet),sizeof packet,&sender);
  unsigned slot=0;float value=0;
  if(size==got&&got>0&&sender.isLoopback()&&hs_osc_decode(packet,size_t(got),&slot,&value))
   hs_controller_publish(HS_DRIVER_OSC,0,slot,value,now);
 }
#endif
 if(midiClient<0&&!oscPort&&timer)timer->stop();
}
void control(void*,calldata_t*cd){
 calldata_set_bool(cd,"ok",false);
 if(!QCoreApplication::instance()||QThread::currentThread()!=QCoreApplication::instance()->thread())return;
 const long long action=calldata_int(cd,"action"),port=calldata_int(cd,"port");
 (void)port;
 bool ok=true;
 switch(action){
 case 0:break;
 case 1:
#ifdef HS_CONTROLLER_ALSA
  if(!midi){
   snd_seq_t *candidate=nullptr;
   if(snd_seq_open(&candidate,"default",SND_SEQ_OPEN_INPUT,SND_SEQ_NONBLOCK)<0){ok=false;break;}
   snd_seq_set_client_name(candidate,"HyperShader MIDI");
   const int id=snd_seq_create_simple_port(candidate,"Control input",SND_SEQ_PORT_CAP_WRITE|SND_SEQ_PORT_CAP_SUBS_WRITE,
      SND_SEQ_PORT_TYPE_APPLICATION|SND_SEQ_PORT_TYPE_MIDI_GENERIC);
   if(id<0){snd_seq_close(candidate);ok=false;break;}
   stopMidi();midi=candidate;midiClient=snd_seq_client_id(midi);midiPort=id;
  }
#else
  ok=false;
#endif
  break;
 case 2:stopMidi();break;
 case 3:
#ifdef HS_CONTROLLER_OSC
  if(port<1024||port>65535){ok=false;break;}
  if(oscPort!=port){
   auto *candidate=new QUdpSocket;
   if(!candidate->bind(QHostAddress::LocalHost,quint16(port),QUdpSocket::DontShareAddress)){delete candidate;ok=false;break;}
   stopOsc();osc=candidate;oscPort=int(port);
  }
#else
  ok=false;
#endif
  break;
 case 4:stopOsc();break;
 default:ok=false;
 }
 if(midiClient>=0||oscPort){
  if(!timer){timer=new QTimer;timer->setInterval(10);QObject::connect(timer,&QTimer::timeout,timer,tick);}
  if(!timer->isActive())timer->start();
 }else if(timer)timer->stop();
#ifdef HS_CONTROLLER_ALSA
 calldata_set_bool(cd,"midi_available",true);
#endif
#ifdef HS_CONTROLLER_OSC
 calldata_set_bool(cd,"osc_available",true);
#endif
 calldata_set_int(cd,"midi_client",midiClient);calldata_set_int(cd,"midi_port",midiPort);
 calldata_set_int(cd,"osc_port",oscPort);calldata_set_bool(cd,"ok",ok);
}
}
extern "C" void hs_controller_bridge_init(){
 proc_handler_add(obs_get_proc_handler(),"void hypershader_controller_bridge(int action, int port, out bool ok, out bool midi_available, out bool osc_available, out int midi_client, out int midi_port, out int osc_port)",control,nullptr);
}
extern "C" void hs_controller_bridge_free(){
 if(timer){timer->stop();delete timer;timer=nullptr;}
 stopMidi();stopOsc();
}
