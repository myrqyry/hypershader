#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* One worker shared by all shader instances. Acquire/release at source
 * lifetime boundaries, never on a render tick. */
bool hs_audience_acquire(void);
void hs_audience_release(void);
/* Graphics-safe cached read: zero/unavailable if absent, stale or contended. */
bool hs_audience_sample(float *level);
#ifdef __cplusplus
}
#endif
