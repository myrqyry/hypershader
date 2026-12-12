/* Exercise production target ownership with deterministic allocation failure. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include "shader/graph-budget.h"

enum gs_color_format { GS_RGBA, GS_RGBA16F, GS_RGBA32F };
enum { GS_ZS_NONE };
typedef struct { enum gs_color_format format; } gs_texrender_t;
static unsigned calls, live, fail_at;
static gs_texrender_t *gs_texrender_create(enum gs_color_format f, int z)
{
    (void)z;
    if (++calls == fail_at) return NULL;
    gs_texrender_t *p = malloc(sizeof(*p));
    assert(p); p->format = f; ++live; return p;
}
static void gs_texrender_destroy(gs_texrender_t *p)
{
    assert(p && live); --live; free(p);
}
struct hs_graph_provenance { uint64_t render_video_frame; };
typedef struct { unsigned refs; } obs_weak_source_t;
static void obs_weak_source_release(obs_weak_source_t *p){assert(p->refs);--p->refs;}
struct hypershader_data {
    gs_texrender_t *graph_history[HS_GRAPH_MAX_PASSES][2];
    gs_texrender_t *feedback_input, *output_composite_fx, *output_composite_base;
    unsigned graph_baked_slots[2], graph_write_idx, graph_frame;
    uint64_t graph_flow_sequence;
    struct hs_graph_provenance graph_current_provenance,graph_previous_provenance;
    obs_weak_source_t *graph_content_owner;
    bool graph_flow_announced, graph_valid, graph_transition_has_progress;
    float graph_transition_last_progress;
    atomic_uint_fast64_t graph_reserved_bytes;
    struct { bool valid; } exact_composition;
    uint32_t graph_width, graph_height;
    enum gs_color_format graph_format;
    struct { unsigned count; bool float16[HS_GRAPH_MAX_PASSES], float32[HS_GRAPH_MAX_PASSES], transient[HS_GRAPH_MAX_PASSES]; unsigned owner[HS_GRAPH_MAX_PASSES]; } graph;
};
#include "shader/graph-targets.h"

static void empty(const struct hypershader_data *s)
{
    assert(atomic_load(&s->graph_reserved_bytes) == 0 && atomic_load(&graph_reserved_total) == 0);
    assert(live == 0 && !s->feedback_input && !s->output_composite_fx && !s->output_composite_base);
    assert(!s->graph_content_owner&&!s->graph_current_provenance.render_video_frame&&!s->graph_previous_provenance.render_video_frame);
    assert(!s->graph_width && !s->graph_height && !s->graph_valid && !s->graph_frame);
    assert(!s->graph_transition_has_progress && s->graph_transition_last_progress == 0.0f);
    for (unsigned i=0; i<HS_GRAPH_MAX_PASSES; ++i)
        assert(!s->graph_history[i][0] && !s->graph_history[i][1]);
}

int main(void)
{
    for (unsigned capture=0; capture<=1; ++capture) {
        unsigned total=6+capture;
        for (unsigned failure=1; failure<=total; ++failure) {
            struct hypershader_data s={0}; s.graph.count=3; s.graph.owner[1]=1; s.graph.owner[2]=2; s.graph.float16[1]=true; s.graph.float32[2]=true;
            calls=0; fail_at=failure;
            assert(!graph_prepare(&s,160,96,GS_RGBA,capture,123456));
            empty(&s);
            assert(calls==failure);
            calls=0; fail_at=0;
            assert(graph_prepare(&s,160,96,GS_RGBA,capture,123456));
            assert(live==total && calls==total);
            assert(atomic_load(&s.graph_reserved_bytes)==123456 && atomic_load(&graph_reserved_total)==123456);
            assert(s.graph_history[1][0]->format==GS_RGBA16F);
            assert(s.graph_history[0][0]->format==GS_RGBA);
            assert(s.graph_history[2][0]->format==GS_RGBA32F);
            obs_weak_source_t owner={1};s.graph_content_owner=&owner;
            s.graph_current_provenance.render_video_frame=3;s.graph_previous_provenance.render_video_frame=2;
            s.graph_valid=true; s.graph_frame=7; s.graph_transition_has_progress=true; s.graph_transition_last_progress=.5f;
            assert(graph_prepare(&s,160,96,GS_RGBA,capture,123456));
            assert(calls==total && s.graph_frame==7);
            assert(atomic_load(&graph_reserved_total)==123456);
            calls=0; fail_at=total;
            assert(!graph_prepare(&s,320,192,GS_RGBA,capture,654321));
            empty(&s);assert(owner.refs==0);
            graph_release_targets(&s); empty(&s);
        }
    }
    for (unsigned failure=1; failure<=5; ++failure) {
        struct hypershader_data s={0};
        s.graph.count=4;
        s.graph.owner[1]=1; s.graph.owner[2]=2; s.graph.owner[3]=1;
        s.graph.transient[1]=s.graph.transient[2]=s.graph.transient[3]=true;
        calls=0; fail_at=failure;
        assert(!graph_prepare(&s,160,96,GS_RGBA,true,123456)); empty(&s);
        calls=0; fail_at=0;
        assert(graph_prepare(&s,160,96,GS_RGBA,true,123456));
        assert(calls==5 && live==5);
        assert(!s.graph_history[1][1] && !s.graph_history[2][1]);
        assert(!s.graph_history[3][0] && !s.graph_history[3][1]);
        graph_release_targets(&s); empty(&s);
    }
    puts("GRAPH_TARGET_ROLLBACK_PASS");
}
