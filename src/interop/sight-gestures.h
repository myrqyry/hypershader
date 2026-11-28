#pragma once
#include "sight_snapshot_v1.h"
#include <stdbool.h>
#include <math.h>
#include <string.h>
#define HS_GESTURE_BITS 8u
#define HS_GESTURE_PULSE_NS UINT64_C(120000000)
struct hs_gestures {
    uint64_t sequence, entered[HS_GESTURE_BITS], released[HS_GESTURE_BITS];
    unsigned active, candidate, pending;
    bool valid;
};
static inline unsigned hs_gesture_code(const char *name)
{
    static const char *const names[]={"Closed_Fist","Open_Palm","Pointing_Up","Thumb_Down","Thumb_Up","Victory","ILoveYou"};
    for(unsigned i=0;name&&i<7;i++)if(!strncmp(name,names[i],32))return i+1;
    return 0;
}
static inline void hs_gestures_step(struct hs_gestures *g,const sight_snapshot_v1 *s,uint64_t now)
{
    if(!s||s->kind!=SIGHT_SNAPSHOT_HAND||!s->sequence||s->hands_count>2){
        memset(g,0,sizeof(*g));return;
    }
    if(g->valid&&s->sequence==g->sequence)return;
    if(g->valid&&s->sequence<g->sequence)memset(g,0,sizeof(*g));
    unsigned observed=0;
    if(s->point_count)for(unsigned h=0;h<s->hands_count;h++){
        unsigned code=hs_gesture_code(s->gesture[h]);
        if(code){
            unsigned bit=1u<<(code-1);
            float score=s->gesture_score[h];
            if(isfinite(score)&&score>=((g->active&bit)?.45f:.65f)&&score<=1.f)observed|=bit;
        }
        float pinch=s->pinch[h];
        if(isfinite(pinch)&&pinch>=((g->active&128u)?.55f:.75f)&&pinch<=1.f)observed|=128u;
    }
    g->sequence=s->sequence;
    if(!g->valid){
        /* Joining an already-held gesture is a baseline, not an event. */
        g->active=g->candidate=observed;g->valid=true;return;
    }
    unsigned changed=g->active^observed;
    unsigned confirmed=changed&g->pending&~(g->candidate^observed);
    for(unsigned i=0;i<HS_GESTURE_BITS;i++)if(confirmed&(1u<<i)){
        if(observed&(1u<<i)){g->entered[i]=now;g->released[i]=0;}
        else {g->released[i]=now;g->entered[i]=0;}
    }
    g->active^=confirmed;
    g->candidate=observed;g->pending=changed&~confirmed;
}
static inline unsigned hs_gestures_events(const struct hs_gestures *g,uint64_t now,bool entered)
{
    unsigned result=0;
    if(g->valid)for(unsigned i=0;i<HS_GESTURE_BITS;i++){
        uint64_t t=entered?g->entered[i]:g->released[i];
        if(t&&now>=t&&now-t<HS_GESTURE_PULSE_NS)result|=1u<<i;
    }
    return result;
}
