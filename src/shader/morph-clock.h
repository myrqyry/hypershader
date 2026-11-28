#ifndef HS_MORPH_CLOCK_H
#define HS_MORPH_CLOCK_H
#include <stdbool.h>
#include <stdint.h>
enum hs_morph_state {HS_MORPH_IDLE,HS_MORPH_WAITING,HS_MORPH_RUNNING,HS_MORPH_DONE,HS_MORPH_CANCELLED};
struct hs_morph_clock {
    enum hs_morph_state state;
    uint64_t armed,start,duration;
    double progress;
};
static inline bool hs_morph_arm(struct hs_morph_clock *c,uint64_t now,uint64_t duration,bool beat)
{
    if (!duration || duration>UINT64_C(60000000000)) return false;
    c->state=beat?HS_MORPH_WAITING:HS_MORPH_RUNNING;
    c->armed=c->start=now;
    c->duration=duration;
    c->progress=0;
    return true;
}
static inline void hs_morph_tick(struct hs_morph_clock *c,uint64_t now,uint64_t beat)
{
    if(c->state==HS_MORPH_WAITING){
        if(now<c->armed || now-c->armed>=UINT64_C(8000000000)){
            c->state=HS_MORPH_CANCELLED;return;
        }
        if(beat<=c->armed || beat>now || now-beat>UINT64_C(250000000))return;
        c->state=HS_MORPH_RUNNING;c->start=now;
    }
    if(c->state!=HS_MORPH_RUNNING)return;
    if(now<c->start){c->state=HS_MORPH_CANCELLED;return;}
    if(now-c->start>=c->duration){c->progress=1;c->state=HS_MORPH_DONE;return;}
    const double t=(double)(now-c->start)/(double)c->duration;
    c->progress=t*t*(3.-2.*t);
}
#endif
