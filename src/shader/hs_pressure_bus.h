#ifndef HS_PRESSURE_BUS_H
#define HS_PRESSURE_BUS_H

/* Standalone, ABI-safe pressure coordination bus and degradation ladder.
 *
 * Pure C ABI: no C11 _Atomic or C++ std::atomic types cross this header,
 * and there is zero dependency on libobs. All atomic state lives inside the
 * opaque struct defined in hs_pressure_bus.c using C11 <stdatomic.h>.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HS_Q16_SHIFT 16u
#define HS_Q16_ONE (UINT32_C(1) << HS_Q16_SHIFT)
#define HS_BUS_DECAY_Q16_DEFAULT UINT32_C(62259) /* ~0.95 in Q16.16 */
#define HS_BUS_HIGH_WATER_Q16_DEFAULT UINT32_C(55706) /* ~0.85 in Q16.16 */
#define HS_BUS_LOW_WATER_Q16_DEFAULT UINT32_C(42598)  /* ~0.65 in Q16.16 */
#define HS_BUS_JITTER_SPAN_Q16_DEFAULT UINT32_C(6554) /* ~0.10 in Q16.16 */
#define HS_BUS_K_REF_EPOCHS_DEFAULT UINT32_C(4)
#define HS_BUS_DEFAULT_BUDGET_BYTES (UINT64_C(256) * 1024u * 1024u)

typedef struct hs_pressure_bus hs_pressure_bus_t;

/* ROOT.A contract flags describing a filter pipeline's structural guarantees. */
enum hs_contract_flag {
	HS_CONTRACT_NONE = 0u,
	HS_CONTRACT_FP16_SAFE = 1u << 0,        /* Whole-DAG safe for RGBA16F downcast (M2). */
	HS_CONTRACT_WHOLE_DAG = 1u << 1,        /* Never cut partial CNN stages (e.g. Conv2..3). */
	HS_CONTRACT_PERSISTENT_STATE = 1u << 2, /* Carries temporal/feedback history. */
	HS_CONTRACT_RECLAIMABLE = 1u << 3       /* Surfaces may be destroyed once m_eff == 0. */
};

/* ROOT.B nested degradation tier masks. */
enum hs_tier_mask {
	HS_TIER_M0_FULL = 0u,
	HS_TIER_M1_MIX_FADE = 1u << 0,       /* Smoothly ramp effective mix m_eff_q16 -> 0. */
	HS_TIER_M2_FP16_DOWNCAST = 1u << 1,  /* Downcast RGBA32F -> RGBA16F (FP16_SAFE gated). */
	HS_TIER_M3_RESOLUTION_CAP = 1u << 2, /* Optional scale/divisor cap. */
	HS_TIER_M4_SURFACE_DESTROY = 1u << 3 /* Destroy reclaimable GPU surfaces. */
};

typedef struct hs_pressure_config {
	uint64_t budget_bytes;
	uint64_t hard_limit_bytes;
	uint32_t decay_q16;
	uint32_t high_water_q16;
	uint32_t low_water_q16;
	uint32_t jitter_span_q16;
	uint32_t k_ref_epochs;
} hs_pressure_config_t;

typedef struct hs_bus_snapshot {
	uint64_t logical_bytes;
	uint32_t fault_impulse_q16;
	uint32_t droop_q16;
	uint64_t last_frame_ts_ns;
	uint64_t epoch_seq;
	uint64_t reclaim_lease_until_epoch;
	uint64_t reclaim_lease_owner;
	uint64_t last_dt_cadence_ns;
} hs_bus_snapshot_t;

typedef struct hs_ladder_input {
	uint64_t instance_id;
	uint64_t instance_bytes;
	uint32_t current_m_eff_q16;
	uint32_t target_m_eff_q16;
	uint32_t mix_step_down_q16;
	uint32_t mix_step_up_q16;
	uint32_t active_tiers;
	uint32_t allowed_tiers;
	uint32_t contract_flags;
	bool surfaces_allocated;
} hs_ladder_input_t;

typedef struct hs_ladder_decision {
	uint32_t next_m_eff_q16;
	uint32_t next_tiers;
	uint32_t pressure_q16;
	uint32_t effective_high_q16;
	uint32_t effective_low_q16;
	bool under_pressure;
	bool hold_whole_dag;
	bool downcast_fp16;
	bool skipped_fp16_gate;
	bool destroy_surfaces;
	bool acquired_lease;
} hs_ladder_decision_t;

hs_pressure_config_t hs_pressure_default_config(uint64_t budget_bytes);

hs_pressure_bus_t *hs_bus_create(const hs_pressure_config_t *cfg);
void hs_bus_destroy(hs_pressure_bus_t *bus);
void hs_bus_reset(hs_pressure_bus_t *bus);

/* Thread-safe, zero-allocation process-wide shared pressure bus singleton. */
hs_pressure_bus_t *hs_pressure_bus_global(void);

/* Atomic reservation tracking. hs_bus_reserve_sub saturates at 0 (no underflow). */
uint64_t hs_bus_reserve_add(hs_pressure_bus_t *bus, uint64_t bytes);
bool hs_bus_reserve_try_add(hs_pressure_bus_t *bus, uint64_t bytes, uint64_t *new_total_out);
uint64_t hs_bus_reserve_sub(hs_pressure_bus_t *bus, uint64_t bytes);

/* Saturating fault impulse injection and droop update. */
uint32_t hs_bus_inject_fault(hs_pressure_bus_t *bus, uint32_t impulse_q16);
void hs_bus_set_droop(hs_pressure_bus_t *bus, uint32_t droop_q16);

/* Single-shot per-frame tick. Multiple callers with the same (or older)
 * frame_ts_ns will NOT double-decay fault_impulse_q16 or advance epoch_seq.
 * Returns true iff this call executed the tick for frame_ts_ns. */
bool hs_bus_tick_frame(hs_pressure_bus_t *bus, uint64_t frame_ts_ns, uint64_t dt_cadence_ns);

/* Single-actor lock-free reclaim lease (ROOT.A).
 * At most one actor can acquire a lease per k_ref_epochs window. */
bool hs_bus_try_acquire_reclaim_lease(hs_pressure_bus_t *bus, uint64_t instance_id,
				      uint64_t *lease_until_epoch_out);

void hs_bus_snapshot_get(const hs_pressure_bus_t *bus, hs_bus_snapshot_t *out);

/* Evaluate one degradation ladder step combining:
 *  - ROOT.C visual-first invariant (m_eff_q16 == 0 strictly before surface destroy)
 *  - ROOT.A hash-jittered/size-weighted hysteresis + single-actor reclaim lease
 *  - ROOT.A HS_CONTRACT_FP16_SAFE whole-DAG gating
 *  - ROOT.B nested tier masks
 */
hs_ladder_decision_t hs_ladder_step(hs_pressure_bus_t *bus, const hs_ladder_input_t *in);

#ifdef __cplusplus
}
#endif

#endif /* HS_PRESSURE_BUS_H */
