#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#define HS_FORMULA_LENGTH 256
#define HS_FORMULA_POINTS 256
#define HS_FORMULA_MAX 8
typedef struct hs_formula_entry {
    char expression[HS_FORMULA_LENGTH+1];
    float points[HS_FORMULA_POINTS];
    bool valid;
} hs_formula_entry;
typedef struct hs_formula_bank {
    size_t count;
    hs_formula_entry entries[HS_FORMULA_MAX];
} hs_formula_bank;
typedef struct hs_formula_cache hs_formula_cache;
#ifdef __cplusplus
extern "C" {
#endif
// Settings/UI or worker only. Never call from render.
bool hs_formula_compile(const char *expression,float *points);
hs_formula_cache *hs_formula_cache_create(void);
void hs_formula_cache_destroy(hs_formula_cache *cache);
void hs_formula_cache_configure(hs_formula_cache *cache,const hs_formula_bank *request);
// Render: one nonblocking fixed-size copy per draw. Contention = empty bank.
void hs_formula_cache_snapshot(hs_formula_cache *cache,hs_formula_bank *bank);
#ifdef __cplusplus
}
#endif
static inline bool hs_formula_add(hs_formula_bank *bank,const char *expression){
    if(!expression||!*expression||strlen(expression)>HS_FORMULA_LENGTH)return false;
    for(size_t i=0;i<bank->count;++i)
        if(!strcmp(bank->entries[i].expression,expression))return true;
    if(bank->count>=HS_FORMULA_MAX)return false;
    hs_formula_entry *entry=&bank->entries[bank->count++];
    memset(entry,0,sizeof(*entry));
    memcpy(entry->expression,expression,strlen(expression)+1);
    return true;
}
static inline bool hs_formula_signal(const hs_formula_bank *bank,const char *expression,double phase,float *signal){
    if(!isfinite(phase)||!expression||!*expression)return false;
    for(size_t i=0;i<bank->count;++i){
        const hs_formula_entry *e=&bank->entries[i];
        if(!e->valid||strcmp(e->expression,expression))continue;
        const double x=(phase-floor(phase))*HS_FORMULA_POINTS;
        const unsigned j=(unsigned)x%HS_FORMULA_POINTS;
        const float frac=(float)(x-floor(x));
        *signal=e->points[j]+(e->points[(j+1)%HS_FORMULA_POINTS]-e->points[j])*frac;
        return true;
    }
    return false;
}
