#include "transport_driver.h"
#include <obs.h>
#include <util/platform.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

using namespace std::chrono_literals;

static mqr_musical_transport_v1_fn resolveTransport()
{
    auto *module=obs_get_module("timeline");
    return module?reinterpret_cast<mqr_musical_transport_v1_fn>(
        os_dlsym(obs_get_module_lib(module),"timeline_musical_transport_v1")):nullptr;
}

struct hs_transport_driver {
    std::mutex mutex;
    std::condition_variable cv;
    std::thread thread;
    bool enabled=false,stop=false,valid=false;
    uint64_t revision=0;
    mqr_musical_transport_v1 snapshot{};
    mqr_musical_transport_v1_fn fixture=nullptr;
    void run(){
        std::unique_lock<std::mutex> lock(mutex);
        while(!stop){
            cv.wait(lock,[&]{return stop||enabled;});
            if(stop)break;
            const auto generation=revision;
            lock.unlock();
            mqr_musical_transport_v1 next{};
            double beat=0,bar=0;
            auto reader=fixture?fixture:resolveTransport();
            const bool received=reader&&reader(&next,sizeof(next));
            const bool ok=received&&mqr_transport_phases(&next,os_gettime_ns(),&beat,&bar);
            lock.lock();
            // Keep the last valid snapshot through an isolated contended read.
            // Its original timestamp, not polling time, controls expiry.
            if(!stop&&enabled&&revision==generation&&(!reader||received)){snapshot=next;valid=ok;}
            cv.wait_for(lock,20ms,[&]{return stop||revision!=generation;});
        }
    }
};
extern "C" hs_transport_driver *hs_transport_driver_create(void){
    try{return new hs_transport_driver;}catch(...){return nullptr;}
}
#ifdef HS_TRANSPORT_DRIVER_TEST
extern "C" hs_transport_driver *hs_transport_driver_create_for_test(mqr_musical_transport_v1_fn reader){
    auto *d=hs_transport_driver_create();if(d)d->fixture=reader;return d;
}
#endif
extern "C" void hs_transport_driver_destroy(hs_transport_driver *d){
    if(!d)return;
    {std::lock_guard<std::mutex> lock(d->mutex);d->stop=true;d->cv.notify_all();}
    if(d->thread.joinable())d->thread.join();
    delete d;
}
extern "C" void hs_transport_driver_configure(hs_transport_driver *d,bool enabled){
    if(!d)return;
    std::lock_guard<std::mutex> lock(d->mutex);
    if(d->enabled==enabled)return;
    d->enabled=enabled;d->valid=false;++d->revision;
    if(enabled&&!d->thread.joinable()){
        try{d->thread=std::thread([d]{d->run();});}
        catch(...){d->enabled=false;}
    }
    d->cv.notify_all();
}
extern "C" bool hs_transport_driver_apply(hs_transport_driver *d,float music[HS_MUSIC_FIELDS]){
    if(!d||!music)return false;
    mqr_musical_transport_v1 s{};
    {std::unique_lock<std::mutex> lock(d->mutex,std::try_to_lock);
     if(!lock||!d->enabled||!d->valid)return false;s=d->snapshot;}
    double beat=0,bar=0;
    if(!mqr_transport_phases(&s,os_gettime_ns(),&beat,&bar))return false;
    music[HS_MUSIC_BPM]=float(s.bpm);
    music[HS_MUSIC_BEAT_PHASE]=float(beat);
    music[HS_MUSIC_BAR_PHASE]=float(bar);
    music[HS_MUSIC_CONFIDENCE]=1.f;
    return true;
}
