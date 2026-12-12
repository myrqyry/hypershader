#ifndef HS_GRAPH_BUDGET_H
#define HS_GRAPH_BUDGET_H
#include <stdbool.h>
#include <stdint.h>

#define HS_GRAPH_MAX_MIB 512
#define HS_GRAPH_MAX_PASSES 8
#define HS_GRAPH_FIXED_MAX 8192
#define HS_GRAPH_MIB UINT64_C(1048576)

static inline uint32_t hs_graph_extent(uint32_t full, uint32_t divisor)
{
    return full / divisor + (full % divisor != 0);
}

static inline uint32_t hs_graph_pass_extent(uint32_t full, uint32_t divisor, uint32_t fixed)
{
    return fixed ? fixed : hs_graph_extent(full, divisor);
}

static inline bool hs_graph_valid_size(uint32_t divisor, uint32_t w, uint32_t h)
{
    if (divisor != 1 && divisor != 2 && divisor != 4 && divisor != 8)
        return false;
    return (!w && !h) || (divisor == 1 && w && h &&
                         w <= HS_GRAPH_FIXED_MAX && h <= HS_GRAPH_FIXED_MAX);
}

static inline bool hs_graph_add_surface(uint64_t *total, uint32_t width, uint32_t height,
                                       uint32_t bytes_per_pixel, uint32_t count)
{
    if (!width || !height || (bytes_per_pixel != 4 && bytes_per_pixel != 8 && bytes_per_pixel != 16) || !count)
        return false;
    uint64_t pixels = (uint64_t)width * height;
    uint64_t multiplier = (uint64_t)bytes_per_pixel * count;
    if (pixels > (UINT64_MAX - *total) / multiplier)
        return false;
    *total += pixels * multiplier;
    return true;
}

/* Logical color payload: reserve capture, both compositor surfaces and
 * transparent pixel even when compositing is currently off; two textures
 * per persistent buffer. Excludes unrelated source/ML/channel resources,
 * graphics-driver overhead and the caller's output target. */
static inline bool hs_graph_budget_bytes_sized(uint32_t width, uint32_t height,
                                         uint32_t output_bpp, const uint32_t *divisor,
                                         const uint32_t *fixed_w, const uint32_t *fixed_h,
                                         const uint32_t *buffer_bpp, unsigned count, uint64_t *out)
{
    if (!count || count > HS_GRAPH_MAX_PASSES || (!!fixed_w != !!fixed_h) ||
        (output_bpp != 4 && output_bpp != 8))
        return false;
    uint64_t total = 4;
    if (!hs_graph_add_surface(&total, width, height, output_bpp, 3))
        return false;
    for (unsigned i = 0; i < count; i++) {
        uint32_t d = divisor[i];
        uint32_t w = fixed_w ? fixed_w[i] : 0, h = fixed_h ? fixed_h[i] : 0;
        if (!hs_graph_valid_size(d, w, h))
            return false;
        if (!hs_graph_add_surface(&total, hs_graph_pass_extent(width, d, w),
                                  hs_graph_pass_extent(height, d, h), buffer_bpp[i], 2))
            return false;
    }
    *out = total;
    return true;
}
static inline bool hs_graph_budget_bytes(uint32_t width, uint32_t height,
                                         uint32_t output_bpp, const uint32_t *divisor,
                                         const uint32_t *buffer_bpp, unsigned count, uint64_t *out)
{
    return hs_graph_budget_bytes_sized(width, height, output_bpp, divisor, 0, 0,
                                       buffer_bpp, count, out);
}
/* Inclusive lifetime intervals, evaluated once when compiling a plan.
 * Compare immutable descriptors, not coincidentally equal resized extents.
 * Persistent owners never participate in aliasing. */
static inline bool hs_graph_plan_slots_sized(unsigned count, const uint32_t *divisor,
    const uint32_t *fixed_w, const uint32_t *fixed_h, const uint32_t *format,
    const bool *transient, const unsigned *last_use, unsigned *owner)
{
    if (!count || count > HS_GRAPH_MAX_PASSES) return false;
    unsigned end[HS_GRAPH_MAX_PASSES] = {0};
    for (unsigned i = 0; i < count; ++i) {
        if (!hs_graph_valid_size(divisor[i], fixed_w[i], fixed_h[i]) || format[i] > 2)
            return false;
        owner[i] = i;
        if (!transient[i]) continue;
        if (last_use[i] < i || last_use[i] > count) return false;
        for (unsigned j = 0; j < i; ++j) {
            if (owner[j] == j && transient[j] && end[j] < i &&
                divisor[j] == divisor[i] && fixed_w[j] == fixed_w[i] &&
                fixed_h[j] == fixed_h[i] && format[j] == format[i]) {
                owner[i] = j;
                break;
            }
        }
        end[owner[i]] = last_use[i];
    }
    return true;
}

/* Budget reflects physical owners, while retaining the existing conservative
 * capture/compositor reservation. It is not measured driver VRAM. */
static inline bool hs_graph_planned_bytes_sized(uint32_t width, uint32_t height,
    uint32_t output_bpp, const uint32_t *divisor, const uint32_t *fixed_w,
    const uint32_t *fixed_h, const uint32_t *buffer_bpp, const bool *transient,
    const unsigned *owner, unsigned count, uint64_t *out)
{
    if (!count || count > HS_GRAPH_MAX_PASSES || (output_bpp != 4 && output_bpp != 8))
        return false;
    uint64_t total = 4;
    if (!hs_graph_add_surface(&total, width, height, output_bpp, 3))
        return false;
    for (unsigned i = 0; i < count; ++i) {
        if (!hs_graph_valid_size(divisor[i], fixed_w[i], fixed_h[i]) ||
            owner[i] > i || owner[owner[i]] != owner[i])
            return false;
        if (owner[i] != i) {
            const unsigned j = owner[i];
            if (!transient[i] || !transient[j] || divisor[j] != divisor[i] ||
                fixed_w[j] != fixed_w[i] || fixed_h[j] != fixed_h[i] ||
                buffer_bpp[j] != buffer_bpp[i])
                return false;
            continue;
        }
        if (!hs_graph_add_surface(&total,
            hs_graph_pass_extent(width, divisor[i], fixed_w[i]),
            hs_graph_pass_extent(height, divisor[i], fixed_h[i]),
            buffer_bpp[i], transient[i] ? 1 : 2))
            return false;
    }
    *out = total;
    return true;
}
#endif
