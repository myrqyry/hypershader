#include "shader/hs_pressure_bus.h"

#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

int main()
{
	std::puts("Running hs_pressure_bus C++17 ABI tests...");

	hs_pressure_config_t cfg = hs_pressure_default_config(UINT64_C(256) * 1024u * 1024u);
	cfg.k_ref_epochs = 4u;
	hs_pressure_bus_t *bus = hs_bus_create(&cfg);
	assert(bus != nullptr);

	/* Single-shot tick from 4 concurrent C++17 threads on same frame_ts_ns. */
	const uint32_t initial_fault = HS_Q16_ONE * 8u;
	assert(hs_bus_inject_fault(bus, initial_fault) == initial_fault);

	std::atomic<int> tick_winners{0};
	{
		std::vector<std::thread> workers;
		for (int i = 0; i < 4; ++i) {
			workers.emplace_back([&]() {
				if (hs_bus_tick_frame(bus, UINT64_C(16666667), UINT64_C(16666667)))
					tick_winners.fetch_add(1, std::memory_order_relaxed);
			});
		}
		for (auto &t : workers)
			t.join();
	}
	assert(tick_winners.load() == 1);

	hs_bus_snapshot_t snap{};
	hs_bus_snapshot_get(bus, &snap);
	assert(snap.epoch_seq == 1u);
	const uint32_t expected_once =
		static_cast<uint32_t>((static_cast<uint64_t>(initial_fault) * cfg.decay_q16) >> HS_Q16_SHIFT);
	assert(snap.fault_impulse_q16 == expected_once);

	/* Visual-first & FP16 gate check from C++17 caller. */
	assert(hs_bus_reserve_add(bus, cfg.budget_bytes + 1u) == cfg.budget_bytes + 1u);
	assert(hs_bus_reserve_sub(bus, cfg.budget_bytes * 4u) == 0u); /* saturate */
	assert(hs_bus_reserve_add(bus, cfg.budget_bytes + 1u) == cfg.budget_bytes + 1u);

	hs_ladder_input_t in{};
	in.instance_id = 0xC0FFEEu;
	in.instance_bytes = UINT64_C(32) * 1024u * 1024u;
	in.current_m_eff_q16 = HS_Q16_ONE;
	in.target_m_eff_q16 = HS_Q16_ONE;
	in.mix_step_down_q16 = HS_Q16_ONE;
	in.allowed_tiers = HS_TIER_M1_MIX_FADE | HS_TIER_M2_FP16_DOWNCAST | HS_TIER_M4_SURFACE_DESTROY;
	in.contract_flags = HS_CONTRACT_WHOLE_DAG | HS_CONTRACT_RECLAIMABLE;
	in.surfaces_allocated = true;

	hs_ladder_decision_t d1 = hs_ladder_step(bus, &in);
	assert(d1.next_m_eff_q16 == 0u);
	assert(!d1.destroy_surfaces); /* strictly after m_eff == 0 frame */
	assert(d1.skipped_fp16_gate);
	assert(!d1.downcast_fp16);
	assert(d1.hold_whole_dag);

	in.current_m_eff_q16 = 0u;
	in.active_tiers = d1.next_tiers;
	in.contract_flags |= HS_CONTRACT_FP16_SAFE;
	hs_ladder_decision_t d2 = hs_ladder_step(bus, &in);
	assert(d2.destroy_surfaces);
	assert(d2.acquired_lease);
	assert(d2.downcast_fp16);
	assert(!d2.skipped_fp16_gate);

	hs_bus_destroy(bus);
	std::puts("HS_PRESSURE_BUS_CPP17_PASS");
	return 0;
}
