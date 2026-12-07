#ifndef SYNAPSE_GRAPHICS_BUDGET_V1_H
#define SYNAPSE_GRAPHICS_BUDGET_V1_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define SYNAPSE_HYPERSHADER_GRAPH_BYTES_V1 "hypershader_graph_reserved_bytes_v1"
/* Optional module-level read, resolved after OBS module load. Logical
 * retained graph-plan bytes only; no driver memory query, allocation,
 * enumeration or blocking. Valid while provider module is loaded.
 * Consumers must not subtract this gauge from measured free VRAM. */
typedef uint64_t (*synapse_graph_bytes_v1)(void);
#ifdef __cplusplus
}
#endif
#endif
