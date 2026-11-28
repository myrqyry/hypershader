#include "shader/morph-clock.h"
#include <assert.h>
#include <stdio.h>
#define S UINT64_C(1000000000)
int main(void){
 struct hs_morph_clock c={0};
 assert(hs_morph_arm(&c,S,2*S,false));
 hs_morph_tick(&c,S,0);assert(c.state==HS_MORPH_RUNNING&&c.progress==0);
 hs_morph_tick(&c,S+S/2,0);assert(c.progress==.15625);
 hs_morph_tick(&c,2*S,0);assert(c.progress==.5);
 hs_morph_tick(&c,3*S,0);assert(c.state==HS_MORPH_DONE&&c.progress==1);
 assert(hs_morph_arm(&c,4*S,S,true));
 hs_morph_tick(&c,4*S+S/10,4*S-1);assert(c.state==HS_MORPH_WAITING);
 hs_morph_tick(&c,4*S+S/5,4*S+S/10);assert(c.state==HS_MORPH_RUNNING&&c.progress==0);
 hs_morph_tick(&c,4*S+S/5+S/2,0);assert(c.progress==.5);
 assert(hs_morph_arm(&c,6*S,S,true));
 hs_morph_tick(&c,14*S,0);assert(c.state==HS_MORPH_CANCELLED);
 assert(hs_morph_arm(&c,15*S,S,true));
 hs_morph_tick(&c,16*S,15*S+S/2);assert(c.state==HS_MORPH_WAITING);
 hs_morph_tick(&c,16*S,17*S);assert(c.state==HS_MORPH_WAITING);
 assert(!hs_morph_arm(&c,S,0,false));
 assert(!hs_morph_arm(&c,S,61*S,false));
 puts("MORPH_CLOCK_PASS=1");
}
