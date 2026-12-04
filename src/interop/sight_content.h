#pragma once
#include <obs.h>
#include <graphics/graphics.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* Optional Renderloom v1 provider ABI; no link dependency. */
struct hs_revision_provider_v1 {
    uint32_t size,abi;
    void *context;
    int (*read)(void *,uint64_t *,uint64_t *);
};
#include "content_revision.h"
#include "sight_depth_v1.h"
#include "sight_flow_v1.h"

/* All references are owned for the duration of a capture. Only the
 * explicitly cooperating direct depth / depth -> motion paths qualify. */
struct hs_content_path {
    obs_source_t *root,*depth,*flow;
    uint64_t depth_policy,flow_policy;
    struct hs_content_revision revision;
};
static inline void hs_content_path_release(struct hs_content_path *p)
{
    if(p->flow)obs_source_release(p->flow);
    if(p->depth)obs_source_release(p->depth);
    if(p->root)obs_source_release(p->root);
    memset(p,0,sizeof(*p));
}
static inline uint64_t hs_content_path_policy(obs_source_t *source,const char *proc)
{
    uint8_t storage[128];calldata_t a;calldata_init_fixed(&a,storage,sizeof(storage));
    if(!source||!obs_source_enabled(source)||obs_source_removed(source)||
       !proc_handler_call(obs_source_get_proc_handler(source),proc,&a)||!calldata_bool(&a,"passthrough"))return 0;
    long long v=calldata_int(&a,"policy");return v>0?(uint64_t)v:0;
}
static inline struct hs_content_path hs_content_path_read(obs_source_t *consumer,obs_source_t *expected_target,uint32_t w,uint32_t h)
{
    struct hs_content_path p={0};
    if(!gs_get_context()||gs_get_effect()||gs_get_color_space()!=GS_CS_SRGB)return p;
    p.root=obs_source_get_ref(obs_filter_get_parent(consumer));
    obs_source_t *node=obs_filter_get_target(consumer);
    if(!p.root||!node||node!=expected_target||!obs_source_enabled(p.root)||obs_source_removed(p.root)||
       obs_source_get_base_width(p.root)!=w||obs_source_get_base_height(p.root)!=h)goto fail;
    if(node!=p.root&&!strcmp(obs_source_get_id(node),"lll.sight.spatial_motion_filter")&&obs_filter_get_parent(node)==p.root){
        p.flow=obs_source_get_ref(node);
        p.flow_policy=hs_content_path_policy(p.flow,"sight_flow_analysis_path_v1");
        if(!p.flow_policy)goto fail;
        node=obs_filter_get_target(p.flow);
    }
    if(node&&node!=p.root&&!strcmp(obs_source_get_id(node),"lll.sight.depth_filter")&&obs_filter_get_parent(node)==p.root){
        p.depth=obs_source_get_ref(node);
        p.depth_policy=hs_content_path_policy(p.depth,"sight_depth_analysis_path_v1");
        if(!p.depth_policy)goto fail;
        node=obs_filter_get_target(p.depth);
    }
    if(node!=p.root)goto fail;
    struct hs_revision_provider_v1 provider={.size=sizeof(provider),.abi=1};
    uint8_t storage[128];calldata_t args;calldata_init_fixed(&args,storage,sizeof(storage));
    calldata_set_ptr(&args,"provider",&provider);
    if(!proc_handler_call(obs_source_get_proc_handler(p.root),"renderloom_revision_provider_v1",&args)||
       provider.size!=sizeof(provider)||provider.abi!=1||!provider.read||
       provider.read(provider.context,&p.revision.generation,&p.revision.revision)!=1||
       !hs_content_valid(p.revision))goto fail;
    return p;
fail:
    hs_content_path_release(&p);return p;
}
static inline bool hs_content_path_equal(const struct hs_content_path *a,const struct hs_content_path *b)
{
    return a->root&&a->root==b->root&&a->depth==b->depth&&a->flow==b->flow&&
        a->depth_policy==b->depth_policy&&a->flow_policy==b->flow_policy&&
        hs_content_equal(a->revision,b->revision);
}
static inline struct hs_content_revision hs_content_fields(calldata_t *a,const char *match,const char *generation,const char *revision)
{
    long long g=calldata_int(a,generation),r=calldata_int(a,revision);
    return calldata_bool(a,match)&&g>0&&r>0?
        (struct hs_content_revision){(uint64_t)g,(uint64_t)r}:(struct hs_content_revision){0};
}
/* Query only on a certified path. Match the exact bound sequence; a newer
 * publication is never evidence for a previously uploaded texture. */
static inline struct hs_content_revision hs_content_depth(const struct hs_content_path *p,uint64_t sequence,bool borrowed)
{
    struct hs_content_revision r={0};
    if(!p->root||!p->depth||!sequence)return r;
    calldata_t a;calldata_init(&a);calldata_set_ptr(&a,"expected_source",p->root);
    sight_depth_v1 snap;
    bool called;
    if(borrowed){
        calldata_set_int(&a,"sequence",(long long)sequence);
        called=proc_handler_call(obs_source_get_proc_handler(p->depth),"sight_depth_gpu_identity_v1",&a);
    }else{
        snap.abi_version=SIGHT_DEPTH_ABI_V1;snap.struct_size=sizeof(snap);snap.sequence=0;
        calldata_set_ptr(&a,"snapshot",&snap);calldata_set_int(&a,"known_sequence",(long long)sequence);
        calldata_set_int(&a,"max_age_ms",1500);
        called=proc_handler_call(obs_source_get_proc_handler(p->depth),"sight_depth_identity_v1",&a)&&snap.sequence==sequence;
    }
    if(called&&calldata_bool(&a,"available")&&calldata_bool(&a,"certified"))
        r=hs_content_fields(&a,"source_matches","content_generation","content_revision");
    calldata_free(&a);return r;
}
static inline void hs_content_flow(const struct hs_content_path *p,uint64_t sequence,
    struct hs_content_revision *current,struct hs_content_revision *previous)
{
    if(!p->root||!p->flow||!sequence)return;
    sight_flow_v1 snap={0};snap.abi_version=SIGHT_FLOW_ABI_V1;snap.struct_size=sizeof(snap);
    calldata_t a;calldata_init(&a);calldata_set_ptr(&a,"expected_source",p->root);
    calldata_set_ptr(&a,"snapshot",&snap);calldata_set_int(&a,"max_age_ms",500);
    if(proc_handler_call(obs_source_get_proc_handler(p->flow),"sight_flow_identity_v1",&a)&&
       calldata_bool(&a,"available")&&snap.sequence==sequence){
        *current=hs_content_fields(&a,"source_matches","content_generation","content_revision");
        *previous=hs_content_fields(&a,"previous_source_matches","previous_content_generation","previous_content_revision");
        if(calldata_int(&a,"capture_binding")!=calldata_int(&a,"previous_capture_binding"))
            *previous=(struct hs_content_revision){0};
    }
    calldata_free(&a);
}
