#pragma once
#include <obs.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "data_driver.h"
#include "music-intent-v1.h"
#include "formula_cache.h"
#define HS_MOD_INTENT_FIRST 11
#define HS_MOD_INTENT_LAST (HS_MOD_INTENT_FIRST+SYNAPSE_MUSIC_INTENT_FIELDS-1)
#define HS_MOD_FORMULA (HS_MOD_INTENT_LAST+1)

// The legacy scalar fields are always the first route. Extra routes share
// its shader identity; an older client setting the primary driver Off
// disables the entire matrix. At most one driver per bounded float.
#define HS_MOD_MAX_ROUTES HS_DATA_MAX_REQUESTS
typedef struct hs_mod_route {
    char param[256],uuid[37],formula[HS_FORMULA_LENGTH+1];
    int driver,age;
    double depth,hz;
} hs_mod_route;
typedef struct hs_mod_matrix {
    size_t count;
    hs_mod_route routes[HS_MOD_MAX_ROUTES];
} hs_mod_matrix;
static inline int hs_mod_find(const hs_mod_matrix *m,const char *param){
    for(size_t i=0;i<m->count;++i)if(!strcmp(m->routes[i].param,param))return (int)i;
    return -1;
}
static inline bool hs_mod_upsert(hs_mod_matrix *m,const hs_mod_route *r){
    if(!r->param[0]||r->driver<1||r->driver>HS_MOD_FORMULA)return false;
    int i=hs_mod_find(m,r->param);
    if(i<0){if(m->count>=HS_MOD_MAX_ROUTES)return false;i=(int)m->count++;}
    m->routes[i]=*r;return true;
}
static inline bool hs_mod_remove(hs_mod_matrix *m,const char *param){
    int i=hs_mod_find(m,param);if(i<0)return false;
    --m->count;memmove(m->routes+i,m->routes+i+1,(m->count-(size_t)i)*sizeof(m->routes[0]));return true;
}
static inline bool hs_mod_read_route(obs_data_t *settings,hs_mod_route *r){
    const long long driver=obs_data_get_int(settings,"perf_mod_source");
    const char *param=obs_data_get_string(settings,"perf_mod_param");
    if(driver<1||driver>HS_MOD_FORMULA||strncmp(param,"param_",6)||strlen(param)>=sizeof(r->param))return false;
    memset(r,0,sizeof(*r));r->driver=(int)driver;
    snprintf(r->param,sizeof(r->param),"%s",param);
    const char *uuid=obs_data_get_string(settings,"perf_mod_data_uuid");
    if(strlen(uuid)==36)memcpy(r->uuid,uuid,37);
    const long long age=obs_data_get_int(settings,"perf_mod_data_age_ms");
    r->age=driver>=9&&driver<=10?250:age<=0?5000:age<100?100:age>60000?60000:(int)age;
    r->depth=obs_data_get_double(settings,"perf_mod_depth");
    r->hz=obs_data_get_double(settings,"perf_mod_hz");
    const char *formula=obs_data_get_string(settings,"perf_mod_formula");
    if(strlen(formula)<=HS_FORMULA_LENGTH)
        memcpy(r->formula,formula,strlen(formula)+1);
    return true;
}
static inline hs_mod_matrix hs_mod_read(obs_data_t *settings){
    hs_mod_matrix m;memset(&m,0,sizeof(m));
    if(!settings)return m;
    const char *shader=obs_data_get_string(settings,"perf_mod_shader");
    if(!*shader||strcmp(shader,obs_data_get_string(settings,"shader_file")))return m;
    if(!hs_mod_read_route(settings,&m.routes[0]))return m;
    m.count=1;
    if(strcmp(shader,obs_data_get_string(settings,"perf_mod_extra_shader")))return m;
    obs_data_array_t *a=obs_data_get_array(settings,"perf_mod_extra_routes");
    if(a){
        size_t n=obs_data_array_count(a);
        for(size_t i=0;i<n&&i<HS_MOD_MAX_ROUTES-1;++i){
            obs_data_t *row=obs_data_array_item(a,i);hs_mod_route r;
            if(row&&hs_mod_read_route(row,&r)&&hs_mod_find(&m,r.param)<0)hs_mod_upsert(&m,&r);
            if(row)obs_data_release(row);
        }
        obs_data_array_release(a);
    }
    return m;
}
static inline bool hs_mod_uses(const hs_mod_matrix *m,int lo,int hi){
    for(size_t i=0;i<m->count;++i)if(m->routes[i].driver>=lo&&m->routes[i].driver<=hi)return true;
    return false;
}
static inline void hs_mod_write_route(obs_data_t *cfg,const hs_mod_route *r){
    obs_data_set_string(cfg,"perf_mod_param",r?r->param:"");
    obs_data_set_int(cfg,"perf_mod_source",r?r->driver:0);
    obs_data_set_double(cfg,"perf_mod_depth",r?r->depth:0);
    obs_data_set_double(cfg,"perf_mod_hz",r?r->hz:0);
    obs_data_set_string(cfg,"perf_mod_formula",r?r->formula:"");
    obs_data_set_string(cfg,"perf_mod_data_uuid",r?r->uuid:"");
    obs_data_set_int(cfg,"perf_mod_data_age_ms",r?r->age:5000);
}
static inline void hs_mod_write(obs_data_t *cfg,const char *shader,const hs_mod_matrix *m){
    obs_data_set_string(cfg,"perf_mod_shader",m->count?shader:"");
    hs_mod_write_route(cfg,m->count?&m->routes[0]:NULL);
    obs_data_array_t *a=obs_data_array_create();
    for(size_t i=1;i<m->count&&i<HS_MOD_MAX_ROUTES;++i){
        obs_data_t *row=obs_data_create();hs_mod_write_route(row,&m->routes[i]);
        obs_data_array_push_back(a,row);obs_data_release(row);
    }
    obs_data_set_string(cfg,"perf_mod_extra_shader",m->count>1?shader:"");
    obs_data_set_array(cfg,"perf_mod_extra_routes",a);obs_data_array_release(a);
}
