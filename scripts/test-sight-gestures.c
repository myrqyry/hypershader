#include "interop/sight-gestures.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sight_snapshot_v1 snap;
static void step(struct hs_gestures *g,uint64_t seq,uint64_t ms,const char *name,float score,float pinch){
 snap.sequence=seq;
 memset(snap.gesture,0,sizeof(snap.gesture));
 snprintf(snap.gesture[0],sizeof(snap.gesture[0]),"%s",name);
 snap.gesture_score[0]=score;snap.pinch[0]=pinch;
 hs_gestures_step(g,&snap,ms*1000000);
}
int main(void){
 struct hs_gestures g={0};snap.kind=SIGHT_SNAPSHOT_HAND;snap.hands_count=1;snap.point_count=21;
 step(&g,1,10,"None",0,0);assert(g.valid&&!g.active);
 step(&g,2,20,"Thumb_Up",.8f,0);assert(!g.active);
 step(&g,2,30,"Thumb_Up",.8f,0);assert(!g.active);
 step(&g,3,40,"Thumb_Up",.8f,0);assert(g.active==16&&hs_gestures_events(&g,40*1000000,true)==16);
 step(&g,3,180,"Thumb_Up",.8f,0);assert(g.active==16&&!hs_gestures_events(&g,180*1000000,true));
 step(&g,4,200,"Thumb_Up",.5f,.9f);assert(g.active==16);
 step(&g,5,230,"Thumb_Up",.5f,.9f);assert(g.active==144&&hs_gestures_events(&g,230*1000000,true)==128);
 step(&g,6,250,"Thumb_Up",.2f,.1f);step(&g,7,280,"Thumb_Up",.2f,.1f);
 assert(!g.active&&hs_gestures_events(&g,280*1000000,false)==144);
 hs_gestures_step(&g,NULL,300*1000000);assert(!g.valid&&!g.active&&!hs_gestures_events(&g,300*1000000,false));
 step(&g,8,310,"Thumb_Up",.9f,0);assert(g.active==16&&!hs_gestures_events(&g,310*1000000,true));
 snap.hands_count=2;strcpy(snap.gesture[1],"Victory");snap.gesture_score[1]=.9f;
 step(&g,9,330,"Thumb_Up",.9f,0);strcpy(snap.gesture[1],"Victory");snap.sequence=10;hs_gestures_step(&g,&snap,350*1000000);
 /* step clears gesture strings, so use two independent complete samples. */
 snap.sequence=11;hs_gestures_step(&g,&snap,370*1000000);assert(g.active==48);
 strcpy(snap.gesture[0],"Victory");strcpy(snap.gesture[1],"Thumb_Up");snap.gesture_score[0]=snap.gesture_score[1]=.9f;
 snap.sequence=12;hs_gestures_step(&g,&snap,550*1000000);snap.sequence=13;hs_gestures_step(&g,&snap,580*1000000);
 assert(g.active==48&&!hs_gestures_events(&g,580*1000000,true));
 snap.hands_count=0;snap.point_count=0;snap.sequence=14;hs_gestures_step(&g,&snap,600*1000000);
 snap.sequence=15;hs_gestures_step(&g,&snap,630*1000000);assert(g.valid&&!g.active&&hs_gestures_events(&g,630*1000000,false)==48);
 snap.hands_count=1;snap.point_count=21;
 step(&g,16,650,"Thumb_Up",NAN,NAN);step(&g,17,680,"Thumb_Up",INFINITY,INFINITY);
 assert(!g.active);
 memset(snap.gesture[0],'X',32);snap.gesture_score[0]=1;snap.sequence=18;
 hs_gestures_step(&g,&snap,700*1000000);snap.sequence=19;hs_gestures_step(&g,&snap,730*1000000);assert(!g.active);
 step(&g,1,760,"Thumb_Up",.9f,0);assert(g.active==16&&!hs_gestures_events(&g,760*1000000,true));
 snap.kind=SIGHT_SNAPSHOT_FACE;hs_gestures_step(&g,&snap,800*1000000);assert(!g.valid);
 puts("SIGHT_GESTURE_UNIT_PASS=1");
}
