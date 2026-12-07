#include "transport_driver.h"
#include "music-intent-v1.h"
#include <algorithm>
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
    bool enabled=false,follow=false,stop=false,valid=false;
    uint64_t revision=0;
    mqr_musical_transport_v1 snapshot{};
    synapse_music_intent_v1 intent{};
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
            synapse_music_intent_v1 cues{};
            auto *module=fixture?nullptr:obs_get_module("timeline");
            auto cueReader=module?reinterpret_cast<synapse_music_intent_reader_v1>(
                os_dlsym(obs_get_module_lib(module),"timeline_music_intent_v1")):nullptr;
            const bool cueReceived=cueReader&&cueReader(&cues,sizeof(cues));
            const bool cueOk=cueReceived&&synapse_music_intent_valid(&cues,os_gettime_ns());
            lock.lock();
            // Keep the last valid snapshot through an isolated contended read.
            // Its original timestamp, not polling time, controls expiry.
            if(!stop&&enabled&&revision==generation){
                if(!reader||received){snapshot=next;valid=ok;}
                if(!cueReader||cueReceived)intent=cueOk?cues:synapse_music_intent_v1{};
            }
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
extern "C" void hs_transport_driver_configure_modes(hs_transport_driver *d,bool follow,bool routes){
    const bool enabled=follow||routes;
    if(!d)return;
    std::lock_guard<std::mutex> lock(d->mutex);
    if(d->enabled==enabled&&d->follow==follow)return;
    d->follow=follow;d->enabled=enabled;d->valid=false;d->intent={};++d->revision;
    if(enabled&&!d->thread.joinable()){
        try{d->thread=std::thread([d]{d->run();});}
        catch(...){d->enabled=false;}
    }
    d->cv.notify_all();
}
extern "C" void hs_transport_driver_configure(hs_transport_driver *d,bool enabled){
    hs_transport_driver_configure_modes(d,enabled,false);
}
extern "C" bool hs_transport_driver_sample(hs_transport_driver *d,float music[HS_MUSIC_FIELDS],float *beat_pulse,float levels[SYNAPSE_MUSIC_INTENT_FIELDS],bool *present){
    if(present)*present=false;
    if(levels)std::fill_n(levels,SYNAPSE_MUSIC_INTENT_FIELDS,0.f);
    if(!d||!music)return false;
    mqr_musical_transport_v1 s{};synapse_music_intent_v1 cues{};bool follow=false;
    {std::unique_lock<std::mutex> lock(d->mutex,std::try_to_lock);
     if(!lock||!d->enabled||!d->valid)return false;s=d->snapshot;cues=d->intent;follow=d->follow;}
    double beat=0,bar=0;
    const auto now=os_gettime_ns();
    if(!mqr_transport_phases(&s,now,&beat,&bar))return false;
    const bool available=synapse_music_intent_valid(&cues,now)&&cues.timestamp_ns==s.timestamp_ns;
    if(available&&levels)std::copy_n(cues.levels,SYNAPSE_MUSIC_INTENT_FIELDS,levels);
    if(present)*present=available;
    if(!follow)return false;
    music[HS_MUSIC_BPM]=float(s.bpm);
    music[HS_MUSIC_BEAT_PHASE]=float(beat);
    music[HS_MUSIC_BAR_PHASE]=float(bar);
    music[HS_MUSIC_CONFIDENCE]=1.f;
    // Authored cues override the onset lane only when current. No cue
    // track or an expired snapshot leaves the original local audio intact.
    if(beat_pulse&&available)
        *beat_pulse=std::max(cues.levels[SYNAPSE_BEAT_PULSE],cues.levels[SYNAPSE_ACCENT_HIT]);
    return true;
}

extern "C" bool hs_transport_driver_apply_with_intent(hs_transport_driver *d,float music[HS_MUSIC_FIELDS],float *beat_pulse){
    return hs_transport_driver_sample(d,music,beat_pulse,nullptr,nullptr);
}
extern "C" bool hs_transport_driver_apply(hs_transport_driver *d,float music[HS_MUSIC_FIELDS]){
    return hs_transport_driver_apply_with_intent(d,music,nullptr);
}
