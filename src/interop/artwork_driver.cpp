#include "artwork_driver.h"
#include <obs.h>
#include <util/platform.h>
#include <chrono>
#include <cstring>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

using namespace std::chrono_literals;
struct hs_artwork_driver {
    std::mutex mutex;
    std::condition_variable cv;
    std::thread worker;
    std::string uuid;
    bool stop=false;
    uint64_t generation=0;
    synapse_artwork_palette_v1 palette{};
    void run(){
        std::unique_lock lock(mutex);
        while(!stop){
            cv.wait(lock,[&]{return stop||!uuid.empty();});
            if(stop)break;
            auto id=uuid;auto revision=generation;
            lock.unlock();
            synapse_artwork_palette_v1 next{};
            auto *module=obs_get_module("jkps-overlay");
            auto read=module?reinterpret_cast<synapse_artwork_palette_reader_v1>(
                os_dlsym(obs_get_module_lib(module),"jkps_artwork_palette_v1")):nullptr;
            auto *source=obs_get_source_by_uuid(id.c_str());
            const bool ok=source&&!obs_source_removed(source)&&obs_source_enabled(source)&&
                obs_source_showing(source)&&read&&read(id.c_str(),&next,sizeof(next))&&
                synapse_artwork_palette_valid(&next,os_gettime_ns());
            if(source)obs_source_release(source);
            lock.lock();
            if(!stop&&revision==generation)palette=ok?next:synapse_artwork_palette_v1{};
            cv.wait_for(lock,100ms,[&]{return stop||revision!=generation;});
        }
    }
};
extern "C" hs_artwork_driver *hs_artwork_driver_create(void){
    try{return new hs_artwork_driver;}catch(...){return nullptr;}
}
extern "C" void hs_artwork_driver_destroy(hs_artwork_driver *d){
    if(!d)return;
    {std::lock_guard lock(d->mutex);d->stop=true;d->cv.notify_all();}
    if(d->worker.joinable())d->worker.join();
    delete d;
}
extern "C" void hs_artwork_driver_configure(hs_artwork_driver *d,const char *uuid){
    if(!d)return;
    try{
        std::string id=uuid&&strnlen(uuid,37)==36?uuid:"";
        std::lock_guard lock(d->mutex);
        if(id==d->uuid)return;
        d->uuid=std::move(id);d->palette={};++d->generation;
        if(!d->uuid.empty()&&!d->worker.joinable()){
            try{d->worker=std::thread([d]{d->run();});}
            catch(...){d->uuid.clear();}
        }
        d->cv.notify_all();
    }catch(...){}
}
extern "C" bool hs_artwork_driver_snapshot(hs_artwork_driver *d,synapse_artwork_palette_v1 *out){
    if(!out)return false;
    *out={};if(!d)return false;
    std::unique_lock lock(d->mutex,std::try_to_lock);
    if(!lock||!synapse_artwork_palette_valid(&d->palette,os_gettime_ns()))return false;
    *out=d->palette;return true;
}
