#include "interop/data_driver.h"
#include <cassert>
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include <cstring>
#include <cmath>
using namespace std::chrono_literals;
static std::atomic<int> mode{0},calls{0};
static const char *uuid="aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa";
static const char *other="bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb";
static size_t reader(const char *id,char *buf,size_t cap,uint64_t *seq,uint64_t *age){
 ++calls;
 if(strcmp(id,uuid))return 0;
 const char *value=mode==0?"0.75":mode==1?"\"0.75\"":mode==2?"true":mode==3?"null":mode==4?"1e999":"-2.5";
 size_t n=strlen(value)+1;
 if(cap>=n)memcpy(buf,value,n);
 *seq=1;*age=mode==5?1000:0;return n;
}
static bool gesture_reader(const char *id,int axis,float *value){
 ++calls;
 if(strcmp(id,uuid)||mode==1)return false;
 *value=mode==2?NAN:mode==3?1.2f:axis==1?.2f:.8f;
 return true;
}
int main(){
 auto *d=hs_data_driver_create_for_test(reader);
 assert(d);
 float value=99;
 assert(!hs_data_driver_read(d,uuid,500,&value));
 assert(calls==0);
 hs_data_driver_configure(d,uuid,500);
 auto settle=[](){std::this_thread::sleep_for(260ms);};
 settle();assert(hs_data_driver_read(d,uuid,500,&value)&&value==.75f);
 assert(!hs_data_driver_read(d,other,500,&value));
 assert(!hs_data_driver_read(d,uuid,600,&value));
 mode=1;settle();assert(!hs_data_driver_read(d,uuid,500,&value));
 mode=2;settle();assert(hs_data_driver_read(d,uuid,500,&value)&&value==1);
 mode=3;settle();assert(!hs_data_driver_read(d,uuid,500,&value));
 mode=4;settle();assert(!hs_data_driver_read(d,uuid,500,&value));
 mode=5;settle();assert(!hs_data_driver_read(d,uuid,500,&value));
 hs_data_driver_configure(d,other,500);assert(!hs_data_driver_read(d,uuid,500,&value));
 settle();assert(!hs_data_driver_read(d,other,500,&value));
 hs_data_driver_configure(d,"",500);settle();auto n=calls.load();settle();assert(calls==n);
 hs_data_driver_destroy(d);
 mode=0;
 d=hs_data_driver_create_for_test(reader);
 hs_data_driver_set_gesture_reader_for_test(d,gesture_reader);
 hs_data_driver_configure_channel(d,uuid,250,1);
 settle();assert(hs_data_driver_read_channel(d,uuid,250,1,&value)&&value==.2f);
 assert(!hs_data_driver_read_channel(d,uuid,250,2,&value));
 assert(!hs_data_driver_read(d,uuid,250,&value));
 hs_data_driver_configure_channel(d,uuid,250,2);
 assert(!hs_data_driver_read_channel(d,uuid,250,1,&value));
 settle();assert(hs_data_driver_read_channel(d,uuid,250,2,&value)&&value==.8f);
 for(int bad:{1,2,3}){mode=bad;settle();assert(!hs_data_driver_read_channel(d,uuid,250,2,&value));}
 mode=0;settle();assert(hs_data_driver_read_channel(d,uuid,250,2,&value));
 hs_data_driver_configure(d,uuid,500);settle();assert(hs_data_driver_read(d,uuid,500,&value)&&value==.75f);
 hs_data_driver_destroy(d);
 d=hs_data_driver_create_for_test(reader);
 hs_data_driver_set_gesture_reader_for_test(d,gesture_reader);
 hs_data_request requests[3]={{uuid,250,1},{uuid,250,2},{uuid,500,0}};
 hs_data_driver_configure_many(d,requests,3);
 settle();
 hs_data_snapshot snapshot={};
 hs_data_driver_snapshot(d,&snapshot);
 assert(hs_data_snapshot_read(&snapshot,uuid,250,1,&value)&&value==.2f);
 assert(hs_data_snapshot_read(&snapshot,uuid,250,2,&value)&&value==.8f);
 assert(hs_data_snapshot_read(&snapshot,uuid,500,0,&value)&&value==.75f);
 assert(!hs_data_snapshot_read(&snapshot,other,250,1,&value));
 hs_data_driver_configure_many(d,requests+1,1);
 assert(!hs_data_driver_read_channel(d,uuid,250,1,&value));
 settle();assert(hs_data_driver_read_channel(d,uuid,250,2,&value)&&value==.8f);
 assert(!hs_data_driver_read(d,uuid,500,&value));
 hs_data_driver_destroy(d);
 std::cout<<"DATA_DRIVER_PASS=1\n";
}
