#ifndef HS_MODULATION_ROUTES_H
#define HS_MODULATION_ROUTES_H
#include <obs.h>
#include <math.h>
#include <string.h>
#include "interop/data_driver.h"
#include "interop/controller_signals.h"
#include "interop/control_bus.h"
#include "interop/sight_expression_v1.h"

#define HS_MOD_MAX_ROUTES 8
#define HS_MOD_EXTRA_KEY "perf_mod_extra_routes"
struct hs_mod_route {
    char param[256];
    int driver;
    float depth,hz;
    hs_data_key data;
    unsigned channel,number;
    hs_bus_key bus;
};
static inline bool hs_mod_route_decode(struct hs_mod_route *r,const char *param,long long driver,
                                       double depth,double hz,const char *uuid,long long age,long long channel,long long number)
{
    if(!param||strncmp(param,"param_",6)||!param[6]||strlen(param)>=sizeof r->param||
       driver<1||driver>HS_DRIVER_NEURAL_TENSOR || (driver>=HS_DRIVER_MIDI_CC &&
       (channel<0||channel>15||number<0||number>127||(driver>=HS_DRIVER_OSC&&driver!=HS_DRIVER_NEURAL_TENSOR&&channel!=0)||(driver==HS_DRIVER_OBS_BUS&&number>=HS_BUS_VALUES)||(driver==HS_DRIVER_EXPRESSION&&number>=HS_EXPR_COUNT)||(driver==HS_DRIVER_NEURAL_TENSOR&&(channel>6||number>99||(channel==6&&number>7))))))return false;
    memset(r,0,sizeof *r);
    memcpy(r->param,param,strlen(param)+1);
    r->driver=(int)driver;
    r->depth=isfinite(depth)?(float)fmax(0.,fmin(1.,depth)):0.f;
    r->hz=isfinite(hz)?(float)fmax(.01,fmin(10.,hz)):1.f;
    if(uuid&&strlen(uuid)==36)memcpy(r->data.uuid,uuid,37);
    r->data.age_ms=age>0?(int)fmax(100.,fmin(60000.,(double)age)):5000;
    if(driver==HS_DRIVER_OBS_BUS&&!hs_bus_key_decode(uuid,&r->bus))return false;
    if(driver==HS_DRIVER_NEURAL_TENSOR){
        if(!hs_bus_key_decode(uuid,&r->bus))return false;
        r->data.tensor_kind=(unsigned)channel+1;r->data.tensor_metric=(unsigned)number;
        if(r->data.age_ms>1000)r->data.age_ms=1000;
    }
    if(driver>=HS_DRIVER_MIDI_CC){r->channel=(unsigned)channel;r->number=(unsigned)number;}
    return true;
}
static inline size_t hs_mod_routes_read(obs_data_t *settings,struct hs_mod_route *out)
{
    const char *path=obs_data_get_string(settings,"shader_file");
    if(!*path)return 0;
    size_t n=0;
    if(!strcmp(path,obs_data_get_string(settings,"perf_mod_shader")) &&
       hs_mod_route_decode(out,obs_data_get_string(settings,"perf_mod_param"),
           obs_data_get_int(settings,"perf_mod_source"),obs_data_get_double(settings,"perf_mod_depth"),
           obs_data_get_double(settings,"perf_mod_hz"),obs_data_get_string(settings,"perf_mod_data_uuid"),
           obs_data_get_int(settings,"perf_mod_data_age_ms"),obs_data_get_int(settings,"perf_mod_channel"),obs_data_get_int(settings,"perf_mod_number")))++n;
    obs_data_array_t *items=obs_data_get_array(settings,HS_MOD_EXTRA_KEY);
    if(!items)return n;
    const size_t count=obs_data_array_count(items);
    if(count<HS_MOD_MAX_ROUTES)for(size_t i=0;i<count && n<HS_MOD_MAX_ROUTES;i++){
        obs_data_t *item=obs_data_array_item(items,i);
        struct hs_mod_route r;
        if(item && !strcmp(path,obs_data_get_string(item,"shader")) &&
           hs_mod_route_decode(&r,obs_data_get_string(item,"param"),obs_data_get_int(item,"driver"),
               obs_data_get_double(item,"depth"),obs_data_get_double(item,"hz"),
               obs_data_get_string(item,"uuid"),obs_data_get_int(item,"age_ms"),obs_data_get_int(item,"channel"),obs_data_get_int(item,"number"))){
            bool duplicate=false;
            for(size_t j=0;j<n;j++)if(!strcmp(out[j].param,r.param))duplicate=true;
            if(!duplicate)out[n++]=r;
        }
        if(item)obs_data_release(item);
    }
    obs_data_array_release(items);
    return n;
}
static inline size_t hs_mod_data_keys(const struct hs_mod_route *routes,size_t n,hs_data_key *keys)
{
    size_t count=0;
    for(size_t i=0;i<n;i++)if((routes[i].driver==8||routes[i].driver==HS_DRIVER_NEURAL_TENSOR)&&routes[i].data.uuid[0])keys[count++]=routes[i].data;
    return count;
}
#endif
