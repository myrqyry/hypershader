#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Only consume displacement once per completed graph pass sequence. */
static inline bool hs_sight_flow_step(uint64_t previous, uint64_t current, bool present)
{
    return present && previous != 0 && current > previous;
}

/* Sequence numbers are process-wide, not per producer. The explicit
 * predecessor is authoritative; numeric adjacency is not required. */
static inline bool hs_sight_flow_linked_step(uint64_t previous, uint64_t current,
                                            uint64_t predecessor, bool present, bool linked)
{
    return linked && hs_sight_flow_step(previous, current, present) &&
           predecessor == previous;
}
