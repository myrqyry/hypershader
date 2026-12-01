#include "interop/transport_driver.h"
#include <util/platform.h>
#include <atomic>
#include <cassert>
#include <cmath>
#include <chrono>
#include <thread>
#include <iostream>
using namespace std::chrono_literals;
static std::atomic<int> mode{0},calls{0};
static bool reader(mqr_musical_transport_v1 *s,uint32_t size){
 ++calls;
 if(size!=sizeof(*s)||mode==3)return false;
 *s={os_gettime_ns(),750,10000,120,0,0,4,0};
 if(mode==1)s->playing=1;
 if(mode==2){s->playing=1;s->frozen=1;}
 if(mode==4)s->timestamp_ns-=MQR_TRANSPORT_MAX_AGE_NS;
 if(mode==5)s->bpm=NAN;
 return true;
}
int main(){
 auto *d=hs_transport_driver_create_for_test(reader);assert(d);
 float music[HS_MUSIC_FIELDS]={.2f,.3f,.4f,99,.1f,.2f,.3f};
 assert(!hs_transport_driver_apply(d,music)&&music[HS_MUSIC_BPM]==99&&calls==0);
 hs_transport_driver_configure(d,true);
 auto settle=[](){std::this_thread::sleep_for(90ms);};
 settle();assert(hs_transport_driver_apply(d,music));
 assert(music[HS_MUSIC_BPM]==120&&music[HS_MUSIC_BEAT_PHASE]==.5f&&music[HS_MUSIC_BAR_PHASE]==.375f);
 assert(music[0]==.2f&&music[1]==.3f&&music[2]==.4f);
 mode=1;settle();assert(hs_transport_driver_apply(d,music)&&music[HS_MUSIC_BEAT_PHASE]>=.5f&&music[HS_MUSIC_BEAT_PHASE]<.7f);
 mode=2;settle();assert(hs_transport_driver_apply(d,music)&&music[HS_MUSIC_BEAT_PHASE]==.5f);
 for(int m=3;m<=5;++m){mode=m;std::this_thread::sleep_for(150ms);music[HS_MUSIC_BPM]=99;assert(!hs_transport_driver_apply(d,music)&&music[HS_MUSIC_BPM]==99);}
 mode=0;settle();assert(hs_transport_driver_apply(d,music));
 hs_transport_driver_configure(d,false);assert(!hs_transport_driver_apply(d,music));settle();auto count=calls.load();settle();assert(calls==count);
 hs_transport_driver_destroy(d);
 mqr_musical_transport_v1 s{1000000000,990,1000,120,1,0,4,0};double beat,bar;
 assert(mqr_transport_phases(&s,1050000000,&beat,&bar)&&beat==0&&bar==.5);
 assert(!mqr_transport_phases(&s,1100000000,&beat,&bar));
 std::cout<<"MUSICAL_TRANSPORT_PASS=1\n";
}
