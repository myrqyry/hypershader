#ifndef HS_GRAPH_TARGETS_H
#define HS_GRAPH_TARGETS_H

#include "hs_pressure_bus.h"

/* Graphics-context-owned writers; lock-free diagnostic observations.
 * Logical planned payload, not measured VRAM and not a global cap. */
static atomic_uint_fast64_t graph_reserved_total;
static void graph_publish_reservation(struct hypershader_data *s, uint64_t bytes)
{
	const uint64_t old = atomic_load_explicit(&s->graph_reserved_bytes, memory_order_relaxed);
	if (old == bytes)
		return;
	atomic_store_explicit(&s->graph_reserved_bytes, bytes, memory_order_relaxed);
	hs_pressure_bus_t *bus = hs_pressure_bus_global();
	if (bytes > old) {
		const uint64_t delta = bytes - old;
		atomic_fetch_add_explicit(&graph_reserved_total, delta, memory_order_relaxed);
		hs_bus_reserve_add(bus, delta);
	} else if (old > bytes) {
		const uint64_t delta = old - bytes;
		atomic_fetch_sub_explicit(&graph_reserved_total, delta, memory_order_relaxed);
		hs_bus_reserve_sub(bus, delta);
	}
}


/* Private graph target ownership; caller supplies the instance and graphics context. */
/* Clear all graph histories after resize, shader switch or teardown.
 * Caller must be inside the OBS graphics context. */
static void graph_reset(struct hypershader_data *s)
{
	for (int buffer = 0; buffer < HS_GRAPH_MAX_PASSES; buffer++) {
		for (int frame = 0; frame < 2; frame++) {
			if (s->graph_history[buffer][frame]) {
				gs_texrender_destroy(s->graph_history[buffer][frame]);
				s->graph_history[buffer][frame] = NULL;
			}
		}
	}
	s->graph_baked_slots[0] = s->graph_baked_slots[1] = 0;
	s->graph_write_idx = 0;
	s->graph_frame = 0;
	s->graph_flow_sequence = 0;
	if(s->graph_content_owner)obs_weak_source_release(s->graph_content_owner);
	s->graph_content_owner=NULL;
	s->graph_current_provenance=(struct hs_graph_provenance){0};
	s->graph_previous_provenance=(struct hs_graph_provenance){0};
	s->graph_flow_announced = false;
	s->graph_width = s->graph_height = 0;
	s->graph_valid = false;
	s->graph_transition_has_progress = false;
	s->graph_transition_last_progress = 0.0f;
}

/* Release only the graph's render targets. Shared effect, channels and
 * non-graph assets have independent lifetimes. */
static void graph_release_targets(struct hypershader_data *s)
{
    s->exact_composition.valid=false;
	graph_reset(s);
	gs_texrender_t **targets[] = {&s->feedback_input, &s->output_composite_fx,
				       &s->output_composite_base};
	for (unsigned i = 0; i < 3; i++) {
		if (*targets[i]) {
			gs_texrender_destroy(*targets[i]);
			*targets[i] = NULL;
		}
	}
	graph_publish_reservation(s,0);
}

static enum gs_color_format graph_pass_format(const struct hypershader_data *s,
                                              unsigned pass, enum gs_color_format base)
{
    return s->graph.float32[pass] ? GS_RGBA32F : s->graph.float16[pass] ? GS_RGBA16F : base;
}

static bool graph_prepare(struct hypershader_data *s, uint32_t width, uint32_t height,
                          enum gs_color_format format, bool capture_filter, uint64_t reserved_bytes)
{
	if (s->graph_width != width || s->graph_height != height ||
	    s->graph_format != format) {
		graph_release_targets(s);
		s->graph_width = width;
		s->graph_height = height;
		s->graph_format = format;
	}

	if (capture_filter && !s->feedback_input) {
		s->feedback_input = gs_texrender_create(format, GS_ZS_NONE);
		if (!s->feedback_input)
			goto failed;
	}
	for (int buffer = 0; buffer < (int)s->graph.count; buffer++) {
        if (s->graph.owner[buffer] != (unsigned)buffer)
            continue;
		for (int frame = 0; frame < (s->graph.transient[buffer] ? 1 : 2); frame++) {
			if (!s->graph_history[buffer][frame]) {
				s->graph_history[buffer][frame] =
					gs_texrender_create(graph_pass_format(s, buffer, format), GS_ZS_NONE);
				if (!s->graph_history[buffer][frame])
					goto failed;
			}
		}
	}

	graph_publish_reservation(s,reserved_bytes);
	return true;

failed:
	/* No partially initialized graph may survive a failed allocation. */
	hs_bus_inject_fault(hs_pressure_bus_global(), HS_Q16_ONE / 2u);
	graph_release_targets(s);
	return false;
}

#endif
