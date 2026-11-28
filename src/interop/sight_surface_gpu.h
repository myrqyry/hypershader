#pragma once
#include "sight_surface.h"
#include <graphics/graphics.h>
#include <util/bmem.h>
/* Graphics-owner only. CPU reference kernel remains in sight_surface.h
 * for parity tests; no production CPU displacement field or GPU readback. */
struct hs_surface_gpu {
    gs_effect_t *effect;
    gs_texrender_t *history[2];
    gs_texture_t *depth[2];
    struct hs_surface_depth last_depth;
    uint64_t sequence;
    uint32_t width,height;
    unsigned index;
    bool compile_attempted;
};
static inline void hs_surface_gpu_reset(struct hs_surface_gpu *g){
    g->sequence=0;g->last_depth.sequence=0;
}
static inline gs_texture_t *hs_surface_gpu_texture(const struct hs_surface_gpu *g){
    return g->sequence&&g->history[g->index]?gs_texrender_get_texture(g->history[g->index]):NULL;
}
static inline void hs_surface_gpu_free(struct hs_surface_gpu *g){
    for(unsigned i=0;i<2;i++){
        if(g->history[i])gs_texrender_destroy(g->history[i]);
        if(g->depth[i])gs_texture_destroy(g->depth[i]);
    }
    if(g->effect)gs_effect_destroy(g->effect);
    memset(g,0,sizeof(*g));
}
static inline bool hs_surface_gpu_update(struct hs_surface_gpu *g,const char *path,gs_texture_t *flow,
    const sight_flow_v1 *f,uint64_t predecessor,const struct hs_surface_depth *depth){
    if(!flow||!f||!f->sequence)return false;
    if(g->sequence==f->sequence&&g->width==f->source_width&&g->height==f->source_height)
        return hs_surface_gpu_texture(g)!=NULL;
    if(!g->effect&&!g->compile_attempted){
        g->compile_attempted=true;
        char *error=NULL;
        if(path)g->effect=gs_effect_create_from_file(path,&error);
        if(!g->effect)blog(LOG_WARNING,"[hypershader] Surface advection shader unavailable: %s",error?error:"missing resource");
        bfree(error);
    }
    if(!g->effect)return false;
    for(unsigned i=0;i<2;i++)if(!g->history[i])g->history[i]=gs_texrender_create(GS_RGBA32F,GS_ZS_NONE);
    if(!g->history[0]||!g->history[1])return false;
    gs_texture_t *prior=hs_surface_gpu_texture(g);
    const bool chain=prior&&predecessor==g->sequence&&f->sequence>g->sequence&&
        g->width==f->source_width&&g->height==f->source_height;
    const bool have_depth=depth&&depth->sequence&&depth->width==f->source_width&&depth->height==f->source_height;
    const bool compare=chain&&have_depth&&g->last_depth.sequence&&depth->sequence!=g->last_depth.sequence&&
        g->last_depth.width==depth->width&&g->last_depth.height==depth->height;
    if(compare){
        for(unsigned i=0;i<2;i++)if(!g->depth[i])g->depth[i]=gs_texture_create(SIGHT_FLOW_WIDTH,SIGHT_FLOW_HEIGHT,GS_R8,1,NULL,GS_DYNAMIC);
        if(!g->depth[0]||!g->depth[1])return false;
        gs_texture_set_image(g->depth[0],depth->cells,SIGHT_FLOW_WIDTH,false);
        gs_texture_set_image(g->depth[1],g->last_depth.cells,SIGHT_FLOW_WIDTH,false);
    }
    unsigned write=1-g->index;
    gs_texrender_t *target=g->history[write];
    gs_texrender_reset(target);
    if(!gs_texrender_begin(target,SIGHT_FLOW_WIDTH,SIGHT_FLOW_HEIGHT))return false;
    gs_projection_push();gs_matrix_push();gs_matrix_identity();
    gs_ortho(0,(float)SIGHT_FLOW_WIDTH,0,(float)SIGHT_FLOW_HEIGHT,-100,100);
    gs_blend_state_push();gs_enable_blending(false);
    enum gs_cull_mode cull=gs_get_cull_mode();gs_set_cull_mode(GS_NEITHER);
    gs_effect_set_texture(gs_effect_get_param_by_name(g->effect,"flowImage"),flow);
    gs_effect_set_texture(gs_effect_get_param_by_name(g->effect,"previousField"),chain?prior:flow);
    gs_effect_set_texture(gs_effect_get_param_by_name(g->effect,"currentDepth"),compare?g->depth[0]:flow);
    gs_effect_set_texture(gs_effect_get_param_by_name(g->effect,"previousDepth"),compare?g->depth[1]:flow);
    gs_effect_set_bool(gs_effect_get_param_by_name(g->effect,"chain"),chain);
    gs_effect_set_bool(gs_effect_get_param_by_name(g->effect,"compareDepth"),compare);
    bool drawn=false;
    while(gs_effect_loop(g->effect,"Draw")){gs_draw_sprite(flow,0,SIGHT_FLOW_WIDTH,SIGHT_FLOW_HEIGHT);drawn=true;}
    gs_set_cull_mode(cull);gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
    if(!drawn||!gs_texrender_get_texture(target))return false;
    g->index=write;g->sequence=f->sequence;g->width=f->source_width;g->height=f->source_height;
    if(have_depth)g->last_depth=*depth;else g->last_depth.sequence=0;
    return true;
}
