#ifndef HS_STEREO_ANALYSIS_H
#define HS_STEREO_ANALYSIS_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdatomic.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define HS_STEREO_WINDOW 1024
#define HS_STEREO_POINTS 512
#define HS_STEREO_PLOT 128
#define HS_STEREO_FRESH_NS UINT64_C(250000000)
enum {HS_ST_LEFT,HS_ST_RIGHT,HS_ST_CORR,HS_ST_WIDTH,HS_ST_BALANCE,HS_ST_VALID,HS_ST_FIELDS};
struct hs_stereo_pair {float l,r;uint64_t epoch;};
struct hs_stereo_ring {struct hs_stereo_pair *data;size_t capacity;atomic_size_t write,read;};
struct hs_stereo_window {struct hs_stereo_pair samples[HS_STEREO_WINDOW];size_t count,pos;uint64_t epoch;};
struct hs_stereo_result {float values[HS_ST_FIELDS];uint8_t pcm[HS_STEREO_POINTS*2],plot[HS_STEREO_PLOT*HS_STEREO_PLOT];uint64_t epoch,stamp;};
/* SPSC: publish each complete paired block once. Drop excess instead of
 * overwriting unread memory. Generation per frame rejects old routes and
 * disable/re-enable races without resetting producer-owned counters. */
static inline size_t hs_stereo_write(struct hs_stereo_ring*r,const float*l,const float*right,size_t n,bool muted,uint64_t epoch){
 if(!r->data||!r->capacity||!(epoch&1))return 0;
 size_t w=atomic_load_explicit(&r->write,memory_order_relaxed),rd=atomic_load_explicit(&r->read,memory_order_acquire);
 size_t room=r->capacity-(w-rd);if(n>room)n=room;
 for(size_t i=0;i<n;i++){
  float a=muted||!l?0:l[i],b=muted?0:right?right[i]:a;
  r->data[(w+i)&(r->capacity-1)]=(struct hs_stereo_pair){a,b,epoch};
 }
 atomic_store_explicit(&r->write,w+n,memory_order_release);return n;
}
static inline size_t hs_stereo_drain(struct hs_stereo_ring*r,struct hs_stereo_window*w,uint64_t epoch){
 if(w->epoch!=epoch){w->count=w->pos=0;w->epoch=epoch;}
 if(!r->data||!r->capacity)return 0;
 size_t rd=atomic_load_explicit(&r->read,memory_order_relaxed),end=atomic_load_explicit(&r->write,memory_order_acquire),accepted=0;
 for(;rd!=end;rd++){
  const struct hs_stereo_pair p=r->data[rd&(r->capacity-1)];
  if(!(epoch&1)||p.epoch!=epoch)continue;
  w->samples[w->pos]=p;w->pos=(w->pos+1)%HS_STEREO_WINDOW;if(w->count<HS_STEREO_WINDOW)w->count++;
  accepted++;
 }
 atomic_store_explicit(&r->read,rd,memory_order_release);return accepted;
}
static inline float hs_stereo_sample(float v){return isfinite(v)?fmaxf(-1.f,fminf(1.f,v)):0.f;}
static inline uint8_t hs_stereo_encode(float v){return (uint8_t)lroundf((hs_stereo_sample(v)+1.f)*127.5f);}
static inline void hs_stereo_line(uint8_t*p,int x,int y,int x1,int y1){
 int dx=abs(x1-x),sx=x<x1?1:-1,dy=-abs(y1-y),sy=y<y1?1:-1,e=dx+dy;
 for(;;){
  p[y*HS_STEREO_PLOT+x]=255;
  if(x==x1&&y==y1)break;
  int twice=2*e;if(twice>=dy){e+=dy;x+=sx;}if(twice<=dx){e+=dx;y+=sy;}
 }
}
static inline void hs_stereo_analyze(const struct hs_stereo_window*w,struct hs_stereo_result*out){
 memset(out,0,sizeof(*out));memset(out->pcm,128,sizeof(out->pcm));
 if(!w->count)return;
 const size_t start=(w->pos+HS_STEREO_WINDOW-w->count)%HS_STEREO_WINDOW;
 double ll=0,rr=0,lr=0;
 for(size_t i=0;i<w->count;i++){
  const struct hs_stereo_pair p=w->samples[(start+i)%HS_STEREO_WINDOW];
  const double a=hs_stereo_sample(p.l),b=hs_stereo_sample(p.r);
  ll+=a*a;rr+=b*b;lr+=a*b;
 }
 const double l=sqrt(ll/w->count),r=sqrt(rr/w->count),power=ll+rr;
 out->values[HS_ST_LEFT]=(float)l;out->values[HS_ST_RIGHT]=(float)r;
 out->values[HS_ST_CORR]=ll>1e-12&&rr>1e-12?(float)fmax(-1.,fmin(1.,lr/sqrt(ll*rr))):0;
 out->values[HS_ST_WIDTH]=power>1e-12?(float)sqrt(fmax(0.,fmin(1.,(power-2*lr)/(2*power)))):0;
 out->values[HS_ST_BALANCE]=l+r>1e-8?(float)((r-l)/(r+l)):0;
 out->values[HS_ST_VALID]=1;
 int oldx=0,oldy=0;
 for(unsigned i=0;i<HS_STEREO_POINTS;i++){
  const struct hs_stereo_pair p=w->samples[(start+(size_t)i*w->count/HS_STEREO_POINTS)%HS_STEREO_WINDOW];
  const float a=hs_stereo_sample(p.l),b=hs_stereo_sample(p.r);
  out->pcm[2*i]=hs_stereo_encode(a);out->pcm[2*i+1]=hs_stereo_encode(b);
  const int x=(int)lroundf((.5f+.25f*(a-b))*(HS_STEREO_PLOT-1));
  const int y=(int)lroundf((.5f-.25f*(a+b))*(HS_STEREO_PLOT-1));
  if(i)hs_stereo_line(out->plot,oldx,oldy,x,y);else out->plot[y*HS_STEREO_PLOT+x]=255;
  oldx=x;oldy=y;
 }
}
#endif
