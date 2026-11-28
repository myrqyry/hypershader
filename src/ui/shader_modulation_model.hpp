#pragma once
#include "shader/modulation-routes.h"
#include <QString>
inline bool hsEditExtraRoute(obs_data_t*cfg,const QString&path,const QString&param,
                       int driver,double depth,double hz,const QString&uuid,int age,int channel,int number){
  auto*old=obs_data_get_array(cfg,HS_MOD_EXTRA_KEY);
  const size_t count=old?obs_data_array_count(old):0;
  if(count>=HS_MOD_MAX_ROUTES){if(old)obs_data_array_release(old);return false;}
  auto*next=obs_data_array_create();
  bool found=false;
  for(size_t i=0;i<count;i++){
   auto*item=obs_data_array_item(old,i);
   if(item){
    if(QString::fromUtf8(obs_data_get_string(item,"shader"))==path&&QString::fromUtf8(obs_data_get_string(item,"param"))==param)found=true;
    else obs_data_array_push_back(next,item);
    obs_data_release(item);
   }
  }
  if(old)obs_data_array_release(old);
  if(driver){
   if(obs_data_array_count(next)>=HS_MOD_MAX_ROUTES-1){obs_data_array_release(next);return false;}
   auto*item=obs_data_create();
   obs_data_set_string(item,"shader",path.toUtf8().constData());
   obs_data_set_string(item,"param",param.toUtf8().constData());
   obs_data_set_int(item,"driver",driver);obs_data_set_double(item,"depth",depth);obs_data_set_double(item,"hz",hz);
   obs_data_set_string(item,"uuid",uuid.toUtf8().constData());obs_data_set_int(item,"age_ms",age);obs_data_set_int(item,"channel",channel);obs_data_set_int(item,"number",number);
   obs_data_array_push_back(next,item);obs_data_release(item);
  }
  if(found||driver)obs_data_set_array(cfg,HS_MOD_EXTRA_KEY,next);
  obs_data_array_release(next);return true;
 }

inline bool hsEditModRoute(obs_data_t*cfg,const QString&path,const QString&param,
                           int driver,double depth,double hz,const QString&uuid,int age,int channel=0,int number=0)
{
 const QString primaryPath=QString::fromUtf8(obs_data_get_string(cfg,"perf_mod_shader"));
 const QString primaryParam=QString::fromUtf8(obs_data_get_string(cfg,"perf_mod_param"));
 const bool primary=obs_data_get_int(cfg,"perf_mod_source")>0;
 const bool same=primaryPath==path&&primaryParam==param;
 struct hs_mod_route routes[HS_MOD_MAX_ROUTES]{};
 const auto count=hs_mod_routes_read(cfg,routes);
 bool existing=false;
 for(size_t i=0;i<count;i++)if(QString::fromUtf8(routes[i].param)==param)existing=true;
 if(same||(!primary&&!existing&&driver)){
  obs_data_set_string(cfg,"perf_mod_shader",driver?path.toUtf8().constData():"");
  obs_data_set_string(cfg,"perf_mod_param",driver?param.toUtf8().constData():"");
  obs_data_set_int(cfg,"perf_mod_source",driver);
  obs_data_set_double(cfg,"perf_mod_depth",depth);
  obs_data_set_double(cfg,"perf_mod_hz",hz);
  obs_data_set_string(cfg,"perf_mod_data_uuid",driver?uuid.toUtf8().constData():"");
  obs_data_set_int(cfg,"perf_mod_data_age_ms",age);
  obs_data_set_int(cfg,"perf_mod_channel",channel);obs_data_set_int(cfg,"perf_mod_number",number);
  return true;
 }
 return hsEditExtraRoute(cfg,path,param,driver,depth,hz,uuid,age,channel,number);
}
