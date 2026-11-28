#include "audio/tempo-clock.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
#define S UINT64_C(1000000000)
static bool near(double a,double b){return fabs(a-b)<.0001;}
int main(void){
 struct hs_tempo_clock c={0};
 struct hs_tempo_sample a;
 hs_tempo_configure(&c,1,120,1,0,S);
 a=hs_tempo_sample(&c,S+S/4,0,0,0,0);
 assert(a.valid&&a.grid&&near(a.bpm,120)&&near(a.phase,.5)&&near(a.bar,.125));
 hs_tempo_configure(&c,1,60,1,0,S+S/4);
 a=hs_tempo_sample(&c,S+S/4,0,0,0,0);
 assert(near(a.phase,.5)&&near(a.bpm,60));
 hs_tempo_configure(&c,1,60,2,0,S+S/4);
 a=hs_tempo_sample(&c,S+S/4,0,0,0,0);
 assert(near(a.phase,0)&&near(a.bar,.25)&&near(a.bpm,120));
 hs_tempo_configure(&c,1,60,2,1,S+S/4);
 a=hs_tempo_sample(&c,S+S/4,0,0,0,0);
 assert(near(a.phase,.0625)&&!a.beat);
 struct hs_tempo_taps t={0};double bpm=0;
 assert(!hs_tempo_tap(&t,S,&bpm));
 assert(!hs_tempo_tap(&t,S+S/10,&bpm));
 assert(hs_tempo_tap(&t,S+S/2,&bpm)&&near(bpm,120));
 assert(hs_tempo_tap(&t,2*S,&bpm)&&near(bpm,120));
 assert(hs_tempo_tap(&t,2*S+S*6/10,&bpm)&&near(bpm,120));
 assert(!hs_tempo_tap(&t,6*S,&bpm));
 assert(hs_tempo_tap(&t,6*S+S,&bpm)&&near(bpm,60));
 hs_tempo_configure(&c,0,120,0,0,8*S);
 a=hs_tempo_sample(&c,8*S,120,.9,7.5,8*S);
 assert(a.valid&&a.grid&&near(a.bpm,60)&&near(a.phase,.75)&&near(a.bar,.9375));
 a=hs_tempo_sample(&c,8*S+S/4,120,.9,7.5,8*S);
 assert(near(a.phase,0)&&near(a.bar,0)&&a.beat==8*S+S/4);
 assert(!hs_tempo_sample(&c,9*S,120,.9,7.5,8*S).valid);
 hs_tempo_configure(&c,0,120,1,0,10*S);
 a=hs_tempo_sample(&c,10*S,120,.9,1,10*S);
 assert(a.valid&&!a.grid);
 hs_tempo_configure(&c,1,120,1,0,11*S);
 hs_tempo_anchor(&c,11*S,0);
 a=hs_tempo_sample(&c,11*S+S/2,0,0,0,0);
 assert(a.beat==11*S+S/2&&near(a.phase,0));
 hs_tempo_configure(&c,99,NAN,99,99,12*S);
 assert(!c.locked&&c.rate==1&&c.nudge==0&&c.bpm==120);
 assert(!hs_tempo_sample(&c,12*S,INFINITY,.9,2,12*S).valid);
 assert(!hs_tempo_sample(&c,12*S,120,.9,8,12*S).valid);
 hs_tempo_configure(&c,0,120,2,-1,13*S);
 a=hs_tempo_sample(&c,13*S,120,.3,2,13*S);
 assert(a.valid&&a.grid&&a.beat==0&&near(a.phase,.9375));
 puts("TEMPO_CLOCK_PASS=1");
}
