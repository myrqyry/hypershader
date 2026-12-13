#include "restoration-pressure.h"
#include "restoration-pressure.hpp"
#include "render_pressure_v1.hpp"
#include <util/platform.h>
#include <atomic>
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
    void run(){
        hs::RestorationPressure governor;
        std::unique_lock<std::mutex> lock(mutex);
        while(!stop){
            lock.unlock();
            const uint64_t now=os_gettime_ns()/1000000ULL;
            if(hs::pressureFresh(demand.load(std::memory_order_acquire),now)){
                const auto timing=synapse::read_render_pressure();
                const bool cap=governor.observe(timing?std::optional<double>(timing->budget_percent()):std::nullopt,now);
                const auto previous=receipt.exchange(timing?(now<<1)|uint64_t(cap):0,std::memory_order_acq_rel);
                if(bool(previous&1)!=cap)blog(LOG_INFO,"[hypershader] Adaptive Restoration pressure cap %s",cap?"active":"released");
            }else{
                governor.reset();receipt.store(0,std::memory_order_release);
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
extern "C" void hs_restoration_pressure_destroy(hs_restoration_pressure *d){
    if(!d)return;
    {std::lock_guard<std::mutex> lock(d->mutex);d->stop=true;d->cv.notify_all();}
    if(d->worker.joinable())d->worker.join();
    delete d;
}
