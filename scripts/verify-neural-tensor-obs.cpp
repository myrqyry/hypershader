#include <obs.h>
#include "interop/sight_tensor_signal.h"
#ifdef HS_NEURAL_QT
#include "ui/shader_performance_panel.hpp"
#include <QApplication>
#endif
#include <algorithm>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <atomic>
#include <array>
#include <chrono>
#include <thread>
#include <iostream>
#include <vector>
#include <mutex>
using namespace std::chrono_literals;
static std::mutex task_mutex;
static std::vector<std::pair<obs_task_t,void*>> tasks;
static void queue(obs_task_t fn,void*p,bool wait){if(wait)std::abort();std::lock_guard<std::mutex> l(task_mutex);tasks.emplace_back(fn,p);}
static void drain(){std::vector<std::pair<obs_task_t,void*>> q;{std::lock_guard<std::mutex> l(task_mutex);q.swap(tasks);}for(auto&t:q)t.first(t.second);
#ifdef HS_NEURAL_QT
 QApplication::processEvents();
#endif
}
static std::atomic<bool> flip{false};
struct Pattern{gs_texture_t* tex[2]{};};
static void* create(obs_data_t*,obs_source_t*){
 auto*p=new Pattern;std::vector<uint8_t> v(640*360*4);
 obs_enter_graphics();
 for(int k=0;k<2;k++){
  for(int y=0;y<360;y++)for(int x=0;x<640;x++){
   auto i=(y*640+x)*4;auto z=((x/13+y/17+k)%2)*180;
   v[i]=30+z;v[i+1]=uint8_t(x/3);v[i+2]=uint8_t(y/2+k*50);v[i+3]=255;
  }
  const uint8_t*b=v.data();p->tex[k]=gs_texture_create(640,360,GS_RGBA,1,&b,0);
 }
 obs_leave_graphics();return p;
}
static void destroy(void*d){auto*p=static_cast<Pattern*>(d);obs_enter_graphics();for(auto*t:p->tex)gs_texture_destroy(t);obs_leave_graphics();delete p;}
static std::array<int,3> render(obs_source_t*s,bool read){
 std::array<int,3> out{-1,-1,-1};
 obs_enter_graphics();
 auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 if(gs_texrender_begin(t,640,360)){
  struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,640,0,360,-100,100);
  obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
  if(read){
   auto*stage=gs_stagesurface_create(640,360,GS_RGBA);gs_stage_texture(stage,gs_texrender_get_texture(t));
   uint8_t*p=nullptr;uint32_t pitch=0;
   if(gs_stagesurface_map(stage,&p,&pitch)){for(int i=0;i<3;i++)out[i]=p[32*pitch+32*4+i];gs_stagesurface_unmap(stage);}
   gs_stagesurface_destroy(stage);
  }
 }
 gs_texrender_destroy(t);obs_leave_graphics();return out;
}
int main(int argc,char**argv){
 if(argc!=5)return 2;
 const bool graph=std::getenv("HYPER_NEURAL_TEXTURE_GRAPH")!=nullptr;
 const bool texture=graph||std::getenv("HYPER_NEURAL_TEXTURE")!=nullptr;
 const bool diffusion=texture||std::getenv("HYPER_NEURAL_SD")!=nullptr;
#ifdef HS_NEURAL_QT
 QApplication app(argc,argv);
#endif
 if(!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queue);
 obs_audio_info a{};a.samples_per_sec=48000;a.speakers=SPEAKERS_STEREO;obs_reset_audio(&a);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=640;v.base_height=v.output_height=360;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t*m=nullptr;
 if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 if(obs_open_module(&m,argv[3],argv[4])!=MODULE_SUCCESS||!obs_init_module(m))return 5;
 obs_source_info info{};info.id="neural_test_pattern";info.type=OBS_SOURCE_TYPE_INPUT;info.output_flags=OBS_SOURCE_VIDEO;
 info.get_name=[](void*){return "Neural fixture";};info.create=create;info.destroy=destroy;
 info.get_width=[](void*){return 640u;};info.get_height=[](void*){return 360u;};
 info.video_render=[](void*p,gs_effect_t*){obs_source_draw(static_cast<Pattern*>(p)->tex[flip?1:0],0,0,640,360,false);};
 obs_register_source(&info);
 auto*src=obs_source_create(info.id,"Pattern",nullptr,nullptr);
 auto*d=obs_data_create();obs_data_set_string(d,"stream_name","neural-fixture");obs_data_set_int(d,"resolution",diffusion?256:320);
 auto*enc=obs_source_create(diffusion?"lll.sight.sd_latent_encoder_filter":"lll.sight.mlvc_encoder_filter","Encode",d,nullptr);
 obs_data_set_int(d,"tensor_publish",2);obs_data_set_int(d,"idle_seconds",2);
 obs_data_set_bool(d,"publish_tensor",true);obs_data_set_string(d,"output_stream","neural-fp32");
 auto*dec=obs_source_create(diffusion?"lll.sight.sd_latent_processor_source":"lll.sight.mlvc_decoder_source","Neural stage offscreen",d,nullptr);obs_data_release(d);
 if(!src||!enc||!dec)return 6;
 obs_source_filter_add(src,enc);obs_source_inc_showing(src);
 const char*path=graph?"shaders/tests/neural_texture_graph.effect":texture?"shaders/tests/neural_texture_probe.effect":"shaders/tests/neural_tensor_probe.effect";
 d=obs_data_create();obs_data_set_string(d,"shader_file",path);
 obs_data_set_int(d,"source_width",128);obs_data_set_int(d,"source_height",128);
 obs_data_set_double(d,"param_amount",.15);obs_data_set_double(d,"param_density",.1);
 obs_data_set_double(d,"speed",0);
 auto*shader=obs_source_create("hypershader_source","Neural driven shader",d,nullptr);obs_data_release(d);
 if(!shader)return 7;
 obs_source_inc_showing(shader);
 if(texture){
   for(int i=0;i<20;i++){drain();render(shader,false);std::this_thread::sleep_for(25ms);}
   auto*props=obs_source_properties(shader);
   auto*picker=props?obs_properties_get(props,"sd_latent_uuid"):nullptr;
   bool picker_ok=false;
   if(picker&&obs_property_visible(picker))for(size_t i=0;i<obs_property_list_item_count(picker);i++){
      const char*uuid=obs_property_list_item_string(picker,i);
      if(uuid&&!strcmp(uuid,obs_source_get_uuid(dec)))picker_ok=true;
   }
   if(props)obs_properties_destroy(props);
   auto*settings=obs_source_get_settings(shader);
   obs_data_set_string(settings,"sd_latent_uuid",obs_source_get_uuid(dec));obs_source_update(shader,settings);
   obs_data_release(settings);
   auto step=[&](bool draw=true){
     drain();render(src,false);auto pixel=draw?render(shader,true):std::array<int,3>{-1,-1,-1};
     std::this_thread::sleep_for(36ms);return pixel;
   };
   auto until=[&](auto condition,int max=240){for(int i=0;i<max;i++)if(condition(step()))return true;return false;};
   auto stats=[&](const char*key){calldata_t z{};proc_handler_call(obs_source_get_proc_handler(dec),"sight_sd_latent_stats_v1",&z);auto n=calldata_int(&z,key);calldata_free(&z);return n;};
   bool live=until([&](auto p){return p[2]>240&&stats("frames")>0;},400);
   std::vector<float> values(SIGHT_SD_TENSOR_MAX_BYTES/4);
   auto expected=[&](std::array<int,3> pixel){
      sight_sd_tensor_v1 snap{};snap.abi_version=1;snap.struct_size=sizeof(snap);
      calldata_t args{};calldata_set_ptr(&args,"snapshot",&snap);calldata_set_ptr(&args,"data",values.data());
      calldata_set_int(&args,"capacity",values.size()*4);calldata_set_int(&args,"max_age_ms",500);
      bool ok=proc_handler_call(obs_source_get_proc_handler(dec),"sight_sd_tensor_read_v1",&args)&&calldata_bool(&args,"available");
      calldata_free(&args);
      if(!ok||snap.meta.width!=32||snap.meta.height!=16)return false;
      size_t plane=size_t(snap.meta.width)*snap.meta.height,cell=5*snap.meta.width+3;
      auto encode=[](float v){return int(std::lround(255*std::clamp(.5f+v/16.f,0.f,1.f)));};
      return std::abs(pixel[0]-encode(values[cell]))<=2&&std::abs(pixel[1]-encode(values[cell+plane]))<=2&&pixel[2]>240;
   };
   bool exact=live&&until(expected);
   // Remove the route while active; no stale tensor may keep appearing.
   auto*route=obs_source_get_settings(shader);
   obs_data_set_string(route,"sd_latent_uuid","");obs_source_update(shader,route);
   bool unbound=until([](auto p){return p[0]<5&&p[1]<5&&p[2]<5;});
   obs_data_set_string(route,"sd_latent_uuid",obs_source_get_uuid(dec));obs_source_update(shader,route);obs_data_release(route);
   bool rebound=until(expected);
   settings=obs_source_get_settings(dec);
   obs_data_set_int(settings,"latent_mode",1);obs_data_set_int(settings,"latent_channels",1);obs_data_set_int(settings,"latent_amount",100);obs_source_update(dec,settings);
   bool selective=until([&](auto p){return p[0]>=126&&p[0]<=129&&p[2]>240&&stats("edited")>0&&expected(p);});
   obs_data_set_int(settings,"latent_mode",0);obs_source_update(dec,settings);
   bool restore=until([&](auto p){return p[0]<125||p[0]>130;})&&until(expected);
   obs_source_dec_showing(shader);
   for(int i=0;i<40;i++)step(false);
   auto n=stats("frames");for(int i=0;i<25;i++)step(false);
   bool idle=n>0&&stats("frames")==n;
   obs_source_inc_showing(shader);
   bool wake=until([&](auto p){return p[2]>240&&stats("frames")>n;});
   obs_data_set_bool(settings,"publish_tensor",false);obs_source_update(dec,settings);obs_data_release(settings);
   bool fallback=until([](auto p){return p[0]<5&&p[1]<5&&p[2]<5;});
   bool zero=until([&](auto p){return p[2]<5;});
   for(int i=0;i<15;i++)zero &= step()[2]<5;
   // Exercise the shipped creative filter on a separate video source,
   // sharing the live neural field without a decoder.
   auto*target=obs_source_create(info.id,"Warp target",nullptr,nullptr);
   auto*cfg=obs_data_create();
   obs_data_set_string(cfg,"shader_file","shaders/root/filter.diffusion_latent_warp.effect");
   obs_data_set_string(cfg,"sd_latent_uuid",obs_source_get_uuid(dec));
   obs_data_set_double(cfg,"param_strength",.20);obs_data_set_double(cfg,"param_gain",2);
   auto*warp=obs_source_create("hypershader_filter","Latent Refraction",cfg,nullptr);obs_data_release(cfg);
   bool warp_fallback=false,warp_active=false,warp_zero=false;
   if(target&&warp){
      obs_source_inc_showing(target);auto dry=render(target,true);obs_source_filter_add(target,warp);
      auto capture=[&]{step(false);return render(target,true);};
      auto wait=[&](auto test){for(int i=0;i<240;i++)if(test(capture()))return true;return false;};
      warp_fallback=wait([&](auto p){return p==dry;});
      auto*publish=obs_source_get_settings(dec);obs_data_set_bool(publish,"publish_tensor",true);obs_source_update(dec,publish);obs_data_release(publish);
      warp_active=wait([&](auto p){return p!=dry&&p[0]>=0;});
      cfg=obs_source_get_settings(warp);obs_data_set_double(cfg,"param_strength",0);obs_source_update(warp,cfg);obs_data_release(cfg);
      warp_zero=wait([&](auto p){return p==dry;});
      obs_source_filter_remove(target,warp);obs_source_dec_showing(target);
   }
   if(warp)obs_source_release(warp);if(target)obs_source_release(target);

   obs_source_dec_showing(shader);obs_source_release(shader);drain();
   obs_source_release(dec);obs_source_filter_remove(src,enc);obs_source_release(enc);obs_source_dec_showing(src);obs_source_release(src);drain();obs_shutdown();
   bool ok=picker_ok&&live&&exact&&unbound&&rebound&&selective&&restore&&idle&&wake&&fallback&&zero&&warp_fallback&&warp_active&&warp_zero;
   std::cout<<"SD_TEXTURE_SHADER graph="<<graph<<" picker="<<picker_ok<<" live="<<live<<" exact="<<exact<<" unbound="<<unbound<<" rebound="<<rebound<<" selective="<<selective<<" restore="<<restore
            <<" idle="<<idle<<" wake="<<wake<<" fallback="<<fallback<<" zero="<<zero<<" warp_fallback="<<warp_fallback<<" warp_active="<<warp_active<<" warp_zero="<<warp_zero<<" PASS="<<ok<<"\n";
   return ok?0:1;
 }
 unsigned ticks=0;auto step=[&](){drain();if(++ticks%3==0)flip=!flip.load();render(src,false);auto pixel=render(shader,true);std::this_thread::sleep_for(36ms);return pixel;};
 auto until=[&](auto predicate,int limit=220){for(int i=0;i<limit;i++){auto p=step();if(predicate(p))return true;}return false;};
 auto base=[](auto p){return p[0]>=36&&p[0]<=40&&p[1]>=23&&p[1]<=28;};
 bool baseline=until(base);
 bool ui_bound=true;
#ifdef HS_NEURAL_QT
 {
  ShaderPerformancePanel panel([&]{return QString::fromUtf8(obs_source_get_uuid(shader));});
  panel.resize(420,750);panel.show();
  auto bind=[&](const char* key,int descriptor){
   panel.refresh(true);drain();
   auto*param=panel.findChild<QComboBox*>("hsModParameter");
   auto*driver=panel.findChild<QComboBox*>("hsModDriver");
   auto*provider=panel.findChild<QComboBox*>("hsModTensorSource");
   auto*kind=panel.findChild<QComboBox*>("hsModTensorKind");
   auto*metric=panel.findChild<QComboBox*>("hsModTensorMetric");
   auto*depth=panel.findChild<QDoubleSpinBox*>("hsModDepth");
   auto*age=panel.findChild<QSpinBox*>("hsModDataAge");
   auto*go=panel.findChild<QPushButton*>("hsModBind");
   if(!param||!driver||!provider||!kind||!metric||!depth||!age||!go)return false;
   param->setCurrentIndex(param->findData(key));driver->setCurrentIndex(14);
   provider->setCurrentIndex(provider->findData(QString::fromUtf8(obs_source_get_uuid(dec))));
   kind->setCurrentIndex(diffusion?6:1);metric->setCurrentIndex(descriptor);depth->setValue(100);age->setValue(500);
   if(!go->isEnabled())return false;
   go->click();drain();return true;
  };
  ui_bound=bind("param_amount",diffusion?4:1)&&bind("param_density",diffusion?5:2);
  auto*settings=obs_source_get_settings(shader);hs_mod_route routes[HS_MOD_MAX_ROUTES]{};
  auto n=hs_mod_routes_read(settings,routes);obs_data_release(settings);
  ui_bound &= n==2&&routes[0].driver==14&&routes[0].data.tensor_kind==(diffusion?7:2)&&routes[0].data.tensor_metric==(diffusion?4:1)&&
    routes[1].driver==14&&routes[1].data.tensor_kind==(diffusion?7:2)&&routes[1].data.tensor_metric==(diffusion?5:2);
  panel.hide();
 }
 std::cout<<"NEURAL_UI bound="<<ui_bound<<std::endl;
#else
 d=obs_source_get_settings(shader);obs_data_set_string(d,"perf_mod_shader",path);
 obs_data_set_string(d,"perf_mod_param","param_amount");obs_data_set_int(d,"perf_mod_source",14);
 obs_data_set_double(d,"perf_mod_depth",1);obs_data_set_int(d,"perf_mod_data_age_ms",500);
 obs_data_set_int(d,"perf_mod_channel",diffusion?6:1);obs_data_set_int(d,"perf_mod_number",diffusion?4:1);
 obs_data_set_string(d,"perf_mod_data_uuid",obs_source_get_uuid(dec));
 auto*extra=obs_data_array_create();auto*r=obs_data_create();obs_data_set_string(r,"shader",path);
 obs_data_set_string(r,"param","param_density");obs_data_set_int(r,"driver",14);
 obs_data_set_double(r,"depth",1);obs_data_set_int(r,"channel",diffusion?6:1);obs_data_set_int(r,"number",diffusion?5:2);
 obs_data_set_int(r,"age_ms",500);obs_data_set_string(r,"uuid",obs_source_get_uuid(dec));
 obs_data_array_push_back(extra,r);obs_data_set_array(d,"perf_mod_extra_routes",extra);
 obs_data_release(r);obs_data_array_release(extra);obs_source_update(shader,d);obs_data_release(d);
#endif
 std::array<int,3> live{};
 auto stats=[&](obs_source_t*s,const char*key){calldata_t z{};proc_handler_call(obs_source_get_proc_handler(s),diffusion?"sight_sd_latent_stats_v1":"sight_mlvc_stream_stats_v1",&z);auto n=calldata_int(&z,key);calldata_free(&z);return n;};
 bool active=until([&](auto p){live=p;return p[0]>50&&p[1]>30;},500);
 std::cout<<"NEURAL_ACTIVE encoder="<<stats(enc,"frames")<<" decoder="<<stats(dec,"frames")<<" failed="<<stats(dec,"failed")<<" pixel="<<live[0]<<","<<live[1]<<std::endl;
 if(diffusion){
   d=obs_source_get_settings(dec);obs_data_set_int(d,"latent_mode",1);
   obs_data_set_int(d,"latent_channels",1);obs_data_set_int(d,"latent_amount",100);obs_source_update(dec,d);
   bool selective=until([&](auto p){return p[0]>=36&&p[0]<=40&&p[1]>30&&stats(dec,"edited")>0;});
   obs_data_set_int(d,"latent_channels",3);obs_source_update(dec,d);
   bool zero=until(base);
   for(int i=0;i<12;i++)zero &= base(step());
   obs_data_set_int(d,"latent_mode",0);obs_source_update(dec,d);
   bool resumed=until([&](auto p){return p[0]>50&&p[1]>30;});
   obs_source_dec_showing(shader);
   for(int i=0;i<50;i++){drain();render(src,false);std::this_thread::sleep_for(36ms);}
   auto frames=stats(dec,"frames");
   for(int i=0;i<30;i++){drain();render(src,false);std::this_thread::sleep_for(36ms);}
   bool idle=frames>0&&stats(dec,"frames")==frames&&stats(dec,"pid")==0;
   obs_source_inc_showing(shader);
   bool wake=until([&](auto p){return stats(dec,"frames")>frames&&p[0]>50&&p[1]>30;});
   obs_data_set_bool(d,"publish_tensor",false);obs_source_update(dec,d);obs_data_release(d);
   bool fallback=until(base);
   for(int i=0;i<35;i++)if(!base(step()))fallback=false;
   d=obs_source_get_settings(shader);bool unchanged=obs_data_get_double(d,"param_amount")==.15&&obs_data_get_double(d,"param_density")==.1;obs_data_release(d);
   obs_source_dec_showing(shader);obs_source_release(shader);drain();
   obs_source_release(dec);obs_source_filter_remove(src,enc);obs_source_release(enc);obs_source_dec_showing(src);obs_source_release(src);drain();obs_shutdown();
   bool ok=baseline&&active&&selective&&zero&&resumed&&fallback&&unchanged&&idle&&wake&&ui_bound;
   std::cout<<"SD_NEURAL_SHADER baseline="<<baseline<<" active="<<active<<" pixels="<<live[0]<<","<<live[1]<<" selective="<<selective<<" zero="<<zero
            <<" resumed="<<resumed<<" idle="<<idle<<" wake="<<wake<<" fallback="<<fallback<<" unchanged="<<unchanged<<" PASS="<<ok<<"\n";
   return ok?0:1;
 }
 d=obs_source_get_settings(dec);obs_data_set_int(d,"latent_mode",1);obs_data_set_int(d,"latent_target",1);obs_data_set_int(d,"latent_amount",100);obs_source_update(dec,d);
 std::vector<uint8_t> values(SIGHT_TENSOR_MAX_BYTES);
 auto sample=[&](sight_tensor_v1& snap){
   snap={};snap.abi_version=1;snap.struct_size=sizeof(snap);
   calldata_t args{};calldata_set_ptr(&args,"snapshot",&snap);calldata_set_ptr(&args,"data",values.data());
   calldata_set_int(&args,"capacity",values.size());calldata_set_int(&args,"kind",2);calldata_set_int(&args,"max_age_ms",500);
   bool available=proc_handler_call(obs_source_get_proc_handler(dec),"sight_tensor_read_v1",&args)&&calldata_bool(&args,"available");
   calldata_free(&args);return available;
 };
 bool zero=until([&](auto p){sight_tensor_v1 snap{};return base(p)&&sample(snap)&&snap.dirty&&snap.bytes==23040&&std::all_of(values.begin(),values.begin()+snap.bytes,[](auto b){return b==0;});});
 for(int i=0;i<12;i++)zero &= base(step());
 std::cout<<"NEURAL_ZERO decoder="<<stats(dec,"frames")<<" dirty="<<stats(dec,"dirty")<<" pass="<<zero<<std::endl;
 obs_data_set_int(d,"latent_mode",0);obs_source_update(dec,d);
 bool resumed=until([&](auto p){return p[0]>50&&p[1]>30&&stats(dec,"dirty")==0;},350);
 auto decoderPid=[&](){calldata_t z{};proc_handler_call(obs_source_get_proc_handler(dec),"sight_mlvc_worker_v1",&z);auto n=calldata_int(&z,"pid");calldata_free(&z);return n;};
 const auto oldPid=decoderPid();
 obs_source_dec_showing(shader);
 for(int i=0;i<100;i++){drain();render(src,false);std::this_thread::sleep_for(36ms);}
 bool idle=oldPid>0&&decoderPid()==0;
 obs_source_inc_showing(shader);
 bool wake=until([&](auto p){return decoderPid()>0&&decoderPid()!=oldPid&&p[0]>50&&p[1]>30;},500);
 obs_data_set_int(d,"tensor_publish",0);obs_source_update(dec,d);obs_data_release(d);
 bool fallback=until(base);
 for(int i=0;i<35;i++)if(!base(step()))fallback=false;
 d=obs_source_get_settings(shader);bool unchanged=obs_data_get_double(d,"param_amount")==.15&&obs_data_get_double(d,"param_density")==.1;obs_data_release(d);
 obs_source_dec_showing(shader);obs_source_release(shader);drain();
 obs_source_release(dec);obs_source_filter_remove(src,enc);obs_source_release(enc);obs_source_dec_showing(src);obs_source_release(src);drain();obs_shutdown();
 bool ok=baseline&&active&&zero&&resumed&&fallback&&unchanged&&idle&&wake&&ui_bound;
 std::cout<<"NEURAL_SHADER baseline="<<baseline<<" active="<<active<<" pixels="<<live[0]<<","<<live[1]<<" zero="<<zero<<" resumed="<<resumed<<" idle="<<idle<<" wake="<<wake<<" fallback="<<fallback<<" unchanged="<<unchanged<<" PASS="<<ok<<"\n";
 return ok?0:1;
}
