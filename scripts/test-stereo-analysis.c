#include "audio/stereo-analysis.h"
#include <assert.h>
#include <stdio.h>
#include <pthread.h>
#include <sched.h>
static int close_to(float a,float b){return fabsf(a-b)<.005f;}
static struct hs_stereo_pair concurrent_data[64];
static struct hs_stereo_ring concurrent_ring={.data=concurrent_data,.capacity=64};
static void *producer(void*unused){
 (void)unused;
 for(unsigned i=0;i<100000;i++){
  float l=(float)i,r=-l;
  while(!hs_stereo_write(&concurrent_ring,&l,&r,1,false,1))sched_yield();
 }
 return NULL;
}
static void concurrent_test(void){
 pthread_t thread;assert(!pthread_create(&thread,NULL,producer,NULL));
 struct hs_stereo_window w={0};unsigned expected=0;
 while(expected<100000){
  size_t n=hs_stereo_drain(&concurrent_ring,&w,1);
  if(!n){sched_yield();continue;}
  size_t start=(w.pos+HS_STEREO_WINDOW-n)%HS_STEREO_WINDOW;
  for(size_t i=0;i<n;i++){
   struct hs_stereo_pair p=w.samples[(start+i)%HS_STEREO_WINDOW];
   assert(p.l==(float)expected&&p.r==-(float)expected&&p.epoch==1);expected++;
  }
 }
 assert(!pthread_join(thread,NULL));
}
int main(void){
 struct hs_stereo_pair q[8];struct hs_stereo_ring ring={.data=q,.capacity=8};
 float l[12],r[12];for(int i=0;i<12;i++){l[i]=i/12.f;r[i]=-l[i];}
 assert(hs_stereo_write(&ring,l,r,12,false,3)==8);
 struct hs_stereo_window w={0};
 assert(hs_stereo_drain(&ring,&w,3)==8&&w.count==8);
 for(int i=0;i<8;i++){assert(w.samples[i].l==l[i]);assert(w.samples[i].r==r[i]);}
 assert(hs_stereo_write(&ring,l,r,4,false,3)==4);
 assert(hs_stereo_drain(&ring,&w,5)==0&&w.count==0);
 assert(hs_stereo_write(&ring,l,NULL,4,false,5)==4);
 assert(hs_stereo_drain(&ring,&w,5)==4&&w.count==4&&w.samples[3].l==w.samples[3].r);
 assert(hs_stereo_write(&ring,l,r,4,true,5)==4);
 assert(hs_stereo_drain(&ring,&w,5)==4&&w.samples[7].l==0&&w.samples[7].r==0);
 struct hs_stereo_result out;
 for(int mode=0;mode<5;mode++){
  w.count=HS_STEREO_WINDOW;w.pos=0;
  for(unsigned i=0;i<w.count;i++){
   float a=.7f*sinf(i*6.28318530718f/64.f);
   float b=mode==0?a:mode==1?-a:mode==2?.7f*cosf(i*6.28318530718f/64.f):0;
   w.samples[i]=(struct hs_stereo_pair){mode==4?0:a,b,5};
  }
  hs_stereo_analyze(&w,&out);
  assert(close_to(out.values[HS_ST_CORR],mode==0?1:mode==1?-1:0));
  assert(close_to(out.values[HS_ST_WIDTH],mode==0||mode==4?0:mode==1?1:sqrtf(.5f)));
  assert(close_to(out.values[HS_ST_BALANCE],mode==3?-1:0));
  if(mode==0||mode==1){
   unsigned xmin=HS_STEREO_PLOT,xmax=0,ymin=HS_STEREO_PLOT,ymax=0;
   for(unsigned y=0;y<HS_STEREO_PLOT;y++)for(unsigned x=0;x<HS_STEREO_PLOT;x++)if(out.plot[y*HS_STEREO_PLOT+x]){
    if(x<xmin)xmin=x;
    if(x>xmax)xmax=x;
    if(y<ymin)ymin=y;
    if(y>ymax)ymax=y;
   }
   assert(mode==0?(xmax-xmin<=1&&ymax-ymin>60):(ymax-ymin<=1&&xmax-xmin>60));
  }
 }
 assert(out.values[HS_ST_VALID]==1&&out.pcm[0]==128&&out.pcm[1]==128);
 w.samples[0].l=NAN;w.samples[0].r=INFINITY;hs_stereo_analyze(&w,&out);
 for(unsigned i=0;i<HS_ST_FIELDS;i++)assert(isfinite(out.values[i]));
 concurrent_test();
 puts("STEREO_ANALYSIS_PASS=1 paired_concurrent_frames=100000");
}
