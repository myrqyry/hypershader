#include "data_driver.h"
#include <obs.h>
#include <util/platform.h>
#include <algorithm>
#include <array>
#include <vector>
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
// Called only on the worker, with no driver mutex held. A source ref
// protects the handler; never keep the source alive between polls.
static bool readGesturePair(const char *uuid,float *x,float *y){
    auto *source=obs_get_source_by_uuid(uuid);
    if(!source)return false;
    bool ok=false;
    if(!obs_source_removed(source)&&!std::strcmp(obs_source_get_id(source),"jkps.key-overlay")){
        calldata_t args;calldata_init(&args);
        auto *handler=obs_source_get_proc_handler(source);
        double a=0,b=0;
        ok=handler&&proc_handler_call(handler,"jkps_gesture_read_v1",&args)&&calldata_bool(&args,"valid")&&
            calldata_get_float(&args,"x",&a)&&calldata_get_float(&args,"y",&b)&&
            std::isfinite(a)&&std::isfinite(b)&&a>=0&&a<=1&&b>=0&&b<=1;
        if(ok){*x=static_cast<float>(a);*y=static_cast<float>(b);}
        calldata_free(&args);
    }
    obs_source_release(source);return ok;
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
struct Request {
    std::string uuid;
    int age=5000,channel=0;
    bool operator==(const Request& other)const{return uuid==other.uuid&&age==other.age&&channel==other.channel;}
};
struct Sample {
    Request key;
    bool valid=false;
    float value=0;
    Clock::time_point deadline{},next{};
};
struct hs_data_driver {
    std::mutex mutex;
    std::condition_variable cv;
    std::thread thread;
    bool stop=false;
    uint64_t generation=0;
    std::vector<Sample> samples;
    urlsource_snapshot_v1_fn fixture=nullptr;
    bool (*gestureFixture)(const char *,int,float *)=nullptr;
    void run(){
        std::unique_lock<std::mutex> lock(mutex);
        while(!stop){
            cv.wait(lock,[&]{return stop||!samples.empty();});
            if(stop)break;
            const auto revision=generation;
            auto next=samples;
            lock.unlock();
            // A UUID is sampled once per cycle. Both gesture axes come
            // from the same producer snapshot, even with several mappings.
            const auto start=Clock::now();
            struct Pair {std::string uuid;float x=0,y=0;bool ok=false;};
            std::array<Pair,HS_DATA_MAX_REQUESTS> pairs{};
            size_t pairCount=0;
            auto wake=start+100ms;
            for(auto &s:next){
                const auto &key=s.key;
                if(start<s.next){wake=std::min(wake,s.next);continue;}
                const auto sampleStart=Clock::now();
                uint64_t elapsed=0;
                float value=0;
                bool ok=false;
                try{
                    if(key.channel){
                        if(gestureFixture){
                            ok=gestureFixture(key.uuid.c_str(),key.channel,&value);
                        }else{
                            auto i=std::find_if(pairs.begin(),pairs.begin()+pairCount,[&](const Pair&p){return p.uuid==key.uuid;});
                            if(i==pairs.begin()+pairCount){
                                i=pairs.begin()+pairCount++;i->uuid=key.uuid;
                                i->ok=readGesturePair(key.uuid.c_str(),&i->x,&i->y);
                            }
                            ok=i->ok;value=key.channel==1?i->x:i->y;
                        }
                        ok=ok&&std::isfinite(value)&&value>=0&&value<=1;
                    }else{
                        char buffer[128]={};uint64_t seq=0;
                        auto reader=fixture?fixture:resolveReader();
                        const auto n=reader?reader(key.uuid.c_str(),buffer,sizeof buffer,&seq,&elapsed):0;
                        ok=n&&n<=sizeof buffer&&seq&&elapsed<static_cast<uint64_t>(key.age)&&parseScalar(buffer,n,value);
                    }
                }catch(...){ok=false;}
                s.valid=ok;s.value=value;
                s.deadline=ok?sampleStart+std::chrono::milliseconds(key.age-elapsed):sampleStart;
                s.next=start+(key.channel?16ms:100ms);
                wake=std::min(wake,s.next);
            }
            lock.lock();
            if(generation==revision&&!stop)samples=std::move(next);
            cv.wait_until(lock,std::max(wake,Clock::now()+1ms),[&]{return stop||generation!=revision;});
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
extern "C" void hs_data_driver_set_gesture_reader_for_test(hs_data_driver *d,bool (*reader)(const char *,int,float *)){
    if(d&&!d->thread.joinable())d->gestureFixture=reader;
}
#endif
extern "C" void hs_data_driver_destroy(hs_data_driver *d){
    if(!d)return;
    {std::lock_guard<std::mutex> lock(d->mutex);d->stop=true;d->cv.notify_all();}
    if(d->thread.joinable())d->thread.join();
    delete d;
}
extern "C" void hs_data_driver_configure(hs_data_driver *d,const char *id,int age){
    hs_data_driver_configure_channel(d,id,age,0);
}
extern "C" void hs_data_driver_configure_channel(hs_data_driver *d,const char *id,int age,int channel){
    const hs_data_request req={id,age,channel};
    hs_data_driver_configure_many(d,&req,1);
}
extern "C" void hs_data_driver_configure_many(hs_data_driver *d,const hs_data_request *requests,size_t count){
    if(!d)return;
    try{
        std::vector<Sample> next;
        for(size_t i=0;requests&&i<std::min(count,size_t(HS_DATA_MAX_REQUESTS));++i){
            const auto &r=requests[i];
            if(!validUuid(r.uuid)||r.channel<0||r.channel>2)continue;
            Request key{r.uuid,std::clamp(r.age_ms,100,60000),r.channel};
            if(std::none_of(next.begin(),next.end(),[&](const Sample&s){return s.key==key;}))next.push_back({std::move(key)});
        }
        std::lock_guard<std::mutex> lock(d->mutex);
        if(next.size()==d->samples.size()&&std::equal(next.begin(),next.end(),d->samples.begin(),[](const Sample&a,const Sample&b){return a.key==b.key;}))return;
        // Preserve unaffected caches on edits, but re-poll together so a
        // newly added gesture axis shares the existing axis's next sample.
        for(auto &s:next){
            auto i=std::find_if(d->samples.begin(),d->samples.end(),[&](const Sample&old){return s.key==old.key;});
            if(i!=d->samples.end())s=*i;
            s.next={};
        }
        d->samples=std::move(next);++d->generation;
        if(!d->samples.empty()&&!d->thread.joinable()){
            try{d->thread=std::thread([d]{d->run();});}
            catch(...){d->samples.clear();}
        }
        d->cv.notify_all();
    }catch(...){}
}
extern "C" void hs_data_driver_snapshot(hs_data_driver *d,hs_data_snapshot *out){
    if(!out)return;
    out->count=0;
    if(!d)return;
    std::unique_lock<std::mutex> lock(d->mutex,std::try_to_lock);
    if(!lock)return;
    const auto now=Clock::now();
    for(const auto &s:d->samples)if(s.valid&&now<s.deadline&&out->count<HS_DATA_MAX_REQUESTS){
        auto &v=out->items[out->count++];
        std::memcpy(v.uuid,s.key.uuid.c_str(),37);
        v.age_ms=s.key.age;v.channel=s.key.channel;v.value=s.value;
    }
}
extern "C" bool hs_data_snapshot_read(const hs_data_snapshot *snapshot,const char *id,int age,int channel,float *value){
    if(!snapshot||!id||!value)return false;
    for(size_t i=0;i<std::min(snapshot->count,size_t(HS_DATA_MAX_REQUESTS));++i){
        const auto &s=snapshot->items[i];
        if(s.channel==channel&&s.age_ms==std::clamp(age,100,60000)&&!std::strcmp(s.uuid,id)){*value=s.value;return true;}
    }
    return false;
}
extern "C" bool hs_data_driver_read(hs_data_driver *d,const char *id,int age,float *value){
    return hs_data_driver_read_channel(d,id,age,0,value);
}
extern "C" bool hs_data_driver_read_channel(hs_data_driver *d,const char *id,int age,int channel,float *value){
    hs_data_snapshot snapshot{};hs_data_driver_snapshot(d,&snapshot);
    return hs_data_snapshot_read(&snapshot,id,age,channel,value);
}
