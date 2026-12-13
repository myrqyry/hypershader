#include "restoration-pressure.h"
#include "restoration-pressure.hpp"
#include "render_pressure_v1.hpp"
#include <util/platform.h>
#include <atomic>
#include <cstring>
#include <obs.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

struct hs_restoration_pressure {
    std::mutex mutex;
    std::condition_variable cv;
    std::thread worker;
    bool stop=false;
    // Only native rendering requests samples. A hidden, replaced, or
    // disabled effect stops issuing heartbeats, regardless of settings.
    std::atomic<uint64_t> demand{0},receipt{0};
    std::mutex bindingMutex;
    obs_weak_source_t *parent=nullptr;
    uint64_t seekReceipt=0,bindingGeneration=0;
    void pollSeek(uint64_t now){
        obs_weak_source_t *binding=nullptr;
        uint64_t generation=0;
        {
            std::lock_guard<std::mutex> lock(bindingMutex);
            binding=parent;generation=bindingGeneration;
            if(binding)obs_weak_source_addref(binding);
        }
        bool available=false,active=false;
        if(binding){
            if(auto *source=obs_weak_source_get_source(binding)){
                if(!obs_source_removed(source)){
                    calldata_t call;calldata_init(&call);
                    available=proc_handler_call(obs_source_get_proc_handler(source),
                        "streaming_media_seek_activity_v1",&call);
                    active=available&&calldata_bool(&call,"active");
                    calldata_free(&call);
                }
                obs_source_release(source);
            }
            {
                std::lock_guard<std::mutex> lock(bindingMutex);
                if(parent==binding&&generation==bindingGeneration)seekReceipt=available?(now<<1)|uint64_t(active):0;
            }
            obs_weak_source_release(binding);
        }
    }
    void clearSeek(){
        std::lock_guard<std::mutex> lock(bindingMutex);
        seekReceipt=0;
        if(parent){obs_weak_source_release(parent);parent=nullptr;++bindingGeneration;}
    }

    void run(){
        hs::RestorationPressure governor;
        std::unique_lock<std::mutex> lock(mutex);
        while(!stop){
            lock.unlock();
            const uint64_t now=os_gettime_ns()/1000000ULL;
            if(hs::pressureFresh(demand.load(std::memory_order_acquire),now)){
                pollSeek(now);
                const auto timing=synapse::read_render_pressure();
                const bool cap=governor.observe(timing?std::optional<double>(timing->budget_percent()):std::nullopt,now);
                const auto previous=receipt.exchange(timing?(now<<1)|uint64_t(cap):0,std::memory_order_acq_rel);
                if(bool(previous&1)!=cap)blog(LOG_INFO,"[hypershader] Adaptive Restoration pressure cap %s",cap?"active":"released");
            }else{
                governor.reset();receipt.store(0,std::memory_order_release);clearSeek();
            }
            lock.lock();
            cv.wait_for(lock,std::chrono::milliseconds(250),[&]{return stop;});
        }
    }
};
extern "C" hs_restoration_pressure *hs_restoration_pressure_create(void){
    try{return new hs_restoration_pressure;}catch(...){return nullptr;}
}
// Called by the existing shader loader worker, never from a draw.
extern "C" void hs_restoration_pressure_start(hs_restoration_pressure *d){
    if(!d)return;
    std::lock_guard<std::mutex> lock(d->mutex);
    if(!d->worker.joinable()){
        try{d->worker=std::thread([d]{d->run();});}
        catch(...){}
    }
}
extern "C" bool hs_restoration_pressure_available(const hs_restoration_pressure *d){
    return d&&hs::pressureFresh(d->receipt.load(std::memory_order_acquire)>>1,os_gettime_ns()/1000000ULL);
}
extern "C" bool hs_restoration_pressure_limited(const hs_restoration_pressure *d){
    if(!d)return false;
    const auto receipt=d->receipt.load(std::memory_order_acquire);
    return (receipt&1)&&hs::pressureFresh(receipt>>1,os_gettime_ns()/1000000ULL);
}
extern "C" bool hs_restoration_pressure_render(hs_restoration_pressure *d){
    if(!d)return false;
    const uint64_t now=os_gettime_ns()/1000000ULL;
    d->demand.store(now,std::memory_order_release);
    const auto receipt=d->receipt.load(std::memory_order_acquire);
    return (receipt&1)&&hs::pressureFresh(receipt>>1,now);
}
extern "C" bool hs_restoration_seek_render(hs_restoration_pressure *d,obs_source_t *parent){
    if(!d)return false;
    const char *id=parent?obs_source_get_unversioned_id(parent):nullptr;
    if(!id||strcmp(id,"streaming_media_youtube"))parent=nullptr;
    std::unique_lock<std::mutex> lock(d->bindingMutex,std::try_to_lock);
    if(!lock.owns_lock())return false;
    if(d->parent&&(!parent||!obs_weak_source_references_source(d->parent,parent))){
        obs_weak_source_release(d->parent);d->parent=nullptr;d->seekReceipt=0;++d->bindingGeneration;
    }
    if(!d->parent&&parent){d->parent=obs_source_get_weak_source(parent);++d->bindingGeneration;}
    return parent&&(d->seekReceipt&1)&&hs::pressureFresh(d->seekReceipt>>1,os_gettime_ns()/1000000ULL);
}
extern "C" void hs_restoration_seek_status(hs_restoration_pressure *d,bool *available,bool *active){
    *available=*active=false;
    if(!d)return;
    std::lock_guard<std::mutex> lock(d->bindingMutex);
    const auto receipt=d->seekReceipt;
    *available=hs::pressureFresh(receipt>>1,os_gettime_ns()/1000000ULL);
    *active=*available&&(receipt&1);
}
extern "C" void hs_restoration_pressure_destroy(hs_restoration_pressure *d){
    if(!d)return;
    {std::lock_guard<std::mutex> lock(d->mutex);d->stop=true;d->cv.notify_all();}
    if(d->worker.joinable())d->worker.join();
    d->clearSeek();
    delete d;
}
