#include "interop/controller_signals.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
static size_t packet(unsigned char *out,const char *address,const char *type,uint32_t bits){
 size_t a=(strlen(address)+4)&~size_t(3),t=(strlen(type)+4)&~size_t(3);
 memset(out,0,a+t+4);memcpy(out,address,strlen(address));memcpy(out+a,type,strlen(type));
 for(int i=0;i<4;i++)out[a+t+i]=(bits>>(24-8*i))&255;
 return a+t+4;
}
int main(){
 float v=-1;
 assert(!hs_controller_read(9,0,7,5000,1000,&v));
 assert(hs_controller_publish(9,0,7,.75f,1000));
 assert(hs_controller_read(9,0,7,5000,1000,&v)&&fabs(v-.75f)<.0001f);
 assert(!hs_controller_read(9,1,7,5000,1000,&v));
 assert(!hs_controller_read(9,0,7,100,1100,&v));
 assert(!hs_controller_read(9,0,7,100,999,&v));
 assert(!hs_controller_publish(9,16,7,.5f,1000));
 assert(!hs_controller_publish(9,0,128,.5f,1000));
 assert(!hs_controller_publish(9,0,7,NAN,1000));
 assert(hs_controller_publish(10,0,60,1,1000));
 assert(hs_controller_publish(10,0,60,0,1001));
 assert(hs_controller_read(10,0,60,100,1001,&v)&&v==0);
 unsigned char buf[128];unsigned slot=999;size_t n=packet(buf,"/hypershader/127",",f",0x3f000000);
 assert(hs_osc_decode(buf,n,&slot,&v)&&slot==127&&v==.5f);
 assert(!hs_osc_decode(buf,n-1,&slot,&v));
 assert(!hs_osc_decode(buf,n+1,&slot,&v));
 n=packet(buf,"/hypershader/128",",f",0x3f000000);assert(!hs_osc_decode(buf,n,&slot,&v));
 n=packet(buf,"/hypershader/01",",f",0x3f000000);assert(!hs_osc_decode(buf,n,&slot,&v));
 n=packet(buf,"/hypershader/2",",f",0x7fc00000);assert(!hs_osc_decode(buf,n,&slot,&v));
 n=packet(buf,"/hypershader/2",",i",1);assert(hs_osc_decode(buf,n,&slot,&v)&&slot==2&&v==1);
 n=packet(buf,"/hypershader/2",",i",2);assert(!hs_osc_decode(buf,n,&slot,&v));
 n=packet(buf,"/hypershader/2",",f",0x3f800000);buf[15]=7;assert(!hs_osc_decode(buf,n,&slot,&v));
 assert(hs_controller_publish(11,0,2,.5f,1000));
 hs_controller_clear(9);assert(!hs_controller_read(9,0,7,5000,1000,&v));
 assert(hs_controller_read(11,0,2,5000,1000,&v)&&fabs(v-.5f)<.0001f);
 hs_controller_clear(11);assert(!hs_controller_read(11,0,2,5000,1000,&v));
 std::cout<<"CONTROLLER_SIGNALS_PASS=1\n";
}
