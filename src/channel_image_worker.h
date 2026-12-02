#pragma once
#include "channel_image_compat.h"

#ifdef __cplusplus
extern "C" {
#endif

struct hs_noise_request {
    int mode, size, seed, octaves, scale;
    bool tile;
};
bool hs_noise_available(void);
bool hs_noise_valid(const struct hs_noise_request *request);
bool hs_noise_equal(const struct hs_noise_request *a, const struct hs_noise_request *b);
struct hs_channel_worker;
struct hs_channel_worker *hs_channel_worker_create(void);
void hs_channel_worker_destroy(struct hs_channel_worker *worker);
bool hs_channel_worker_request(struct hs_channel_worker *worker, size_t slot, const char *path);
bool hs_channel_worker_request_noise(struct hs_channel_worker *worker, size_t slot, const struct hs_noise_request *request);
void hs_channel_worker_cancel(struct hs_channel_worker *worker, size_t slot);
// Caller owns graphics; serialized with request/cancel. 0=pending/no result,
// 1=valid replacement, -1=GPU allocation failed (old image retained).
int hs_channel_worker_commit(struct hs_channel_worker *worker, size_t slot, hs_channel_image_t *image);

#ifdef __cplusplus
}
#endif
