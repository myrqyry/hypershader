#ifndef HS_PITCH_ESTIMATE_H
#define HS_PITCH_ESTIMATE_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Latest chronological PCM history; zero means insufficient or unvoiced. */
float hs_pitch_estimate(const float *data,size_t capacity,size_t start,size_t count,unsigned rate);
#ifdef __cplusplus
}
#endif
#endif
