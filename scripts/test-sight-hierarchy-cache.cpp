#include "fixtures/sight_hierarchy_cache.hpp"
#include <cassert>
#include <cstdio>
int main(){
    HierarchyCache cache;
    const DepthIdentity first{1,11,320,180,1};
    assert(!cache.matches(first));
    cache.publish(first);
    assert(cache.matches(first));
    assert(!cache.matches({2,11,320,180,1})); // different producer lifetime
    assert(!cache.matches({1,12,320,180,1})); // new resource sequence
    assert(!cache.matches({1,11,317,180,1})); // dimensions
    assert(!cache.matches({1,11,320,180,2})); // format
    assert(!cache.matches({0,11,320,180,1}));
    assert(!cache.matches({1,0,320,180,1}));
    cache.invalidate(); // lost depth or failed rebuild
    assert(!cache.matches(first));
    cache.publish({1,0,320,180,1});
    assert(!cache.matches({1,0,320,180,1}));
    cache.publish(first);
    assert(cache.matches(first));
    puts("SIGHT_HIERARCHY_CACHE PASS");
}
