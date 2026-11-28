#pragma once
#include <stdbool.h>
#include <stdint.h>
struct hs_gpu_timer {unsigned queries[2];bool supported,checked,pending;uint64_t started;};
bool hs_gpu_timer_begin(struct hs_gpu_timer *timer,uint64_t now);
void hs_gpu_timer_end(struct hs_gpu_timer *timer);
bool hs_gpu_timer_poll(struct hs_gpu_timer *timer,uint64_t now,uint64_t *ns);
void hs_gpu_timer_reset(struct hs_gpu_timer *timer);
