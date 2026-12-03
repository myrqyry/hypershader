#pragma once
#include <graphics/graphics.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* The public shader texture is always 100 RGBA32F entity records.
 * The scene serializer supplies the complete row, including hidden slots.
 * All access is on the OBS graphics thread. */
#define HS_ENTITY_CAPACITY 100
struct hs_entity_texture {
    gs_texture_t *texture;
    bool valid;
    float uploaded[HS_ENTITY_CAPACITY * 4];
    uint64_t uploads, reused;
};

static inline void hs_entity_texture_destroy(struct hs_entity_texture *cache)
{
    if (cache->texture)
        gs_texture_destroy(cache->texture);
    memset(cache, 0, sizeof(*cache));
}

static inline bool hs_entity_texture_update(struct hs_entity_texture *cache,
                                            const float *records)
{
    if (!cache || !records)
        return false;
    if (cache->texture && cache->valid &&
        memcmp(cache->uploaded, records, sizeof(cache->uploaded)) == 0) {
        ++cache->reused;
        return true;
    }
    cache->valid = false;
    if (!cache->texture)
        cache->texture = gs_texture_create(HS_ENTITY_CAPACITY, 1, GS_RGBA32F,
                                           1, NULL, GS_DYNAMIC);
    if (!cache->texture)
        return false;
    /* Unlike gs_texture_set_image (void), explicit mapping lets a failed
     * upload remain retryable rather than marking stale pixels current. */
    uint8_t *mapped = NULL;
    uint32_t pitch = 0;
    if (!gs_texture_map(cache->texture, &mapped, &pitch))
        return false;
    const bool ok = mapped && pitch >= sizeof(cache->uploaded);
    if (ok)
        memcpy(mapped, records, sizeof(cache->uploaded));
    gs_texture_unmap(cache->texture);
    if (!ok)
        return false;
    memcpy(cache->uploaded, records, sizeof(cache->uploaded));
    cache->valid = true;
    ++cache->uploads;
    return true;
}
