#include "shader/hs_pressure_bus.h"

#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static uint32_t expected_decay(uint32_t v, uint32_t decay_q16, unsigned steps)
{
	for (unsigned i = 0; i < steps; ++i)
		v = (uint32_t)(((uint64_t)v * (uint64_t)decay_q16) >> HS_Q16_SHIFT);
	return v;
}

static void test_single_shot_tick(void)
{
	hs_pressure_config_t cfg = hs_pressure_default_config(UINT64_C(256) * 1024u * 1024u);
	hs_pressure_bus_t *bus = hs_bus_create(&cfg);
	assert(bus != NULL);

	const uint32_t initial = HS_Q16_ONE * 16u;
	assert(hs_bus_inject_fault(bus, initial) == initial);

	const unsigned frames = 6u;
	for (unsigned f = 1u; f <= frames; ++f) {
		const uint64_t ts = (uint64_t)f * UINT64_C(16666667);
		/* First call for frame f ticks; next 3 calls with same ts are no-ops. */
		assert(hs_bus_tick_frame(bus, ts, UINT64_C(16666667)) == true);
		assert(hs_bus_tick_frame(bus, ts, UINT64_C(16666667)) == false);
		assert(hs_bus_tick_frame(bus, ts, UINT64_C(16666667)) == false);
		assert(hs_bus_tick_frame(bus, ts, UINT64_C(16666667)) == false);
		/* Stale timestamp is also ignored. */
		assert(hs_bus_tick_frame(bus, ts - 1u, UINT64_C(16666667)) == false);
	}

	hs_bus_snapshot_t snap;
	hs_bus_snapshot_get(bus, &snap);
	assert(snap.epoch_seq == frames);
	assert(snap.fault_impulse_q16 == expected_decay(initial, cfg.decay_q16, frames));
	/* Verify it is NOT 0.95^(4*frames). */
	assert(snap.fault_impulse_q16 != expected_decay(initial, cfg.decay_q16, frames * 4u));

	hs_bus_destroy(bus);
	puts("  [PASS] c11 single_shot_tick");
}

static void test_saturating_reserve_sub(void)
{
	hs_pressure_config_t cfg = hs_pressure_default_config(UINT64_C(1000));
	hs_pressure_bus_t *bus = hs_bus_create(&cfg);
	assert(bus != NULL);

	assert(hs_bus_reserve_add(bus, 500u) == 500u);
	uint64_t total = 0;
	assert(!hs_bus_reserve_try_add(bus, 600u, &total));
	assert(total == 500u);
	assert(hs_bus_reserve_try_add(bus, 400u, &total));
	assert(total == 900u);

	/* Release more than reserved: must saturate cleanly to 0, never underflow. */
	assert(hs_bus_reserve_sub(bus, 200u) == 700u);
	assert(hs_bus_reserve_sub(bus, 5000u) == 0u);
	assert(hs_bus_reserve_sub(bus, UINT64_MAX) == 0u);

	hs_bus_snapshot_t snap;
	hs_bus_snapshot_get(bus, &snap);
	assert(snap.logical_bytes == 0u);

	hs_bus_destroy(bus);
	puts("  [PASS] c11 saturating_reserve_sub");
}

static void test_visual_first_and_fp16_gate(void)
{
	hs_pressure_config_t cfg = hs_pressure_default_config(UINT64_C(1000));
	hs_pressure_bus_t *bus = hs_bus_create(&cfg);
	assert(bus != NULL);

	/* Push pressure well above high watermark. */
	hs_bus_reserve_add(bus, 1200u);
	assert(hs_bus_tick_frame(bus, 1000u, 16666667u));

	/* Non-FP16-safe whole-DAG pipeline (e.g. Anime4K CNN stages). */
	hs_ladder_input_t in = {0};
	in.instance_id = 0x101u;
	in.instance_bytes = 300u;
	in.current_m_eff_q16 = HS_Q16_ONE;
	in.target_m_eff_q16 = HS_Q16_ONE;
	in.mix_step_down_q16 = HS_Q16_ONE / 2u;
	in.allowed_tiers = HS_TIER_M1_MIX_FADE | HS_TIER_M2_FP16_DOWNCAST | HS_TIER_M4_SURFACE_DESTROY;
	in.contract_flags = HS_CONTRACT_WHOLE_DAG | HS_CONTRACT_RECLAIMABLE; /* no FP16_SAFE */
	in.surfaces_allocated = true;

	/* Step 1: 1.0 -> 0.5, must NOT destroy surfaces or downcast FP16. */
	hs_ladder_decision_t d1 = hs_ladder_step(bus, &in);
	assert(d1.under_pressure);
	assert(d1.hold_whole_dag);
	assert(d1.next_m_eff_q16 == HS_Q16_ONE / 2u);
	assert(!d1.downcast_fp16);
	assert(d1.skipped_fp16_gate);
	assert((d1.next_tiers & HS_TIER_M2_FP16_DOWNCAST) == 0u);
	assert(!d1.destroy_surfaces);

	/* Step 2: 0.5 -> 0.0, still must NOT destroy surfaces on the fading frame. */
	in.current_m_eff_q16 = d1.next_m_eff_q16;
	in.active_tiers = d1.next_tiers;
	hs_ladder_decision_t d2 = hs_ladder_step(bus, &in);
	assert(d2.next_m_eff_q16 == 0u);
	assert(!d2.destroy_surfaces);
	assert(!d2.downcast_fp16);
	assert(d2.skipped_fp16_gate);

	/* Step 3: already at m_eff_q16 == 0, now surface destroy is permitted. */
	in.current_m_eff_q16 = d2.next_m_eff_q16;
	in.active_tiers = d2.next_tiers;
	hs_ladder_decision_t d3 = hs_ladder_step(bus, &in);
	assert(d3.next_m_eff_q16 == 0u);
	assert(d3.destroy_surfaces);
	assert(d3.acquired_lease);
	assert((d3.next_tiers & HS_TIER_M4_SURFACE_DESTROY) != 0u);

	/* Verify FP16-safe pipeline DOES take M2 downcast cleanly. */
	in.contract_flags |= HS_CONTRACT_FP16_SAFE;
	in.surfaces_allocated = false;
	hs_ladder_decision_t d4 = hs_ladder_step(bus, &in);
	assert(d4.downcast_fp16);
	assert(!d4.skipped_fp16_gate);
	assert((d4.next_tiers & HS_TIER_M2_FP16_DOWNCAST) != 0u);

	hs_bus_destroy(bus);
	puts("  [PASS] c11 visual_first_and_fp16_gate");
}

static void test_staggered_jitter_and_reclaim_lease(void)
{
	hs_pressure_config_t cfg = hs_pressure_default_config(UINT64_C(1000));
	cfg.k_ref_epochs = 4u;
	hs_pressure_bus_t *bus = hs_bus_create(&cfg);
	assert(bus != NULL);

	hs_bus_reserve_add(bus, 1200u);
	assert(hs_bus_tick_frame(bus, 1000u, 16666667u));

	const uint64_t ids[4] = {11u, 222u, 3333u, 44444u};
	const uint64_t sizes[4] = {100u, 300u, 500u, 700u};
	uint32_t highs[4] = {0};
	unsigned distinct_highs = 0;
	unsigned leases_in_window = 0;

	for (unsigned i = 0; i < 4u; ++i) {
		hs_ladder_input_t in = {0};
		in.instance_id = ids[i];
		in.instance_bytes = sizes[i];
		in.current_m_eff_q16 = 0u;
		in.target_m_eff_q16 = HS_Q16_ONE;
		in.allowed_tiers = HS_TIER_M1_MIX_FADE | HS_TIER_M4_SURFACE_DESTROY;
		in.contract_flags = HS_CONTRACT_RECLAIMABLE;
		in.surfaces_allocated = true;

		hs_ladder_decision_t d = hs_ladder_step(bus, &in);
		highs[i] = d.effective_high_q16;
		if (d.acquired_lease)
			++leases_in_window;
	}
	assert(leases_in_window == 1u);

	for (unsigned i = 0; i < 4u; ++i) {
		bool unique = true;
		for (unsigned j = 0; j < i; ++j) {
			if (highs[i] == highs[j])
				unique = false;
		}
		if (unique)
			++distinct_highs;
	}
	assert(distinct_highs >= 3u);

	/* Advance 3 epochs (still inside k_ref_epochs=4 window): still locked out. */
	for (uint64_t f = 2u; f <= 4u; ++f) {
		assert(hs_bus_tick_frame(bus, f * 1000u, 16666667u));
		assert(!hs_bus_try_acquire_reclaim_lease(bus, 999u, NULL));
	}

	/* Epoch 5 (delta == k_ref_epochs == 4): next single actor may acquire. */
	assert(hs_bus_tick_frame(bus, 5000u, 16666667u));
	assert(hs_bus_try_acquire_reclaim_lease(bus, 999u, NULL));
	assert(!hs_bus_try_acquire_reclaim_lease(bus, 888u, NULL));

	hs_bus_destroy(bus);
	puts("  [PASS] c11 staggered_jitter_and_reclaim_lease");
}

typedef struct thread_ctx {
	hs_pressure_bus_t *bus;
	_Atomic bool stop;
	_Atomic uint64_t injected_count;
	_Atomic uint64_t lease_wins;
	uint64_t id;
} thread_ctx_t;

static void *fault_injector_worker(void *arg)
{
	thread_ctx_t *ctx = (thread_ctx_t *)arg;
	for (unsigned i = 0; i < 2000u; ++i) {
		hs_bus_inject_fault(ctx->bus, 16u);
		atomic_fetch_add_explicit(&ctx->injected_count, 1u, memory_order_relaxed);
		hs_bus_reserve_add(ctx->bus, 8u);
		hs_bus_reserve_sub(ctx->bus, 8u);
		if (hs_bus_try_acquire_reclaim_lease(ctx->bus, ctx->id, NULL))
			atomic_fetch_add_explicit(&ctx->lease_wins, 1u, memory_order_relaxed);
	}
	return NULL;
}

static void *ticker_worker(void *arg)
{
	thread_ctx_t *ctx = (thread_ctx_t *)arg;
	for (uint64_t f = 1u; f <= 500u; ++f) {
		hs_bus_tick_frame(ctx->bus, f * 1000u, 16666667u);
		/* Duplicate timestamp must stay a safe no-op under contention. */
		hs_bus_tick_frame(ctx->bus, f * 1000u, 16666667u);
		hs_bus_snapshot_t snap;
		hs_bus_snapshot_get(ctx->bus, &snap);
		assert(snap.last_frame_ts_ns >= f * 1000u);
	}
	return NULL;
}

static void test_concurrent_fault_and_tick_tsan(void)
{
	hs_pressure_config_t cfg = hs_pressure_default_config(UINT64_C(4096));
	cfg.decay_q16 = HS_Q16_ONE; /* decay=1.0 so exact total fault sum is preserved! */
	cfg.k_ref_epochs = 2u;
	hs_pressure_bus_t *bus = hs_bus_create(&cfg);
	assert(bus != NULL);

	thread_ctx_t ctxs[5];
	pthread_t threads[5];
	for (unsigned i = 0; i < 5u; ++i) {
		ctxs[i].bus = bus;
		atomic_init(&ctxs[i].stop, false);
		atomic_init(&ctxs[i].injected_count, 0u);
		atomic_init(&ctxs[i].lease_wins, 0u);
		ctxs[i].id = (uint64_t)(i + 1u);
	}

	for (unsigned i = 0; i < 4u; ++i)
		assert(pthread_create(&threads[i], NULL, fault_injector_worker, &ctxs[i]) == 0);
	assert(pthread_create(&threads[4], NULL, ticker_worker, &ctxs[4]) == 0);

	for (unsigned i = 0; i < 5u; ++i)
		assert(pthread_join(threads[i], NULL) == 0);

	hs_bus_snapshot_t snap;
	hs_bus_snapshot_get(bus, &snap);

	uint64_t total_injects = 0;
	uint64_t total_lease_wins = 0;
	for (unsigned i = 0; i < 4u; ++i) {
		total_injects += atomic_load(&ctxs[i].injected_count);
		total_lease_wins += atomic_load(&ctxs[i].lease_wins);
	}
	assert(snap.fault_impulse_q16 == total_injects * 16u);
	assert(snap.logical_bytes == 0u);
	assert(snap.epoch_seq == 500u);
	assert(total_lease_wins >= 1u);
	assert(total_lease_wins <= 251u); /* at most 1 lease per k_ref_epochs=2 window */

	hs_bus_destroy(bus);
	puts("  [PASS] c11 concurrent_fault_and_tick_tsan");
}

int main(void)
{
	puts("Running hs_pressure_bus C11 tests...");
	test_single_shot_tick();
	test_saturating_reserve_sub();
	test_visual_first_and_fp16_gate();
	test_staggered_jitter_and_reclaim_lease();
	test_concurrent_fault_and_tick_tsan();
	puts("HS_PRESSURE_BUS_C11_PASS");
	return 0;
}
