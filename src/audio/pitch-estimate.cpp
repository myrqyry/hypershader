#include "pitch-estimate.h"
#include "pitch-tracker.hpp"
#include <algorithm>
float hs_pitch_estimate(const float *data,size_t capacity,size_t start,size_t count,unsigned rate)
{
    if(!data||!capacity||start>=capacity||count>capacity||rate<8000||rate>192000)return 0.f;
    const unsigned decimation=std::max(1u,(rate+4000)/8000);
    const size_t needed=512u*decimation;
    if(count<needed)return 0.f;
    // The original tracker owns its fixed buffers. Feed just the latest
    // bounded window on the existing audio worker, never the audio callback.
    hyperdsp::PitchTracker tracker;
    tracker.reset(rate);
    start=(start+count-needed)%capacity;
    for(size_t i=0;i<needed;i++)tracker.push(data[(start+i)%capacity]);
    const float hz=tracker.hz();
    return std::isfinite(hz)&&hz>=60.f&&hz<=500.f?hz:0.f;
}
