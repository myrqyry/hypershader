#include "control_bus.h"
#include <obs-module.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>
namespace {
constexpr unsigned Limit=32;
constexpr uint32_t Valid=UINT32_C(1)<<16;
struct Bus;
struct Entry {
 std::atomic<uint64_t> seq{0},hi{0},lo{0};
 std::atomic<uint32_t> values[HS_BUS_VALUES]{};
 Bus *owner=nullptr; // only under writers
};
Entry entries[Limit];
std::mutex writers; // settings/signal callbacks only, never a render reader
struct Bus {
 obs_source_t *source;
 hs_bus_key key{};
 int index=-1;
 bool removed=false,enabled=true,active=true;
 uint32_t last[HS_BUS_VALUES]{};
};
void begin(Entry&e){e.seq.fetch_add(1,std::memory_order_seq_cst);}
void end(Entry&e){e.seq.fetch_add(1,std::memory_order_seq_cst);}
void clear(Bus*b){
 if(b->index<0)return;
 auto&e=entries[b->index];
 begin(e);e.hi.store(0,std::memory_order_seq_cst);e.lo.store(0,std::memory_order_seq_cst);
 for(auto&v:e.values)v.store(0,std::memory_order_seq_cst);
 end(e);e.owner=nullptr;b->index=-1;
}
void publish(Bus*b){
 if(b->removed||!b->enabled||!b->active||(!b->key.hi&&!b->key.lo)){clear(b);return;}
 const bool attach=b->index<0;
 if(attach){
  // Reject duplicate identities instead of allowing a stale owner to
  // race a newly loaded source. Normal OBS UUIDs are unique.
  for(auto&e:entries)if(e.owner&&e.owner->key.hi==b->key.hi&&e.owner->key.lo==b->key.lo)return;
  for(unsigned i=0;i<Limit;i++)if(!entries[i].owner){entries[i].owner=b;b->index=int(i);break;}
  if(b->index<0)return; // bounded: retry on the next settings update
 }
 auto&e=entries[b->index];
 if(attach){begin(e);e.hi.store(b->key.hi,std::memory_order_seq_cst);e.lo.store(b->key.lo,std::memory_order_seq_cst);}
 // The sequence guards identity and lifetime, not each fader update.
 // Individual slots are independent atomic values, so an ordinary
 // input update never makes the render reader discard the sample.
 for(unsigned i=0;i<HS_BUS_VALUES;i++)
  if(e.values[i].load(std::memory_order_relaxed)!=b->last[i])
   e.values[i].store(b->last[i],std::memory_order_seq_cst);
 if(attach)end(e);
}
void update(void*opaque,obs_data_t*settings){
 auto*b=static_cast<Bus*>(opaque);
 std::lock_guard<std::mutex> guard(writers);
 if(b->removed)return;
 // Read once per external settings update; no shader compilation, graphics
 // acquisition, task queue, texture, or source_update inside this callback.
 b->active=obs_data_get_bool(settings,"bus_active");
 for(unsigned i=0;i<HS_BUS_VALUES;i++){
  char name[16];snprintf(name,sizeof name,"value_%02u",i+1);
  const double value=obs_data_get_double(settings,name);
  b->last[i]=std::isfinite(value)&&value>=0&&value<=1?
   Valid|static_cast<uint32_t>(std::lround(value*65535.)):0;
 }
 publish(b);
}
void removed(void*opaque,calldata_t*){
 auto*b=static_cast<Bus*>(opaque);std::lock_guard<std::mutex> guard(writers);
 b->removed=true;clear(b);
}
void enabled(void*opaque,calldata_t*cd){
 auto*b=static_cast<Bus*>(opaque);std::lock_guard<std::mutex> guard(writers);
 b->enabled=calldata_bool(cd,"enabled");publish(b);
}
void* create(obs_data_t*settings,obs_source_t*source){
 auto*b=new(std::nothrow) Bus{source};
 if(!b)return nullptr;
 // libobs sets enabled=true after the create callback returns.
 b->enabled=true;
 hs_bus_key_decode(obs_source_get_uuid(source),&b->key);
 auto*signals=obs_source_get_signal_handler(source);
 signal_handler_connect(signals,"remove",removed,b);
 signal_handler_connect(signals,"enable",enabled,b);
 update(b,settings);return b;
}
void destroy(void*opaque){
 auto*b=static_cast<Bus*>(opaque);
 auto*signals=obs_source_get_signal_handler(b->source);
 signal_handler_disconnect(signals,"remove",removed,b);
 signal_handler_disconnect(signals,"enable",enabled,b);
 {std::lock_guard<std::mutex> guard(writers);clear(b);}
 delete b;
}
const char*name(void*){return "HyperShader Control Bus";}
void defaults(obs_data_t*s){
 obs_data_set_default_bool(s,"bus_active",true);
 for(unsigned i=0;i<HS_BUS_VALUES;i++){
  char key[16];snprintf(key,sizeof key,"value_%02u",i+1);
  obs_data_set_default_double(s,key,0.);
 }
}
obs_properties_t*properties(void*){
 auto*p=obs_properties_create();
 obs_properties_add_text(p,"bus_info","Map these controls in obs-midi-mg, Advanced Scene Switcher, or any OBS settings controller. This source produces no video or audio.",OBS_TEXT_INFO);
 obs_properties_add_bool(p,"bus_active","Publish control values");
 for(unsigned i=0;i<HS_BUS_VALUES;i++){
  char key[16],label[32];snprintf(key,sizeof key,"value_%02u",i+1);snprintf(label,sizeof label,"Control %02u",i+1);
  obs_properties_add_float_slider(p,key,label,0.,1.,.001);
 }
 return p;
}
}
extern "C" bool hs_bus_read(hs_bus_key key,unsigned number,float*out){
 if((!key.hi&&!key.lo)||number>=HS_BUS_VALUES||!out)return false;
 for(auto&e:entries){
  const auto seq=e.seq.load(std::memory_order_seq_cst);
  if(seq&1)continue;
  if(e.hi.load(std::memory_order_seq_cst)!=key.hi||e.lo.load(std::memory_order_seq_cst)!=key.lo)continue;
  const auto v=e.values[number].load(std::memory_order_seq_cst);
  if(e.seq.load(std::memory_order_seq_cst)!=seq||!(v&Valid))return false;
  *out=float(v&65535u)/65535.f;return true;
 }
 return false;
}
extern "C" void hs_register_control_bus(){
 static obs_source_info info{};
 info.id=HS_BUS_SOURCE_ID;info.type=OBS_SOURCE_TYPE_INPUT;
 // A nonzero flag makes this discoverable by obs-midi-mg's all-input
 // enumeration, without VIDEO (which would defer updates to video tick).
 info.output_flags=OBS_SOURCE_DO_NOT_DUPLICATE;
 info.get_name=name;info.create=create;info.destroy=destroy;info.update=update;
 info.get_defaults=defaults;info.get_properties=properties;
 obs_register_source(&info);
}
