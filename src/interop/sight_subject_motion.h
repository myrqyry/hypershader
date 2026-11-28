#pragma once
#include "sight_subject_stats.h"
#include <math.h>
#include <string.h>
struct hs_subject_motion {
    uint64_t sequence,stream,generation,capture_ns;
    uint32_t width,height,source_width,source_height;
    float x,y,linear_scale,vx,vy,scale;
    bool valid;
};
static inline void hs_subject_motion_reset(struct hs_subject_motion *m)
{
    memset(m,0,sizeof(*m));
}
static inline void hs_subject_motion_step(struct hs_subject_motion *m,
    const struct hs_sight_subject_stats *s,uint64_t seq,uint64_t stream,uint64_t generation,uint64_t capture_ns,
    uint32_t w,uint32_t h,uint32_t sw,uint32_t sh)
{
    if(!s||!s->present||!seq||!stream||!capture_ns||!w||!h||!sw||!sh||
       !isfinite(s->center[0])||!isfinite(s->center[1])||!isfinite(s->coverage)||
       s->center[0]<0||s->center[0]>1||s->center[1]<0||s->center[1]>1||s->coverage<=0||s->coverage>1){
        hs_subject_motion_reset(m);return;
    }
    const bool same=m->stream==stream&&m->generation==generation&&m->width==w&&m->height==h&&m->source_width==sw&&m->source_height==sh;
    if(same&&m->sequence==seq&&m->capture_ns==capture_ns)return;
    const float scale=sqrtf(s->coverage);
    const bool interval=same&&seq>m->sequence&&capture_ns>m->capture_ns&&
        capture_ns-m->capture_ns>=UINT64_C(10000000)&&capture_ns-m->capture_ns<=UINT64_C(750000000);
    float vx=0,vy=0,vs=0;
    if(interval){
        const float dt=(float)((double)(capture_ns-m->capture_ns)*1e-9);
        vx=(s->center[0]-m->x)/dt;vy=(s->center[1]-m->y)/dt;vs=(scale-m->linear_scale)/dt;
    }
    *m=(struct hs_subject_motion){.sequence=seq,.stream=stream,.generation=generation,.capture_ns=capture_ns,
        .width=w,.height=h,.source_width=sw,.source_height=sh,.x=s->center[0],.y=s->center[1],.linear_scale=scale,
        .vx=vx,.vy=vy,.scale=vs,.valid=interval};
}
