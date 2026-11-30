#include "data_driver.h"
#include "sight_tensor_signal.h"
#include <vector>
#include <atomic>
#include <memory>
#include <obs.h>
#include <util/platform.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
static bool validUuid(const char *id){
    if(!id||std::strlen(id)!=36)return false;
    for(int i=0;i<36;++i){
        char c=id[i];
        if(i==8||i==13||i==18||i==23){if(c!='-')return false;}
        else if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    }
    return true;
}
static urlsource_snapshot_v1_fn resolveReader(){
    auto *module=obs_get_module("obs-urlsource");
    return module?reinterpret_cast<urlsource_snapshot_v1_fn>(os_dlsym(obs_get_module_lib(module),"urlsource_snapshot_v1")):nullptr;
}
static bool parseScalar(const char *data,size_t n,float &value){
    if(n<2||data[n-1]!='\0'||std::memchr(data,'\0',n-1))return false;
    if(!std::strcmp(data,"true")){value=1;return true;}
    if(!std::strcmp(data,"false")){value=0;return true;}
    if(data[0]!='-'&&(data[0]<'0'||data[0]>'9'))return false;
    // Provider emits valid JSON. Reject nonnumeric tokens and overflow;
    // use the classic locale regardless of the OBS UI locale.
    std::istringstream stream(std::string(data,n-1));
    stream.imbue(std::locale::classic());
    stream>>std::noskipws>>value;
    return !stream.fail()&&stream.eof()&&std::isfinite(value);
}
static bool sameKey(const hs_data_key &a,const hs_data_key &b){
    return a.age_ms==b.age_ms&&a.tensor_kind==b.tensor_kind&&a.tensor_metric==b.tensor_metric&&!std::strcmp(a.uuid,b.uuid);
}
static bool sameProvider(const hs_data_key&a,const hs_data_key&b){
    return a.tensor_kind==b.tensor_kind&&!std::strcmp(a.uuid,b.uuid);
}
static bool readTensor(const hs_data_key& key,sight_tensor_v1& snap,std::vector<uint8_t>& data){
    std::unique_ptr<obs_source_t,decltype(&obs_source_release)> source(obs_get_source_by_uuid(key.uuid),obs_source_release);
    if(!source)return false;
    bool ok=false;
    const char* id=obs_source_get_id(source.get());
    if(id&&!obs_source_removed(source.get())&&obs_source_enabled(source.get())&&!strcmp(id,HS_TENSOR_SOURCE_ID)){
        if(data.size()!=SIGHT_TENSOR_MAX_BYTES)data.resize(SIGHT_TENSOR_MAX_BYTES);
        snap={};snap.abi_version=1;snap.struct_size=sizeof(snap);
        calldata_t args;calldata_init(&args);
        calldata_set_ptr(&args,"snapshot",&snap);calldata_set_ptr(&args,"data",data.data());
        calldata_set_int(&args,"capacity",data.size());calldata_set_int(&args,"kind",key.tensor_kind);
        calldata_set_int(&args,"max_age_ms",1000);
        auto*proc=obs_source_get_proc_handler(source.get());
        if(proc&&proc_handler_call(proc,"sight_tensor_read_v1",&args))calldata_get_bool(&args,"available",&ok);
        calldata_free(&args);
    }
    return ok;
}
static bool readSdTensor(const hs_data_key& key,sight_sd_tensor_v1& snap,std::vector<uint8_t>& data){
    std::unique_ptr<obs_source_t,decltype(&obs_source_release)> source(obs_get_source_by_uuid(key.uuid),obs_source_release);
    if(!source||obs_source_removed(source.get())||!obs_source_enabled(source.get())||
       !hs_sd_tensor_source(obs_source_get_id(source.get())))return false;
    data.resize(SIGHT_SD_TENSOR_MAX_BYTES);
    snap={};snap.abi_version=1;snap.struct_size=sizeof(snap);
    calldata_t args;calldata_init(&args);
    calldata_set_ptr(&args,"snapshot",&snap);calldata_set_ptr(&args,"data",data.data());
    calldata_set_int(&args,"capacity",data.size());calldata_set_int(&args,"max_age_ms",1000);
    bool ok=false;auto*proc=obs_source_get_proc_handler(source.get());
    if(proc&&proc_handler_call(proc,"sight_sd_tensor_read_v1",&args))calldata_get_bool(&args,"available",&ok);
    calldata_free(&args);return ok;
}
struct TextureFrame {
    sight_sd_tensor_v1 header{};
    std::vector<float> rgba;
    uint64_t revision=0;
};
static uint64_t steadyNs(){
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count());
}
static bool recentDemand(uint64_t now,uint64_t demand){return demand&&now>=demand&&now-demand<=400000000;}
struct Entry {
    hs_data_key key{};
    hs_data_sample sample{};
    Clock::time_point deadline{};
};
struct hs_data_driver {
    std::mutex mutex;
    std::condition_variable cv;
    std::thread thread;
    bool stop=false;
    std::array<Entry,HS_DATA_MAX_KEYS> entries{};
    size_t count=0;
    uint64_t generation=0;
    hs_data_key texture_key{};
    std::shared_ptr<const TextureFrame> texture_frame;
    std::atomic<uint64_t> texture_demand_ns{0},texture_config_epoch{0};
    uint64_t texture_revision=0; // worker only

    std::atomic<uint64_t> tensor_demand_ns{0};
    urlsource_snapshot_v1_fn fixture=nullptr;
    void run(){
        std::vector<uint8_t> tensorBytes;
        std::unique_lock<std::mutex> lock(mutex);
        while(!stop){
            cv.wait(lock,[&]{return stop||count||texture_key.uuid[0];});
            if(stop)break;
            auto next=entries;const auto size=count;const auto revision=generation;
            const auto tex_key=texture_key;
            auto old_texture=texture_frame;
            std::shared_ptr<const TextureFrame> next_texture;
            lock.unlock();
            bool texture_polled=false;
            const bool texture_wanted=tex_key.uuid[0]&&recentDemand(steadyNs(),texture_demand_ns.load(std::memory_order_relaxed));
            auto consume_texture=[&](bool valid,const sight_sd_tensor_v1& snap){
                texture_polled=true;
                const auto now=steadyNs();
                if(!valid||!snap.published_ns||now<snap.published_ns||now-snap.published_ns>=1000000000||now>=snap.expires_ns)return;
                if(old_texture&&old_texture->header.sequence==snap.sequence&&
                   old_texture->header.meta.stream==snap.meta.stream&&old_texture->header.meta.epoch==snap.meta.epoch&&
                   old_texture->header.published_ns==snap.published_ns){
                    next_texture=old_texture;return;
                }
                try{
                    auto f=std::make_shared<TextureFrame>();
                    if(!hs_sd_tensor_rgba(snap,tensorBytes.data(),tensorBytes.size(),f->rgba))return;
                    f->header=snap;f->revision=++texture_revision;next_texture=std::move(f);
                }catch(...){next_texture.reset();}
            };
            // One poll per provider UUID, even when consumers use different
            // freshness windows. Each cache entry gets its own expiry.
            for(size_t i=0;i<size;++i){
                auto &e=next[i];
                bool reused=false;
                for(size_t j=0;j<i;++j)if(sameProvider(e.key,next[j].key)){reused=true;break;}
                if(reused)continue;
                const auto start=Clock::now();
                if(e.key.tensor_kind){
                    sight_tensor_v1 snapshot{};sight_sd_tensor_v1 sd_snapshot{};bool valid=false;
                    const bool sd=e.key.tensor_kind==HS_SD_TENSOR_KIND;
                    const auto start_ns=uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(start.time_since_epoch()).count());
                    const auto demand=tensor_demand_ns.load(std::memory_order_relaxed);
                    // A configured but unrendered shader must not keep a
                    // hidden neural decoder resident indefinitely.
                    const bool shared_texture=sd&&texture_wanted&&sameProvider(e.key,tex_key);
                    if(recentDemand(start_ns,demand)||shared_texture){
                        try{valid=sd?readSdTensor(e.key,sd_snapshot,tensorBytes):readTensor(e.key,snapshot,tensorBytes);}catch(...){valid=false;}
                    }
                    const auto now=Clock::now();
                    const auto ns=uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count());
                    const auto published=sd?sd_snapshot.published_ns:snapshot.published_ns;
                    const auto elapsed=valid&&published&&ns>=published?(ns-published)/1000000:UINT64_MAX;
                    if(sd&&(!sd_snapshot.expires_ns||ns>=sd_snapshot.expires_ns))valid=false;
                    if(shared_texture)consume_texture(valid,sd_snapshot);
                    for(size_t j=i;j<size;++j)if(sameProvider(e.key,next[j].key)){
                        auto& item=next[j];float value=0;const auto limit=uint64_t(item.key.age_ms);
                        item.sample={valid&&elapsed<limit&&(sd?
                            hs_sd_tensor_signal(sd_snapshot,tensorBytes.data(),tensorBytes.size(),item.key.tensor_metric,value):
                            hs_tensor_signal(snapshot,tensorBytes.data(),tensorBytes.size(),item.key.tensor_kind,item.key.tensor_metric,value)),value};
                        item.deadline=item.sample.valid?now+std::chrono::milliseconds(limit-elapsed):now;
                        if(sd&&item.sample.valid)item.deadline=std::min(item.deadline,now+std::chrono::nanoseconds(sd_snapshot.expires_ns-ns));
                    }
                    continue;
                }
                char buffer[128]={};uint64_t seq=0,elapsed=0;float value=0;bool ok=false;
                try{
                    auto reader=fixture?fixture:resolveReader();
                    const auto n=reader?reader(e.key.uuid,buffer,sizeof buffer,&seq,&elapsed):0;
                    ok=n&&n<=sizeof buffer&&seq&&parseScalar(buffer,n,value);
                }catch(...){ok=false;}
                for(size_t j=i;j<size;++j)if(sameProvider(e.key,next[j].key)){
                    auto &item=next[j];const auto limit=static_cast<uint64_t>(item.key.age_ms);
                    item.sample={ok&&elapsed<limit,value};
                    item.deadline=item.sample.valid?start+std::chrono::milliseconds(limit-elapsed):start;
                }
            }
            if(texture_wanted&&!texture_polled){
                sight_sd_tensor_v1 snap{};bool valid=false;
                try{valid=readSdTensor(tex_key,snap,tensorBytes);}catch(...){valid=false;}
                consume_texture(valid,snap);
            }
            lock.lock();
            if(generation==revision&&!stop){entries=next;texture_frame=std::move(next_texture);}
            cv.wait_for(lock,100ms,[&]{return stop||generation!=revision;});
        }
    }
};
extern "C" hs_data_driver *hs_data_driver_create(void){
    try{return new hs_data_driver;}catch(...){return nullptr;}
}
#ifdef HS_DATA_DRIVER_TEST
extern "C" hs_data_driver *hs_data_driver_create_for_test(urlsource_snapshot_v1_fn reader){
    auto *d=hs_data_driver_create();if(d)d->fixture=reader;return d;
}
#endif
extern "C" void hs_data_driver_destroy(hs_data_driver *d){
    if(!d)return;
    {std::lock_guard<std::mutex> lock(d->mutex);d->stop=true;d->cv.notify_all();}
    if(d->thread.joinable())d->thread.join();
    delete d;
}
extern "C" void hs_data_driver_configure_texture(hs_data_driver*d,const char*uuid){
    if(!d)return;
    hs_data_key key{};
    if(validUuid(uuid)){std::memcpy(key.uuid,uuid,37);key.tensor_kind=HS_SD_TENSOR_KIND;key.age_ms=1000;}
    std::lock_guard<std::mutex> lock(d->mutex);
    if(sameKey(key,d->texture_key))return;
    d->texture_key=key;d->texture_frame.reset();d->texture_demand_ns=0;++d->generation;++d->texture_config_epoch;
    if(key.uuid[0]&&!d->thread.joinable()){
        try{d->thread=std::thread([d]{d->run();});}catch(...){d->texture_key={};}
    }
    d->cv.notify_all();
}
extern "C" bool hs_data_driver_upload_texture(hs_data_driver*d,gs_texture_t**tex,uint64_t*revision){
    if(!d||!tex||!revision)return false;
    d->texture_demand_ns.store(steadyNs(),std::memory_order_relaxed);
    std::shared_ptr<const TextureFrame> frame;
    uint64_t epoch=0;
    {
        std::unique_lock<std::mutex> lock(d->mutex,std::try_to_lock);
        if(!lock||!d->texture_key.uuid[0])return false;
        frame=d->texture_frame;epoch=d->texture_config_epoch;
    }
    const auto fresh=[&]{
        const auto now=steadyNs();
        return frame&&d->texture_config_epoch==epoch&&now<frame->header.expires_ns&&
            now>=frame->header.published_ns&&now-frame->header.published_ns<1000000000;
    };
    if(!fresh())return false;
    const auto w=frame->header.meta.width,h=frame->header.meta.height;
    if(*tex&&*revision==frame->revision)return fresh();
    if(*tex&&(gs_texture_get_width(*tex)!=w||gs_texture_get_height(*tex)!=h)){
        gs_texture_destroy(*tex);*tex=nullptr;
    }
    if(!*tex)*tex=gs_texture_create(w,h,GS_RGBA32F,1,nullptr,GS_DYNAMIC);
    if(!*tex)return false;
    gs_texture_set_image(*tex,reinterpret_cast<const uint8_t*>(frame->rgba.data()),w*16,false);
    *revision=frame->revision;
    return fresh();
}
extern "C" void hs_data_driver_configure_many(hs_data_driver *d,const hs_data_key *keys,size_t count){
    if(!d)return;
    std::array<Entry,HS_DATA_MAX_KEYS> next{};size_t size=0;
    for(size_t i=0;keys&&i<std::min(count,size_t(HS_DATA_MAX_KEYS));++i){
        if(!std::memchr(keys[i].uuid,0,sizeof keys[i].uuid)||!validUuid(keys[i].uuid))continue;
        hs_data_key key=keys[i];key.age_ms=std::clamp(key.age_ms,100,key.tensor_kind?1000:60000);
        bool duplicate=false;
        for(size_t j=0;j<size;++j)duplicate|=sameKey(key,next[j].key);
        if(!duplicate)next[size++].key=key;
    }
    std::lock_guard<std::mutex> lock(d->mutex);
    bool same=size==d->count;
    for(size_t i=0;i<size&&same;++i)same=sameKey(next[i].key,d->entries[i].key);
    if(same)return;
    // Retain unaffected cached providers when adding/removing a route.
    for(size_t i=0;i<size;++i)for(size_t j=0;j<d->count;++j)
        if(sameKey(next[i].key,d->entries[j].key)){next[i]=d->entries[j];break;}
    d->entries=next;d->count=size;++d->generation;
    if(size&&!d->thread.joinable()){
        try{d->thread=std::thread([d]{d->run();});}
        catch(...){d->count=0;}
    }
    d->cv.notify_all();
}
extern "C" void hs_data_driver_read_many(hs_data_driver *d,const hs_data_key *keys,size_t count,hs_data_sample *samples){
    if(!samples)return;
    count=std::min(count,size_t(HS_DATA_MAX_KEYS));
    for(size_t i=0;i<count;++i)samples[i]={};
    if(!d||!keys||!count)return;
    for(size_t i=0;i<count;++i)if(keys[i].tensor_kind){
        d->tensor_demand_ns.store(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
            Clock::now().time_since_epoch()).count()),std::memory_order_relaxed);break;
    }
    std::unique_lock<std::mutex> lock(d->mutex,std::try_to_lock);
    if(!lock)return;
    const auto now=Clock::now();
    for(size_t i=0;i<count;++i){
        if(!std::memchr(keys[i].uuid,0,sizeof keys[i].uuid))continue;
        auto key=keys[i];key.age_ms=std::clamp(key.age_ms,100,key.tensor_kind?1000:60000);
        for(size_t j=0;j<d->count;++j){
            const auto &e=d->entries[j];
            if(sameKey(key,e.key)&&e.sample.valid&&now<e.deadline){samples[i]=e.sample;break;}
        }
    }
}
extern "C" void hs_data_driver_configure(hs_data_driver *d,const char *id,int age){
    hs_data_key key{};
    if(validUuid(id))std::memcpy(key.uuid,id,37);
    key.age_ms=age;hs_data_driver_configure_many(d,&key,1);
}
extern "C" bool hs_data_driver_read(hs_data_driver *d,const char *id,int age,float *value){
    if(!value||!validUuid(id))return false;
    hs_data_key key{};std::memcpy(key.uuid,id,37);key.age_ms=age;
    hs_data_sample sample{};hs_data_driver_read_many(d,&key,1,&sample);
    if(sample.valid)*value=sample.value;
    return sample.valid;
}
