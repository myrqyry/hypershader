#include "runtime/noise-field-cache.hpp"
#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>
using namespace hypershader;
using namespace std::chrono_literals;
#define CHECK(expr) do { if(!(expr)){std::cerr<<"FAIL "<<__LINE__<<" "<<#expr<<"\n";return 1;} }while(false)
int main(){
    NoiseFieldCache cache(12,3);
    NoiseFieldKey a{0,64,17,3,8,1},b{0,64,29,3,8,1},c{1,64,17,3,8,1},d{2,64,17,3,8,1};
    int generated=0;
    auto make=[&]{++generated;return NoiseFieldPixels(4, uint8_t(generated));};
    auto first=cache.get(a,make);
    CHECK(first&&(*first)[0]==1);
    CHECK(cache.get(a,make)==first&&generated==1);
    auto second=cache.get(b,make);
    CHECK(second&&second!=first);
    CHECK(cache.get(a,make)==first);
    CHECK(cache.get(c,make));
    CHECK(cache.get(a,make)==first);
    CHECK(cache.get(d,make));
    CHECK(cache.get(a,make)==first); // a was touched before eviction
    CHECK(cache.get(b,make)!=second&&generated==5); // least-recently-used b evicted
    CHECK((*second)[0]==2); // outstanding owners survive eviction
    auto oversized=cache.get(a,[&]{return NoiseFieldPixels(20,1);});
    CHECK(oversized==first);
    NoiseFieldCache small(3,2);
    int bigCount=0;
    auto big=[&]{++bigCount;return NoiseFieldPixels(4,9);};
    CHECK(small.get(a,big)&&small.get(a,big)&&bigCount==2);
    CHECK(!small.get(b,[]{return NoiseFieldPixels{};}));
    CHECK(!small.get(b,[]{throw 42;return NoiseFieldPixels{};}));
    CHECK(small.get(b,[]{return NoiseFieldPixels(2,7);}));
    NoiseFieldCache entries(100,1);
    CHECK(entries.get(a,make));CHECK(entries.get(b,make));
    int before=generated;CHECK(entries.get(a,make)&&generated==before+1);
    // Multiple source workers requesting one identical recipe share one generation.
    NoiseFieldCache shared(1024,8);
    std::atomic<int> calls{0},ready{0};
    std::atomic<bool> go{false};
    std::vector<NoiseFieldPtr> results(8);
    std::vector<std::thread> threads;
    for(size_t i=0;i<results.size();++i)threads.emplace_back([&,i]{
        ++ready;while(!go.load())std::this_thread::yield();
        results[i]=shared.get(a,[&]{++calls;std::this_thread::sleep_for(20ms);return NoiseFieldPixels(32,123);});
    });
    while(ready.load()!=8)std::this_thread::yield();go=true;
    for(auto& t:threads)t.join();
    CHECK(calls==1&&results[0]);
    for(const auto& result:results)CHECK(result==results[0]&&(*result)[0]==123);
    std::cout<<"NOISE_CACHE PASS=1 concurrent_generations="<<calls<<"\n";
}
