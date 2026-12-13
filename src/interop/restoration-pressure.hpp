#pragma once
#include <cstdint>
#include <optional>
#include <cmath>
namespace hs {
// Control-lane hysteresis for OBS frame-budget evidence, not GPU occupancy.
// An invalid or discontinuous sampling interval cannot confirm a transition.
class RestorationPressure {
    bool limited_=false;
    uint64_t since_=0,last_=0;
    bool haveSince_=false,haveLast_=false;
public:
    void reset(){limited_=false;since_=last_=0;haveSince_=haveLast_=false;}
    bool observe(std::optional<double> percent,uint64_t ms){
        if(!percent||!std::isfinite(*percent)||*percent<0){reset();return false;}
        if(haveLast_&&(ms<=last_||ms-last_>1000)){reset();}
        last_=ms;haveLast_=true;
        const bool qualifying=limited_?*percent<=75.:*percent>=90.;
        if(!qualifying)haveSince_=false;
        else{
            if(!haveSince_){since_=ms;haveSince_=true;}
            if(ms-since_ >= (limited_?3000:1000)){
                limited_=!limited_;haveSince_=false;
            }
        }
        return limited_;
    }
};
inline bool pressureFresh(uint64_t published,uint64_t now){
    return published&&now>=published&&now-published<=750;
}
}
