#include "interop/formula_cache.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>
using namespace std::chrono_literals;
int main(){
 float points[HS_FORMULA_POINTS]{};
 assert(hs_formula_compile("sin(2*pi*p)",points));
 assert(std::abs(points[64]-1.f)<1e-6f);
 assert(!hs_formula_compile("sqrt(-1)",points));
 auto *cache=hs_formula_cache_create();assert(cache);
 hs_formula_bank bank{};
 assert(hs_formula_add(&bank,"0.5")&&hs_formula_add(&bank,"-0.25"));
 assert(hs_formula_add(&bank,"0.5")&&bank.count==2);
 auto wait=[&](const char* expression,float expected){
  for(int i=0;i<1000;++i){
   hs_formula_bank ready{};hs_formula_cache_snapshot(cache,&ready);
   float value=0;
   if(hs_formula_signal(&ready,expression,-.25,&value))return value==expected;
   std::this_thread::sleep_for(1ms);
  }
  return false;
 };
 hs_formula_cache_configure(cache,&bank);assert(wait("0.5",.5f));assert(wait("-0.25",-.25f));
 hs_formula_bank replacement{};
 assert(hs_formula_add(&replacement,"sqrt(-1)")&&hs_formula_add(&replacement,"sin(2*pi*p)"));
 hs_formula_cache_configure(cache,&replacement);assert(wait("sin(2*pi*p)",-1.f));
 hs_formula_bank ready{};float value=0;
 for(int i=0;i<100;++i){hs_formula_cache_snapshot(cache,&ready);if(ready.count==2)break;std::this_thread::sleep_for(1ms);}
 assert(!hs_formula_signal(&ready,"0.5",.25,&value));
 assert(!hs_formula_signal(&ready,"sqrt(-1)",.25,&value));
 assert(!hs_formula_signal(&ready,"sin(2*pi*p)",INFINITY,&value));
 for(int i=0;i<100;++i){hs_formula_cache_configure(cache,&bank);hs_formula_cache_configure(cache,&replacement);}
 assert(wait("sin(2*pi*p)",-1.f));
 hs_formula_bank empty{};hs_formula_cache_configure(cache,&empty);
 hs_formula_cache_snapshot(cache,&ready);assert(ready.count==0);
 hs_formula_cache_destroy(cache);std::cout<<"FORMULA_CACHE_PASS=1\n";
}
