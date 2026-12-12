#include "formula_cache.h"
#include "framework/dsp/formula_curve.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <cstdint>
extern "C" bool hs_formula_compile(const char *text,float *points){
    if(!text||!points)return false;
    try{
        const auto c=hyperdsp::compile_formula_curve(text);
        if(!c.valid)return false;
        static_assert(hyperdsp::FormulaCurve::size==HS_FORMULA_POINTS);
        memcpy(points,c.points.data(),sizeof(float)*HS_FORMULA_POINTS);
        return true;
    }catch(...){return false;}
}
struct hs_formula_cache {
    std::mutex mutex;
    std::condition_variable cv;
    std::thread worker;
    bool stop=false;
    uint64_t revision=0;
    hs_formula_bank pending{},ready{};
    void run(){
        std::unique_lock<std::mutex> lock(mutex);
        uint64_t done=0;
        while(!stop){
            cv.wait(lock,[&]{return stop||revision!=done;});
            if(stop)break;
            const auto generation=revision;
            auto next=pending;
            lock.unlock();
            for(size_t i=0;i<next.count;++i)
                next.entries[i].valid=hs_formula_compile(next.entries[i].expression,next.entries[i].points);
            lock.lock();
            if(revision==generation&&!stop)ready=next;
            done=generation;
        }
    }
};
extern "C" hs_formula_cache *hs_formula_cache_create(void){
    try{return new hs_formula_cache;}catch(...){return nullptr;}
}
extern "C" void hs_formula_cache_destroy(hs_formula_cache *c){
    if(!c)return;
    {std::lock_guard<std::mutex> lock(c->mutex);c->stop=true;c->cv.notify_all();}
    if(c->worker.joinable())c->worker.join();
    delete c;
}
extern "C" void hs_formula_cache_configure(hs_formula_cache *c,const hs_formula_bank *request){
    if(!c||!request)return;
    std::lock_guard<std::mutex> lock(c->mutex);
    bool same=c->pending.count==request->count;
    for(size_t i=0;same&&i<request->count;++i)
        same=!strcmp(c->pending.entries[i].expression,request->entries[i].expression);
    if(same&&(request->count==0||c->worker.joinable()))return;
    c->pending=*request;
    ++c->revision;
    if(!request->count)c->ready={};
    if(request->count&&!c->worker.joinable()){
        try{c->worker=std::thread([c]{c->run();});}catch(...){c->ready={};}
    }
    c->cv.notify_one();
}
extern "C" void hs_formula_cache_snapshot(hs_formula_cache *c,hs_formula_bank *bank){
    bank->count=0;
    if(!c)return;
    std::unique_lock<std::mutex> lock(c->mutex,std::try_to_lock);
    if(lock.owns_lock())*bank=c->ready;
}
