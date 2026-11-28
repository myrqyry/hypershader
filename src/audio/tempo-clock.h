#ifndef HS_TEMPO_CLOCK_H
#define HS_TEMPO_CLOCK_H
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#define HS_TEMPO_FRESH_NS UINT64_C(250000000)
struct hs_tempo_taps {uint64_t last,interval[5];unsigned count,next;};
struct hs_tempo_clock {
    bool initialized,locked;
    unsigned rate;
    int nudge;
    double bpm,anchor_cycles;
    uint64_t anchor_ns,changed_ns;
    struct hs_tempo_taps taps;
};
struct hs_tempo_sample {bool valid,grid;double bpm,phase,bar,confidence;uint64_t beat;};
static inline double hs_tempo_wrap(double n,double period){
    double r=fmod(n,period);return r<0?r+period:r;
}
static inline double hs_tempo_position(const struct hs_tempo_clock*c,uint64_t now){
    if(now<c->anchor_ns)return c->anchor_cycles;
    return hs_tempo_wrap(c->anchor_cycles+(double)(now-c->anchor_ns)*c->bpm/60000000000.,8.);
}
static inline void hs_tempo_anchor(struct hs_tempo_clock*c,uint64_t now,double cycles){
    c->anchor_cycles=hs_tempo_wrap(cycles,8.);c->anchor_ns=c->changed_ns=now;
}
static inline void hs_tempo_configure(struct hs_tempo_clock*c,int mode,double bpm,int rate,int nudge,uint64_t now){
    bool locked=mode==1;
    if(!isfinite(bpm)||bpm<30||bpm>240)bpm=120;
    if(rate<0||rate>2)rate=1;
    if(nudge<-16||nudge>16)nudge=0;
    if(c->initialized&&c->locked==locked&&c->bpm==bpm&&c->rate==(unsigned)rate&&c->nudge==nudge)return;
    // Keep base-grid position across BPM edits; rate and phase deliberately
    // change the subdivision/offset of that grid.
    double pos=c->initialized&&c->locked&&locked?hs_tempo_position(c,now):0.;
    c->initialized=true;c->locked=locked;c->bpm=bpm;c->rate=(unsigned)rate;c->nudge=nudge;
    hs_tempo_anchor(c,now,pos);
}
static inline bool hs_tempo_tap(struct hs_tempo_taps*t,uint64_t now,double*bpm){
    if(!now)return false;
    if(!t->last||now<t->last||now-t->last>UINT64_C(2000000000)){
        t->last=now;t->count=t->next=0;return false;
    }
    const uint64_t dt=now-t->last;
    if(dt<UINT64_C(250000000))return false; // reject key bounce/double clicks
    t->last=now;t->interval[t->next]=dt;t->next=(t->next+1)%5;
    if(t->count<5)t->count++;
    uint64_t sorted[5];
    for(unsigned i=0;i<t->count;i++){
        uint64_t x=t->interval[i];unsigned j=i;
        while(j&&sorted[j-1]>x){sorted[j]=sorted[j-1];--j;}
        sorted[j]=x;
    }
    const double median=t->count%2?(double)sorted[t->count/2]:
        ((double)sorted[t->count/2-1]+(double)sorted[t->count/2])*.5;
    *bpm=60000000000./median;return true;
}
static inline struct hs_tempo_sample hs_tempo_sample(const struct hs_tempo_clock*c,uint64_t now,
        double auto_bpm,double confidence,double phase8,uint64_t stamp){
    struct hs_tempo_sample s={0};
    s.grid=c->locked||c->rate!=1||c->nudge!=0;
    double pos;
    if(c->locked){
        if(now<c->anchor_ns)return s;
        s.bpm=c->bpm;s.confidence=1.;pos=hs_tempo_position(c,now);
    }else{
        if(!stamp||now<stamp||now-stamp>HS_TEMPO_FRESH_NS||!isfinite(auto_bpm)||auto_bpm<30||auto_bpm>240||
           !isfinite(confidence)||confidence<=0||!isfinite(phase8)||phase8<0||phase8>=8)return s;
        s.bpm=auto_bpm;s.confidence=fmin(1.,confidence);
        pos=hs_tempo_wrap(phase8+(double)(now-stamp)*auto_bpm/60000000000.,8.);
    }
    const double rate=c->rate==0?.5:c->rate==2?2.:1.;
    s.bpm*=rate;
    const double beats=hs_tempo_wrap(pos*rate+(double)c->nudge/16.,4.);
    s.phase=hs_tempo_wrap(beats,1.);s.bar=beats/4.;s.valid=true;
    if(s.grid&&s.confidence>=.66){
        const uint64_t back=(uint64_t)llround(s.phase*60000000000./s.bpm);
        if(back<=now&&now-back>=c->changed_ns)s.beat=now-back;
    }
    return s;
}
#endif
