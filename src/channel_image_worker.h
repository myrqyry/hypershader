#pragma once
#include "channel_image_compat.h"

#ifdef __cplusplus
extern "C" {
#endif

struct hs_channel_worker;
struct hs_channel_worker *hs_channel_worker_create(void);
void hs_channel_worker_destroy(struct hs_channel_worker *worker);
bool hs_channel_worker_request(struct hs_channel_worker *worker, size_t slot, const char *path);
void hs_channel_worker_cancel(struct hs_channel_worker *worker, size_t slot);
// Caller owns graphics; serialized with request/cancel. 0=pending/no result,
// 1=valid replacement, -1=GPU allocation failed (old image retained).
int hs_channel_worker_commit(struct hs_channel_worker *worker, size_t slot, hs_channel_image_t *image);

#ifdef __cplusplus
}
#endif
