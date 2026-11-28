#ifndef HS_LIVE_CONTROLS_H
#define HS_LIVE_CONTROLS_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define HS_LIVE_CONTROL_LIMIT 256
#define HS_LIVE_CONTROL_KEY_SIZE 256
#define HS_LIVE_CONTROL_FRESH_NS UINT64_C(300000000)
#define HS_LIVE_CONTROL_VALID (UINT64_C(1)<<32)

/* Native, in-process only. Schema is obtained on a form rebuild, values
 * are copied to caller-owned storage without a graphics lock. */
struct hs_live_control_schema {
    uint64_t generation;
    uint32_t count;
    char keys[HS_LIVE_CONTROL_LIMIT][HS_LIVE_CONTROL_KEY_SIZE];
};
struct hs_live_control_values {
    uint64_t generation;
    uint64_t values[HS_LIVE_CONTROL_LIMIT];
};
static inline uint64_t hs_live_control_pack(float value)
{
    uint32_t bits;
    memcpy(&bits,&value,sizeof bits);
    return HS_LIVE_CONTROL_VALID|bits;
}
static inline float hs_live_control_unpack(uint64_t packed)
{
    uint32_t bits=(uint32_t)packed;
    float value;
    memcpy(&value,&bits,sizeof value);
    return value;
}
#endif
