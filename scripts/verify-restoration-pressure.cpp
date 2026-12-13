#include "interop/restoration-pressure.hpp"
#include <cassert>
#include <limits>
#include <cstdio>
using namespace hs;
int main(){
    RestorationPressure g;
    assert(!g.observe(95.,100));
    assert(!g.observe(95.,600));
    assert(g.observe(95.,1100));
    assert(g.observe(85.,1600));
    assert(g.observe(70.,2100));
    assert(g.observe(70.,2600));
    assert(g.observe(80.,3100)); // interrupted recovery
    for(unsigned t=3600;t<6600;t+=500)assert(g.observe(70.,t));
    assert(!g.observe(70.,6600));
    assert(!g.observe(95.,7100));
    assert(!g.observe(95.,10000)); // missing interval cannot confirm
    assert(!g.observe(95.,10500));
    assert(g.observe(95.,11000));
    assert(!g.observe(std::nullopt,11100));
    assert(!g.observe(std::numeric_limits<double>::quiet_NaN(),11200));
    assert(!g.observe(95.,11300));
    assert(!g.observe(95.,11200)); // backwards clock resets
    assert(!pressureFresh(0,1000));
    assert(!pressureFresh(1001,1000));
    assert(pressureFresh(1000,1750));
    assert(!pressureFresh(1000,1751));
    std::puts("RESTORATION_PRESSURE hysteresis, missing/stale and backwards samples PASS");
}
