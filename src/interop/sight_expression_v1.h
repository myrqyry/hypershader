#pragma once
/* Stable named MediaPipe expression slots; NOT provider array indices.
 * Optional caller-owned ABI. Missing/duplicate/nonfinite names are invalid.
 * Existing tracking snapshot v1 stays byte-for-byte unchanged. */
#include <stdint.h>
#define SIGHT_EXPRESSION_ABI_V1 1u
#define HS_EXPR_COUNT 52u
#define HS_DRIVER_EXPRESSION 13
#define HS_EXPR_JAW_OPEN 25u
#define HS_EXPR_SMILE_LEFT 44u
typedef struct sight_expression_v1 {
    uint32_t abi_version,struct_size;
    uint64_t sequence,valid_mask;
    float values[HS_EXPR_COUNT];
} sight_expression_v1;
static inline const char *hs_expression_name(unsigned slot)
{
    static const char *const names[HS_EXPR_COUNT]={
        "_neutral","browDownLeft","browDownRight","browInnerUp","browOuterUpLeft",
        "browOuterUpRight","cheekPuff","cheekSquintLeft","cheekSquintRight","eyeBlinkLeft",
        "eyeBlinkRight","eyeLookDownLeft","eyeLookDownRight","eyeLookInLeft","eyeLookInRight",
        "eyeLookOutLeft","eyeLookOutRight","eyeLookUpLeft","eyeLookUpRight","eyeSquintLeft",
        "eyeSquintRight","eyeWideLeft","eyeWideRight","jawForward","jawLeft",
        "jawOpen","jawRight","mouthClose","mouthDimpleLeft","mouthDimpleRight",
        "mouthFrownLeft","mouthFrownRight","mouthFunnel","mouthLeft","mouthLowerDownLeft",
        "mouthLowerDownRight","mouthPressLeft","mouthPressRight","mouthPucker","mouthRight",
        "mouthRollLower","mouthRollUpper","mouthShrugLower","mouthShrugUpper","mouthSmileLeft",
        "mouthSmileRight","mouthStretchLeft","mouthStretchRight","mouthUpperUpLeft","mouthUpperUpRight",
        "noseSneerLeft","noseSneerRight"};
    return slot<HS_EXPR_COUNT?names[slot]:0;
}
