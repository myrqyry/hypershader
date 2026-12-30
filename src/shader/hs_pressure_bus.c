#include "hs_pressure_bus.h"

#include <stdatomic.h>
#include <stdlib.h>

struct hs_pressure_bus {
	hs_pressure_config_t cfg;
	_Atomic uint64_t logical_bytes;
	_Atomic uint32_t fault_impulse_q16;
	_Atomic uint32_t droop_q16;
	_Atomic uint64_t last_frame_ts_ns;
	_Atomic uint64_t last_dt_cadence_ns;
	_Atomic uint64_t epoch_seq;
	_Atomic uint64_t reclaim_lease_epoch;
	_Atomic uint64_t reclaim_lease_owner;
};

static uint64_t hs_splitmix64(uint64_t x)
{
	x += UINT64_C(0x9e3779b97f4a7c15);
	x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
	x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
	return x ^ (x >> 31);
}

static uint32_t hs_clamp_u32(uint64_t v, uint32_t lo, uint32_t hi)
{
	if (v < lo)
		return lo;
	if (v > hi)
		return hi;
	return (uint32_t)v;
}

static uint32_t hs_mul_q16_sat(uint32_t a, uint32_t b)
{
	const uint64_t prod = ((uint64_t)a * (uint64_t)b) >> HS_Q16_SHIFT;
	return prod > UINT32_MAX ? UINT32_MAX : (uint32_t)prod;
}

static hs_pressure_config_t hs_sanitize_config(const hs_pressure_config_t *in)
{
	hs_pressure_config_t cfg = in ? *in : hs_pressure_default_config(HS_BUS_DEFAULT_BUDGET_BYTES);
	if (cfg.budget_bytes == 0)
		cfg.budget_bytes = HS_BUS_DEFAULT_BUDGET_BYTES;
	if (cfg.hard_limit_bytes == 0 || cfg.hard_limit_bytes < cfg.budget_bytes)
		cfg.hard_limit_bytes = cfg.budget_bytes;
	if (cfg.decay_q16 == 0 || cfg.decay_q16 > HS_Q16_ONE)
		cfg.decay_q16 = HS_BUS_DECAY_Q16_DEFAULT;
	if (cfg.high_water_q16 == 0)
		cfg.high_water_q16 = HS_BUS_HIGH_WATER_Q16_DEFAULT;
	if (cfg.low_water_q16 >= cfg.high_water_q16) {
		const uint32_t band = HS_Q16_ONE / 10u;
		cfg.low_water_q16 = cfg.high_water_q16 > band ? (cfg.high_water_q16 - band) : 0u;
	}
	if (cfg.k_ref_epochs == 0)
		cfg.k_ref_epochs = HS_BUS_K_REF_EPOCHS_DEFAULT;
	return cfg;
}

hs_pressure_config_t hs_pressure_default_config(uint64_t budget_bytes)
{
	hs_pressure_config_t cfg;
	cfg.budget_bytes = budget_bytes ? budget_bytes : HS_BUS_DEFAULT_BUDGET_BYTES;
	cfg.hard_limit_bytes = cfg.budget_bytes;
	cfg.decay_q16 = HS_BUS_DECAY_Q16_DEFAULT;
	cfg.high_water_q16 = HS_BUS_HIGH_WATER_Q16_DEFAULT;
	cfg.low_water_q16 = HS_BUS_LOW_WATER_Q16_DEFAULT;
	cfg.jitter_span_q16 = HS_BUS_JITTER_SPAN_Q16_DEFAULT;
	cfg.k_ref_epochs = HS_BUS_K_REF_EPOCHS_DEFAULT;
	return cfg;
}

static void hs_bus_init_in_place(hs_pressure_bus_t *bus, const hs_pressure_config_t *cfg)
{
	bus->cfg = hs_sanitize_config(cfg);
	atomic_init(&bus->logical_bytes, 0);
	atomic_init(&bus->fault_impulse_q16, 0);
	atomic_init(&bus->droop_q16, 0);
	atomic_init(&bus->last_frame_ts_ns, 0);
	atomic_init(&bus->last_dt_cadence_ns, 0);
	atomic_init(&bus->epoch_seq, 0);
	atomic_init(&bus->reclaim_lease_epoch, 0);
	atomic_init(&bus->reclaim_lease_owner, 0);
}

static hs_pressure_bus_t g_hs_pressure_bus;
static _Atomic uint32_t g_hs_pressure_bus_state = 0u;

hs_pressure_bus_t *hs_pressure_bus_global(void)
{
	uint32_t state = atomic_load_explicit(&g_hs_pressure_bus_state, memory_order_acquire);
	if (state == 2u)
		return &g_hs_pressure_bus;
	uint32_t expected = 0u;
	if (atomic_compare_exchange_strong_explicit(
		    &g_hs_pressure_bus_state, &expected, 1u,
		    memory_order_acq_rel, memory_order_acquire)) {
		const hs_pressure_config_t cfg =
			hs_pressure_default_config(HS_BUS_DEFAULT_BUDGET_BYTES);
		hs_bus_init_in_place(&g_hs_pressure_bus, &cfg);
		atomic_store_explicit(&g_hs_pressure_bus_state, 2u, memory_order_release);
		return &g_hs_pressure_bus;
	}
	while (atomic_load_explicit(&g_hs_pressure_bus_state, memory_order_acquire) != 2u) {
	}
	return &g_hs_pressure_bus;
}

hs_pressure_bus_t *hs_bus_create(const hs_pressure_config_t *cfg)
{
	hs_pressure_bus_t *bus = (hs_pressure_bus_t *)calloc(1, sizeof(*bus));
	if (!bus)
		return NULL;
	hs_bus_init_in_place(bus, cfg);
	return bus;
}

void hs_bus_destroy(hs_pressure_bus_t *bus)
{
	free(bus);
}

void hs_bus_reset(hs_pressure_bus_t *bus)
{
	if (!bus)
		return;
	atomic_store_explicit(&bus->logical_bytes, 0, memory_order_release);
	atomic_store_explicit(&bus->fault_impulse_q16, 0, memory_order_release);
	atomic_store_explicit(&bus->droop_q16, 0, memory_order_release);
	atomic_store_explicit(&bus->last_frame_ts_ns, 0, memory_order_release);
	atomic_store_explicit(&bus->last_dt_cadence_ns, 0, memory_order_release);
	atomic_store_explicit(&bus->epoch_seq, 0, memory_order_release);
	atomic_store_explicit(&bus->reclaim_lease_epoch, 0, memory_order_release);
	atomic_store_explicit(&bus->reclaim_lease_owner, 0, memory_order_release);
}

uint64_t hs_bus_reserve_add(hs_pressure_bus_t *bus, uint64_t bytes)
{
	if (!bus)
		return 0;
	uint64_t cur = atomic_load_explicit(&bus->logical_bytes, memory_order_acquire);
	for (;;) {
		const uint64_t next = (bytes > UINT64_MAX - cur) ? UINT64_MAX : (cur + bytes);
		if (atomic_compare_exchange_weak_explicit(
			    &bus->logical_bytes, &cur, next, memory_order_acq_rel,
			    memory_order_acquire))
			return next;
	}
}

bool hs_bus_reserve_try_add(hs_pressure_bus_t *bus, uint64_t bytes, uint64_t *new_total_out)
{
	if (!bus)
		return false;
	const uint64_t limit = bus->cfg.hard_limit_bytes;
	uint64_t cur = atomic_load_explicit(&bus->logical_bytes, memory_order_acquire);
	for (;;) {
		if (cur > limit || bytes > limit - cur) {
			if (new_total_out)
				*new_total_out = cur;
			return false;
		}
		const uint64_t next = cur + bytes;
		if (atomic_compare_exchange_weak_explicit(
			    &bus->logical_bytes, &cur, next, memory_order_acq_rel,
			    memory_order_acquire)) {
			if (new_total_out)
				*new_total_out = next;
			return true;
		}
	}
}

uint64_t hs_bus_reserve_sub(hs_pressure_bus_t *bus, uint64_t bytes)
{
	if (!bus)
		return 0;
	uint64_t cur = atomic_load_explicit(&bus->logical_bytes, memory_order_acquire);
	for (;;) {
		const uint64_t next = (bytes >= cur) ? 0 : (cur - bytes);
		if (atomic_compare_exchange_weak_explicit(
			    &bus->logical_bytes, &cur, next, memory_order_acq_rel,
			    memory_order_acquire))
			return next;
	}
}

uint32_t hs_bus_inject_fault(hs_pressure_bus_t *bus, uint32_t impulse_q16)
{
	if (!bus)
		return 0;
	uint32_t cur = atomic_load_explicit(&bus->fault_impulse_q16, memory_order_acquire);
	for (;;) {
		const uint64_t sum = (uint64_t)cur + (uint64_t)impulse_q16;
		const uint32_t next = sum > UINT32_MAX ? UINT32_MAX : (uint32_t)sum;
		if (atomic_compare_exchange_weak_explicit(
			    &bus->fault_impulse_q16, &cur, next, memory_order_acq_rel,
			    memory_order_acquire))
			return next;
	}
}

void hs_bus_set_droop(hs_pressure_bus_t *bus, uint32_t droop_q16)
{
	if (!bus)
		return;
	atomic_store_explicit(&bus->droop_q16, droop_q16, memory_order_release);
}

bool hs_bus_tick_frame(hs_pressure_bus_t *bus, uint64_t frame_ts_ns, uint64_t dt_cadence_ns)
{
	if (!bus || frame_ts_ns == 0)
		return false;

	uint64_t last_ts = atomic_load_explicit(&bus->last_frame_ts_ns, memory_order_acquire);
	for (;;) {
		if (frame_ts_ns <= last_ts)
			return false;
		if (atomic_compare_exchange_weak_explicit(
			    &bus->last_frame_ts_ns, &last_ts, frame_ts_ns,
			    memory_order_acq_rel, memory_order_acquire))
			break;
	}

	atomic_store_explicit(&bus->last_dt_cadence_ns, dt_cadence_ns, memory_order_release);

	/* Lost-update-safe CAS decay of fault_impulse_q16. */
	const uint32_t decay = bus->cfg.decay_q16;
	uint32_t cur_fault = atomic_load_explicit(&bus->fault_impulse_q16, memory_order_acquire);
	for (;;) {
		const uint32_t next_fault = hs_mul_q16_sat(cur_fault, decay);
		if (atomic_compare_exchange_weak_explicit(
			    &bus->fault_impulse_q16, &cur_fault, next_fault,
			    memory_order_acq_rel, memory_order_acquire))
			break;
	}

	atomic_fetch_add_explicit(&bus->epoch_seq, 1, memory_order_acq_rel);
	return true;
}

bool hs_bus_try_acquire_reclaim_lease(hs_pressure_bus_t *bus, uint64_t instance_id,
				      uint64_t *lease_until_epoch_out)
{
	if (!bus)
		return false;
	const uint64_t epoch = atomic_load_explicit(&bus->epoch_seq, memory_order_acquire);
	const uint64_t k_ref = (uint64_t)bus->cfg.k_ref_epochs;
	uint64_t cur_until = atomic_load_explicit(&bus->reclaim_lease_epoch, memory_order_acquire);
	for (;;) {
		if (epoch < cur_until) {
			if (lease_until_epoch_out)
				*lease_until_epoch_out = cur_until;
			return false;
		}
		const uint64_t new_until = (k_ref > UINT64_MAX - epoch) ? UINT64_MAX : (epoch + k_ref);
		if (atomic_compare_exchange_weak_explicit(
			    &bus->reclaim_lease_epoch, &cur_until, new_until,
			    memory_order_acq_rel, memory_order_acquire)) {
			atomic_store_explicit(&bus->reclaim_lease_owner, instance_id,
					      memory_order_release);
			if (lease_until_epoch_out)
				*lease_until_epoch_out = new_until;
			return true;
		}
	}
}

void hs_bus_snapshot_get(const hs_pressure_bus_t *bus, hs_bus_snapshot_t *out)
{
	if (!out)
		return;
	if (!bus) {
		*out = (hs_bus_snapshot_t){0};
		return;
	}
	out->logical_bytes = atomic_load_explicit(&bus->logical_bytes, memory_order_acquire);
	out->fault_impulse_q16 = atomic_load_explicit(&bus->fault_impulse_q16, memory_order_acquire);
	out->droop_q16 = atomic_load_explicit(&bus->droop_q16, memory_order_acquire);
	out->last_frame_ts_ns = atomic_load_explicit(&bus->last_frame_ts_ns, memory_order_acquire);
	out->last_dt_cadence_ns = atomic_load_explicit(&bus->last_dt_cadence_ns, memory_order_acquire);
	out->epoch_seq = atomic_load_explicit(&bus->epoch_seq, memory_order_acquire);
	out->reclaim_lease_until_epoch =
		atomic_load_explicit(&bus->reclaim_lease_epoch, memory_order_acquire);
	out->reclaim_lease_owner =
		atomic_load_explicit(&bus->reclaim_lease_owner, memory_order_acquire);
}

static uint32_t hs_compute_pressure_q16(const hs_pressure_bus_t *bus, const hs_bus_snapshot_t *snap)
{
	const uint64_t budget = bus->cfg.budget_bytes;
	uint64_t byte_ratio_q16 = 0;
	if (snap->logical_bytes >= budget * 2u) {
		byte_ratio_q16 = (uint64_t)HS_Q16_ONE * 2u;
	} else {
		const uint64_t whole = snap->logical_bytes / budget;
		const uint64_t rem = snap->logical_bytes % budget;
		byte_ratio_q16 = (whole << HS_Q16_SHIFT) + ((rem << HS_Q16_SHIFT) / budget);
	}
	const uint64_t total = byte_ratio_q16 + snap->fault_impulse_q16 + snap->droop_q16;
	return total > UINT32_MAX ? UINT32_MAX : (uint32_t)total;
}

hs_ladder_decision_t hs_ladder_step(hs_pressure_bus_t *bus, const hs_ladder_input_t *in)
{
	hs_ladder_decision_t out = {0};
	if (!bus || !in)
		return out;

	hs_bus_snapshot_t snap;
	hs_bus_snapshot_get(bus, &snap);

	const uint32_t target_mix = hs_clamp_u32(in->target_m_eff_q16, 0u, HS_Q16_ONE);
	const uint32_t cur_mix = hs_clamp_u32(in->current_m_eff_q16, 0u, HS_Q16_ONE);
	const uint32_t step_down = in->mix_step_down_q16 ? in->mix_step_down_q16 : (HS_Q16_ONE / 4u);
	const uint32_t step_up = in->mix_step_up_q16 ? in->mix_step_up_q16 : (HS_Q16_ONE / 8u);

	const uint32_t pressure_q16 = hs_compute_pressure_q16(bus, &snap);
	out.pressure_q16 = pressure_q16;

	/* Hash-jittered + size-weighted hysteresis thresholds (ROOT.A). */
	const uint64_t h = hs_splitmix64(in->instance_id);
	const uint32_t span = bus->cfg.jitter_span_q16;
	const uint32_t jitter_q16 = span ? (uint32_t)(h % (uint64_t)(span + 1u)) : 0u;

	const uint64_t budget = bus->cfg.budget_bytes;
	uint64_t size_ratio_q16 = 0;
	if (in->instance_bytes >= budget) {
		size_ratio_q16 = HS_Q16_ONE;
	} else {
		size_ratio_q16 = (in->instance_bytes << HS_Q16_SHIFT) / budget;
	}
	const uint32_t size_bias_q16 = (uint32_t)((size_ratio_q16 * (span / 2u)) >> HS_Q16_SHIFT);

	const uint64_t raw_high = (uint64_t)bus->cfg.high_water_q16 + jitter_q16;
	const uint32_t eff_high = raw_high > size_bias_q16
					  ? hs_clamp_u32(raw_high - size_bias_q16, HS_Q16_ONE / 4u,
							 HS_Q16_ONE * 2u)
					  : (HS_Q16_ONE / 4u);
	const uint32_t min_band = HS_Q16_ONE / 20u;
	const uint64_t raw_low = (uint64_t)bus->cfg.low_water_q16 + jitter_q16;
	const uint32_t eff_low = (raw_low + min_band <= eff_high)
					 ? (uint32_t)raw_low
					 : (eff_high > min_band ? eff_high - min_band : 0u);

	out.effective_high_q16 = eff_high;
	out.effective_low_q16 = eff_low;

	const bool already_shedding = (in->active_tiers != HS_TIER_M0_FULL) || (cur_mix < target_mix);
	const bool under_pressure = already_shedding ? (pressure_q16 > eff_low)
						     : (pressure_q16 >= eff_high);
	out.under_pressure = under_pressure;

	if ((in->contract_flags & HS_CONTRACT_WHOLE_DAG) != 0u)
		out.hold_whole_dag = true;

	uint32_t next_mix = cur_mix;
	uint32_t next_tiers = HS_TIER_M0_FULL;

	if (under_pressure) {
		/* M1: Visual-first mix fade (ROOT.C). */
		if (cur_mix > step_down)
			next_mix = cur_mix - step_down;
		else
			next_mix = 0u;

		if (next_mix < target_mix)
			next_tiers |= HS_TIER_M1_MIX_FADE;

		/* M2: Whole-DAG FP16 downcast gated strictly by HS_CONTRACT_FP16_SAFE (ROOT.A). */
		if ((in->allowed_tiers & HS_TIER_M2_FP16_DOWNCAST) != 0u) {
			if ((in->contract_flags & HS_CONTRACT_FP16_SAFE) != 0u) {
				next_tiers |= HS_TIER_M2_FP16_DOWNCAST;
				out.downcast_fp16 = true;
			} else {
				out.skipped_fp16_gate = true;
			}
		}

		/* M3: Optional resolution cap if allowed. */
		if ((in->allowed_tiers & HS_TIER_M3_RESOLUTION_CAP) != 0u && next_mix == 0u) {
			next_tiers |= HS_TIER_M3_RESOLUTION_CAP;
		}

		/* M4: Surface destroy strictly after m_eff_q16 has reached 0 AND stayed 0,
		 * gated by single-actor reclaim_lease_epoch (ROOT.A + ROOT.C). */
		if (cur_mix == 0u && next_mix == 0u && in->surfaces_allocated &&
		    (in->allowed_tiers & HS_TIER_M4_SURFACE_DESTROY) != 0u &&
		    (in->contract_flags & HS_CONTRACT_RECLAIMABLE) != 0u) {
			if (hs_bus_try_acquire_reclaim_lease(bus, in->instance_id, NULL)) {
				next_tiers |= HS_TIER_M4_SURFACE_DESTROY;
				out.destroy_surfaces = true;
				out.acquired_lease = true;
			}
		}
	} else {
		/* Recover smoothly toward target_mix when below low watermark. */
		if (cur_mix < target_mix) {
			const uint32_t room = target_mix - cur_mix;
			next_mix = (room > step_up) ? (cur_mix + step_up) : target_mix;
		} else {
			next_mix = target_mix;
		}
		if (next_mix < target_mix)
			next_tiers |= HS_TIER_M1_MIX_FADE;
	}

	out.next_m_eff_q16 = next_mix;
	out.next_tiers = next_tiers;
	return out;
}
