#include "interop/modulation_matrix.h"
#include <cassert>
#include <iostream>
int main(){
 auto*s=obs_data_create();
 obs_data_set_string(s,"shader_file","a.effect");
 obs_data_set_string(s,"perf_mod_shader","a.effect");
 obs_data_set_string(s,"perf_mod_param","param_x");
 obs_data_set_int(s,"perf_mod_source",9);
 obs_data_set_string(s,"perf_mod_data_uuid","aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa");
 hs_mod_matrix m=hs_mod_read(s);
 assert(m.count==1&&m.routes[0].driver==9);
 hs_mod_route r=m.routes[0];strcpy(r.param,"param_y");r.driver=10;
 assert(hs_mod_upsert(&m,&r)&&m.count==2);
 r.driver=15;assert(hs_mod_upsert(&m,&r)&&m.count==2&&m.routes[1].driver==15);
 hs_mod_write(s,"a.effect",&m);assert(hs_mod_read(s).routes[1].driver==15);
 r.driver=18;assert(hs_mod_upsert(&m,&r));r.driver=HS_MOD_FORMULA;strcpy(r.formula,"sin(2*pi*p)");assert(hs_mod_upsert(&m,&r));
 hs_mod_write(s,"a.effect",&m);assert(!strcmp(hs_mod_read(s).routes[1].formula,r.formula));
 r.driver=HS_MOD_FORMULA+1;assert(!hs_mod_upsert(&m,&r));
 r.driver=1;assert(hs_mod_upsert(&m,&r)&&m.count==2&&m.routes[1].driver==1);
 for(int i=2;i<HS_MOD_MAX_ROUTES;i++){snprintf(r.param,sizeof r.param,"param_%d",i);assert(hs_mod_upsert(&m,&r));}
 strcpy(r.param,"param_overflow");assert(!hs_mod_upsert(&m,&r));
 hs_mod_write(s,"a.effect",&m);auto back=hs_mod_read(s);
 assert(back.count==HS_MOD_MAX_ROUTES&&back.routes[1].driver==1);
 assert(hs_mod_remove(&back,"param_x")&&back.count==HS_MOD_MAX_ROUTES-1);
 hs_mod_write(s,"a.effect",&back);assert(!strcmp(obs_data_get_string(s,"perf_mod_param"),"param_y"));
 obs_data_set_string(s,"shader_file","b.effect");assert(hs_mod_read(s).count==0);
 obs_data_set_string(s,"perf_mod_shader","b.effect");assert(hs_mod_read(s).count==1);
 obs_data_set_string(s,"perf_mod_shader","a.effect");
 obs_data_set_string(s,"shader_file","a.effect");assert(hs_mod_read(s).count==HS_MOD_MAX_ROUTES-1);
 obs_data_set_int(s,"perf_mod_source",0);assert(hs_mod_read(s).count==0);
 obs_data_release(s);std::cout<<"MODULATION_MATRIX_PASS=1\n";
}
