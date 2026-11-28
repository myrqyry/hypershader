#include "interop/data_driver.h"
#include <cassert>
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include <cstring>
using namespace std::chrono_literals;
static std::atomic<int> mode{0},calls{0},firstCalls{0},secondCalls{0};
static const char *uuid="aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa";
static const char *other="bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb";
static size_t reader(const char *id,char *buf,size_t cap,uint64_t *seq,uint64_t *age){
 ++calls;
 if(!strcmp(id,uuid))++firstCalls;else if(!strcmp(id,other))++secondCalls;
 if(strcmp(id,uuid)&&strcmp(id,other))return 0;
 if(!strcmp(id,other)&&mode==6){const char *v="0.4";memcpy(buf,v,4);*seq=1;*age=0;return 4;}
 if(strcmp(id,uuid))return 0;
 const char *value=mode==0?"0.75":mode==1?"\"0.75\"":mode==2?"true":mode==3?"null":mode==4?"1e999":"-2.5";
 size_t n=strlen(value)+1;
 if(cap>=n)memcpy(buf,value,n);
 *seq=1;*age=mode==5?1000:0;return n;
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
 mode=6;
 hs_data_key keys[4]={};strcpy(keys[0].uuid,uuid);keys[0].age_ms=2000;
 strcpy(keys[1].uuid,other);keys[1].age_ms=2000;keys[2]=keys[0];keys[3]=keys[0];keys[3].age_ms=3000;
 const auto firstBefore=firstCalls.load(),secondBefore=secondCalls.load();
 hs_data_driver_configure_many(d,keys,4);settle();
 hs_data_sample samples[4]={};
 hs_data_driver_read_many(d,keys,4,samples);
 assert(samples[0].valid&&samples[0].value==-2.5f);
 assert(samples[1].valid&&samples[1].value==.4f);
 assert(samples[2].valid&&samples[2].value==samples[0].value);
 assert(samples[3].valid&&samples[3].value==samples[0].value);
 const auto firstDelta=firstCalls.load()-firstBefore,secondDelta=secondCalls.load()-secondBefore;
 assert(firstDelta>=2&&secondDelta>=2&&abs(firstDelta-secondDelta)<=1);
 std::cout<<"DATA_DEDUP first="<<firstDelta<<" second="<<secondDelta<<"\n";
 hs_data_driver_configure_many(d,keys+1,1);settle();
 hs_data_driver_read_many(d,keys,4,samples);
 assert(!samples[0].valid&&samples[1].valid&&!samples[2].valid&&!samples[3].valid);
 hs_data_driver_destroy(d);
 std::cout<<"DATA_DRIVER_PASS=1\n";
}
