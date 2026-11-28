#include "audio/scope-trigger.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
static void wave(float *samples,size_t n,unsigned phase){
 for(size_t i=0;i<n;i++)samples[i]=.7f*sinf((float)(i+phase)*6.28318530718f/101.);
}
int main(void){
 enum{N=4096};float samples[N],wrapped[N];uint8_t row[512],first[512],freeRow[512];
 struct hs_scope_config c=hs_scope_decode(hs_scope_encode(1,0,1024,0,2));
 assert(c.mode==1&&c.length==1024&&c.level==0&&c.hysteresis==2);
 struct hs_scope_view v={samples,N,N,0};
 for(unsigned p=0;p<101;p+=7){
  wave(samples,N,p);
  assert(hs_scope_render(v,c,row)==HS_SCOPE_LOCKED);
  assert(abs((int)row[256]-128)<=1&&row[260]>row[252]);
  if(!p)memcpy(first,row,512);
  else for(unsigned i=0;i<512;i++)assert(abs((int)first[i]-row[i])<=2);
 }
 // Ring-wrapped chronological view must produce exactly the same output.
 for(size_t i=0;i<N;i++)wrapped[(i+997)%N]=samples[i];
 struct hs_scope_view w={wrapped,N,N,997};
 hs_scope_render(v,c,first);assert(hs_scope_render(w,c,row)==HS_SCOPE_LOCKED&&!memcmp(row,first,512));
 c.mode=2;c.level=25;
 assert(hs_scope_render(v,c,row)==HS_SCOPE_LOCKED&&abs((int)row[256]-159)<=1&&row[260]<row[252]);
 // Tiny chatter cannot arm hysteresis; auto uses latest window, normal neutral.
 for(size_t i=0;i<N;i++)samples[i]=i%2?.001f:-.001f;
 c.mode=1;c.level=0;
 assert(hs_scope_render(v,c,row)==HS_SCOPE_FALLBACK);
 c.fallback=1;assert(hs_scope_render(v,c,row)==HS_SCOPE_WAITING);
 for(unsigned i=0;i<512;i++)assert(row[i]==128);
 // Nonfinite cannot serve as trigger, even when surrounded by a crossing.
 for(size_t i=0;i<N;i++)samples[i]=i%3==0?-.7f:i%3==1?NAN:.7f;
 assert(hs_scope_render(v,c,row)==HS_SCOPE_WAITING);
 // An eligible trigger needs pre/post history; use partial free window if needed.
 v.count=32;c.fallback=0;
 assert(hs_scope_render(v,c,row)==HS_SCOPE_FALLBACK);
 v.count=0;assert(hs_scope_render(v,c,row)==HS_SCOPE_WAITING);
 for(unsigned i=0;i<512;i++)assert(row[i]==128);
 wave(samples,N,17);
 hs_scope_free(samples,1024,freeRow);
 for(unsigned i=0;i<512;i++)assert(freeRow[i]==(uint8_t)lroundf((samples[i*2]+1.f)*127.5f));
 c=hs_scope_decode(hs_scope_encode(99,99,999,-999,999));
 assert(c.mode==0&&c.length==1024&&c.level==0&&c.hysteresis==2&&c.fallback==0);
 puts("SCOPE_TRIGGER_PASS=1");
}
