#ifndef HS_SCOPE_TRIGGER_H
#define HS_SCOPE_TRIGGER_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define HS_SCOPE_WIDTH 512
#define HS_SCOPE_FRESH_NS UINT64_C(250000000)
#define HS_SCOPE_STATE_SHIFT 20
#define HS_SCOPE_STATE_MASK (UINT64_C(3)<<HS_SCOPE_STATE_SHIFT)
enum hs_scope_state {HS_SCOPE_FREE,HS_SCOPE_WAITING,HS_SCOPE_FALLBACK,HS_SCOPE_LOCKED};
struct hs_scope_config {unsigned mode,fallback,length;int level,hysteresis;};
/* Consumer-owned chronological ring view; start is the oldest sample.
 * The same routine handles contiguous test-tone buffers. */
struct hs_scope_view {const float *data;size_t capacity,count,start;};
static inline uint32_t hs_scope_encode(long long mode,long long fallback,long long length,long long level,long long hyst)
{
    unsigned size=2;
    switch(length){case 256:size=0;break;case 512:size=1;break;case 1024:size=2;break;case 2048:size=3;break;case 4096:size=4;break;}
    if(mode<0||mode>2)mode=0;
    if(fallback<0||fallback>1)fallback=0;
    if(level<-95||level>95)level=0;
    if(hyst<1||hyst>20)hyst=2;
    return (uint32_t)mode|((uint32_t)fallback<<2)|(size<<3)|((uint32_t)(level+95)<<6)|((uint32_t)hyst<<14);
}
static inline struct hs_scope_config hs_scope_decode(uint32_t packed)
{
    const unsigned size=(packed>>3)&7;
    struct hs_scope_config c={packed&3,(packed>>2)&1,256u<<(size<=4?size:2),(int)((packed>>6)&255)-95,(int)((packed>>14)&31)};
    if(c.mode>2)c.mode=0;
    if(c.level<-95||c.level>95)c.level=0;
    if(c.hysteresis<1||c.hysteresis>20)c.hysteresis=2;
    return c;
}
static inline uint8_t hs_scope_pcm(float x)
{
    if(!isfinite(x))x=0;
    return (uint8_t)lroundf((fmaxf(-1.f,fminf(1.f,x))+1.f)*127.5f);
}
static inline void hs_scope_free(const float *pcm,size_t n,uint8_t *out)
{
    if(!pcm||!n){memset(out,128,HS_SCOPE_WIDTH);return;}
    for(unsigned x=0;x<HS_SCOPE_WIDTH;x++)out[x]=hs_scope_pcm(pcm[(size_t)x*n/HS_SCOPE_WIDTH]);
}
static inline float hs_scope_at(struct hs_scope_view v,size_t i)
{
    size_t p=v.start+i;if(p>=v.capacity)p-=v.capacity;
    return v.data[p];
}
static inline enum hs_scope_state hs_scope_render(struct hs_scope_view v,struct hs_scope_config c,uint8_t *out)
{
    if(!v.data||!v.capacity||!v.count||v.count>v.capacity||v.start>=v.capacity||!c.length||c.length>4096){
        memset(out,128,HS_SCOPE_WIDTH);return HS_SCOPE_WAITING;
    }
    // Trigger search and interpolation are entirely on the audio worker.
    // Keep the crossing at texel 256 (the center of the displayed window).
    // Only choose a crossing with enough real pre/post samples.
    const size_t half=c.length/2;
    double crossing=-1.;
    if(c.mode&&v.count>=c.length+1){
        const float polarity=c.mode==1?1.f:-1.f;
        const float level=polarity*(float)c.level*.01f;
        const float lower=level-(float)c.hysteresis*.01f;
        const size_t end=v.count-half;
        // Bounded lookback of at most 8192 possible crossing samples.
        const size_t begin=end>8192?end-8192:0;
        float prev=hs_scope_at(v,begin)*polarity;
        bool armed=isfinite(prev)&&prev<=lower;
        for(size_t i=begin+1;i<=end;i++){
            float next=hs_scope_at(v,i)*polarity;
            if(!isfinite(next)||!isfinite(prev)){
                armed=isfinite(next)&&next<=lower;
            }else{
                if(next<=lower)armed=true;
                if(armed&&prev<level&&next>=level){
                    const double point=(double)(i-1)+(level-prev)/(next-prev);
                    if(point>=half&&point+half<=v.count-1)crossing=point;
                    armed=false;
                }
            }
            prev=next;
        }
    }
    if(crossing>=0.){
        const double start=crossing-half;
        for(unsigned x=0;x<HS_SCOPE_WIDTH;x++){
            const double p=start+(double)x*c.length/HS_SCOPE_WIDTH;
            const size_t i=(size_t)p;
            float a=hs_scope_at(v,i),b=hs_scope_at(v,i+1);
            if(!isfinite(a))a=0;
            if(!isfinite(b))b=0;
            out[x]=hs_scope_pcm((float)(a+(b-a)*(p-i)));
        }
        return HS_SCOPE_LOCKED;
    }
    if(c.mode&&c.fallback){memset(out,128,HS_SCOPE_WIDTH);return HS_SCOPE_WAITING;}
    const size_t n=v.count<c.length?v.count:c.length,start=v.count-n;
    for(unsigned x=0;x<HS_SCOPE_WIDTH;x++)out[x]=hs_scope_pcm(hs_scope_at(v,start+(size_t)x*n/HS_SCOPE_WIDTH));
    return c.mode?HS_SCOPE_FALLBACK:HS_SCOPE_FREE;
}
#endif
