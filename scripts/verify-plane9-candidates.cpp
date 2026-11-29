// Reuse the existing native fixture/capture and UI task helpers, not its catalog entry point.
#define main hs_shipped_catalog_main
#include "verify-shipped-shaders.cpp"
#undef main
#include <util/platform.h>
#include <array>
#include <cmath>
#include <fstream>
#include <cstdlib>

static size_t pixel_delta(const Frame&a,const Frame&b){
 if(a.size()!=W*H*4||b.size()!=a.size())return 0;
 size_t count=0;
 for(size_t i=0;i<a.size();i+=4)
  count+=std::abs(int(a[i])-int(b[i]))>5||std::abs(int(a[i+1])-int(b[i+1]))>5||std::abs(int(a[i+2])-int(b[i+2]))>5;
 return count;
}
static void save_preview(const std::string&file,const Frame&frame){
 const char* dest=std::getenv("HS_PLANE9_PREVIEW_DIR");
 if(!dest||frame.size()!=W*H*4)return;
 std::ofstream out(fs::path(dest)/(file+".ppm"),std::ios::binary);
 out<<"P6\n"<<W<<" "<<H<<"\n255\n";
 for(size_t i=0;i<frame.size();i+=4)out.write(reinterpret_cast<const char*>(frame.data()+i),3);
}
static const char* pcm_name(void*){return "Plane9 PCM";}
static void* pcm_create(obs_data_t*,obs_source_t*){return new int(0);}
static void pcm_destroy(void*p){delete static_cast<int*>(p);}
int main(int argc,char**argv){
 if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
 if(!obs_reset_audio(&ai))return 3;
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_source_info fixture{};fixture.id="hs_plane9_video";fixture.type=OBS_SOURCE_TYPE_INPUT;fixture.output_flags=OBS_SOURCE_VIDEO;
 fixture.get_name=fixtureName;fixture.create=create;fixture.destroy=destroy;fixture.get_width=width;fixture.get_height=height;fixture.video_render=render;obs_register_source(&fixture);
 obs_source_info pcm{};pcm.id="hs_plane9_pcm";pcm.type=OBS_SOURCE_TYPE_INPUT;pcm.output_flags=OBS_SOURCE_AUDIO;pcm.get_name=pcm_name;pcm.create=pcm_create;pcm.destroy=pcm_destroy;obs_register_source(&pcm);
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*base=obs_source_create("hs_plane9_video","Video fixture",nullptr,nullptr);
 auto*tone=obs_source_create("hs_plane9_pcm","Plane9 tone",nullptr,nullptr);
 obs_source_inc_showing(base);obs_source_inc_showing(tone);obs_set_output_source(1,tone);
 Frame reference=capture(base);bool all=true;size_t tested=0;
 const char* selection=std::getenv("HS_PLANE9_ONLY");
 for(const std::string file:{"filter.rain_drops","filter.fluid_warper","filter.gear_silhouette","source.chromatic_smoke","source.spectrum_ocean","filter.fluid_painting","filter.fluid_beat","source.magic_smoke_box","filter.shatter_scene","source.gears_3d","source.gear_wall","source.night_spirits","source.particle_worm","source.fog_lights","source.particle_star","source.particle_spray","source.blue_particles","source.particle_traveler","source.firewalker","source.mirror_tunnel","source.music_tunnel","source.toon_knot","source.cube_waves","source.electrosphere","source.fractal_sponge","source.relief_tunnel","source.music_waves","source.sphere_beat","source.wave_machine","source.information_flow","source.spider_web","source.defense_grid","source.wormhole","source.sound_wire","source.spectrum_radar"}){
  if(selection && *selection && (std::string(",")+selection+",").find(","+file+",")==std::string::npos)continue;
  tested++;
  bool source=file.rfind("source.",0)==0;
  bool fluid=file=="filter.fluid_painting"||file=="filter.fluid_beat";
  bool particles=file=="source.night_spirits"||file=="source.particle_worm"||file=="source.particle_star"||file=="source.particle_spray"||file=="source.blue_particles"||file=="source.particle_traveler";
  bool audio=file=="source.chromatic_smoke"||file=="source.spectrum_ocean"||file=="filter.fluid_beat"||file=="source.night_spirits"||file=="source.particle_worm"||file=="source.particle_star"||file=="source.fog_lights"||file=="source.music_tunnel"||file=="source.music_waves"||file=="source.sphere_beat"||file=="source.defense_grid"||file=="source.sound_wire"||file=="source.spectrum_radar";
  auto*cfg=obs_data_create();
  obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
  obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);
  auto*fx=obs_source_create(source?"hypershader_source":"hypershader_filter",file.c_str(),cfg,nullptr);
  obs_data_release(cfg);if(!fx)return 5;
  if(source){obs_source_inc_showing(fx);obs_set_output_source(0,fx);}else{obs_source_filter_add(base,fx);obs_set_output_source(0,base);}
  std::string path="shaders/root/"+file+".effect";
  auto*priv=obs_source_get_private_settings(fx);obs_data_set_string(priv,"hypershader_builder_compile_path",path.c_str());obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
  cfg=obs_source_get_settings(fx);obs_data_set_string(cfg,"shader_file",path.c_str());obs_source_update(fx,cfg);obs_data_release(cfg);
  std::string state,detail;Frame frame;
  auto*target=source?fx:base;
  for(int i=0;i<120;i++){drainUI();frame=capture(target);std::this_thread::sleep_for(25ms);
   priv=obs_source_get_private_settings(fx);state=obs_data_get_string(priv,"hypershader_builder_compile_state");detail=obs_data_get_string(priv,"hypershader_builder_compile_error");obs_data_release(priv);
   if(state=="failed"||(state=="succeeded"&&i>=25))break;
  }
  cfg=obs_source_get_settings(fx);
  const char* key=source?"param_brightness":"param_effect_mix";
  bool defaults=obs_data_get_double(cfg,key)>0.0;
  if(audio){obs_data_set_string(cfg,"audio_source","Plane9 tone");obs_data_set_bool(cfg,"enable_sound",true);obs_data_set_int(cfg,"input_mode",0);if(file=="source.chromatic_smoke")obs_data_set_bool(cfg,"stereo_analysis",true);}
  obs_source_update(fx,cfg);obs_data_release(cfg);
  double phase=0;
  auto settle=[&](int count,double frequency,bool right){
   Frame last;
   for(int i=0;i<count;i++){
    if(audio){std::array<float,1024> l{},r{};
     for(size_t j=0;j<l.size();j++){float sample=frequency>0?float(0.65*sin(phase)):0.0f;phase+=6.283185307179586*frequency/48000.0;if(right)r[j]=sample;else l[j]=sample;}
     obs_source_audio data{};data.data[0]=(uint8_t*)l.data();data.data[1]=(uint8_t*)r.data();data.frames=l.size();data.speakers=SPEAKERS_STEREO;data.format=AUDIO_FORMAT_FLOAT_PLANAR;data.samples_per_sec=48000;data.timestamp=os_gettime_ns();obs_source_output_audio(tone,&data);
    }
    drainUI();last=capture(target);std::this_thread::sleep_for(25ms);
   }
   return last;
  };
  Frame a=settle(18,0,false), b=settle(28,220,false);
  save_preview(file,b);
  size_t motion=pixel_delta(a,b), changed=pixel_delta(reference,b);
  size_t lit=0,opaque=0;for(size_t i=0;i+3<b.size();i+=4){lit+=b[i]>5||b[i+1]>5||b[i+2]>5;opaque+=b[i+3]==255;}
  bool audio_ok=true;
  if(audio && state=="succeeded"){
   // Freeze procedural animation and reset history after each silence period:
   // only measured PCM should drive spectral displacement or stereo pigment.
   cfg=obs_source_get_settings(fx);
   obs_data_set_double(cfg,"speed",0.0);
   if(file=="source.chromatic_smoke"||file=="filter.fluid_beat"||particles)obs_data_set_double(cfg,"param_idle_emission",0.0);
   obs_source_update(fx,cfg);obs_data_release(cfg);
   auto reset=[&](){calldata_t cd;calldata_init(&cd);bool ok=proc_handler_call(obs_source_get_proc_handler(fx),"hypershader_reset_history",&cd);calldata_free(&cd);return ok;};
   settle(35,0,false);bool reset1=reset();Frame silence=settle(30,0,false);
   Frame low=settle(55,220,false);
   auto stereo_status=[&](){calldata_t cd;calldata_init(&cd);bool ok=proc_handler_call(obs_source_get_proc_handler(fx),"hypershader_stereo_status",&cd);
    std::array<double,3> result{double(ok&&calldata_bool(&cd,"valid")),calldata_float(&cd,"left"),calldata_float(&cd,"right")};calldata_free(&cd);return result;};
   auto left_status=stereo_status();
   settle(35,0,false);bool reset2=reset();settle(30,0,false);
   Frame high=settle(55,file=="source.chromatic_smoke"?220:6000,true);
   auto right_status=stereo_status();
   save_preview(file+".left",low);save_preview(file+".right",high);
   auto channel=[](const Frame&f,int c){uint64_t total=0;for(size_t i=c;i<f.size();i+=4)total+=f[i];return total;};
   size_t d1=pixel_delta(silence,low),d2=pixel_delta(low,high);
   auto lr=channel(low,0),lb=channel(low,2),hr=channel(high,0),hb=channel(high,2);
   audio_ok=reset1&&reset2&&d1>100&&(file=="filter.fluid_beat"||d2>100);
   if(file=="filter.fluid_beat")audio_ok=audio_ok&&pixel_delta(reference,silence)<100;
   if(file=="source.sphere_beat")audio_ok=audio_ok&&d1>300&&d2>300;
   if(file=="source.chromatic_smoke")
    audio_ok=audio_ok&&lb>lr*2&&hr>hb&&left_status[0]&&right_status[0]&&left_status[1]>left_status[2]*2&&right_status[2]>right_status[1]*2;
   std::cout<<"PLANE9_PCM "<<file<<" silent_delta="<<d1<<" switched_delta="<<d2
            <<" left_red="<<lr<<" left_blue="<<lb<<" right_red="<<hr<<" right_blue="<<hb
            <<" stereo_left="<<left_status[0]<<":"<<left_status[1]<<":"<<left_status[2]<<" stereo_right="<<right_status[0]<<":"<<right_status[1]<<":"<<right_status[2]<<" resets="<<(reset1&&reset2)<<" PASS="<<audio_ok<<std::endl;
  }
  bool projection_ok=true;
  if(fluid && state=="succeeded"){
   cfg=obs_source_get_settings(fx);
   obs_data_set_double(cfg,"param_debug_divergence",1.0);
   obs_data_set_double(cfg,"param_idle_emission",1.0);
   obs_source_update(fx,cfg);obs_data_release(cfg);
   uint64_t pre=0,post=0;
   for(int j=0;j<6;j++){
    Frame diagnostic=settle(4,220,false);
    for(size_t i=0;i+3<diagnostic.size();i+=4){pre+=diagnostic[i];post+=diagnostic[i+1];}
   }
   projection_ok=pre>500&&post*100<pre*90;
   save_preview(file+".divergence",settle(1,220,false));
   std::cout<<"PLANE9_PROJECTION "<<file<<" before="<<pre<<" after="<<post<<" PASS="<<projection_ok<<std::endl;
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_debug_divergence",0.0);obs_source_update(fx,cfg);obs_data_release(cfg);
  }
  bool specific_ok=true;
  if(file=="filter.shatter_scene"&&state=="succeeded"){
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_manual_phase",0.0);obs_data_set_double(cfg,"param_cycle_speed",0.0);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame whole=settle(8,0,false);
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_manual_phase",0.5);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame broken=settle(8,0,false);
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_manual_phase",1.0);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame restored=settle(8,0,false);
   save_preview(file+".broken",broken);
   size_t before=pixel_delta(reference,whole),fracture=pixel_delta(reference,broken),after=pixel_delta(reference,restored);
   specific_ok=whole==reference&&fracture>2000&&restored==reference;
   // Leave it fractured so the later bypass test is meaningful.
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_manual_phase",0.5);obs_source_update(fx,cfg);obs_data_release(cfg);
   std::cout<<"PLANE9_SHATTER assembled="<<before<<" fractured="<<fracture<<" restored="<<after<<" PASS="<<specific_ok<<std::endl;
  }
  if(file=="source.magic_smoke_box"&&state=="succeeded"){
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_emission",0.0);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame retained=settle(4,0,false);
   calldata_t cd;calldata_init(&cd);bool reset=proc_handler_call(obs_source_get_proc_handler(fx),"hypershader_reset_history",&cd);calldata_free(&cd);
   Frame cleared=settle(12,0,false);
   auto energy=[](const Frame&f){uint64_t sum=0;for(size_t i=0;i+3<f.size();i+=4)sum+=f[i]+f[i+1]+f[i+2];return sum;};
   auto old=energy(retained),fresh=energy(cleared);
   specific_ok=reset&&old>fresh+10000;
   std::cout<<"PLANE9_SMOKE retained="<<old<<" cleared="<<fresh<<" PASS="<<specific_ok<<std::endl;
  }
  if(file=="source.gears_3d"&&state=="succeeded"){
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"speed",0.0);obs_data_set_double(cfg,"param_extrusion",0.04);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame thin=settle(8,0,false);
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_extrusion",0.25);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame thick=settle(8,0,false);save_preview(file+".thick",thick);
   size_t change=pixel_delta(thin,thick);specific_ok=change>300;
   std::cout<<"PLANE9_GEARS thickness_delta="<<change<<" PASS="<<specific_ok<<std::endl;
  }
  if(particles&&state=="succeeded"){
   // Disable births and motion; trail history must remain visible until explicit reset.
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_idle_emission",1.0);obs_data_set_double(cfg,"param_audio_gain",0.0);obs_data_set_double(cfg,"param_trail_decay",0.98);obs_source_update(fx,cfg);obs_data_release(cfg);
   settle(32,0,false);
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_idle_emission",0.0);obs_data_set_double(cfg,"param_particle_light",0.0);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame retained=settle(5,0,false);
   calldata_t cd;calldata_init(&cd);bool reset=proc_handler_call(obs_source_get_proc_handler(fx),"hypershader_reset_history",&cd);calldata_free(&cd);
   Frame cleared=settle(10,0,false);
   auto energy=[](const Frame&f){uint64_t sum=0;for(size_t i=0;i+3<f.size();i+=4)sum+=f[i]+f[i+1]+f[i+2];return sum;};
   auto old=energy(retained),fresh=energy(cleared);
   specific_ok=reset&&old>fresh+3000&&fresh<old/5;
   save_preview(file+".trail",retained);
   std::cout<<"PLANE9_PARTICLES "<<file<<" retained="<<old<<" reset="<<fresh<<" PASS="<<specific_ok<<std::endl;
  }
  if(file=="source.gear_wall"&&state=="succeeded"){
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"speed",0.0);obs_data_set_double(cfg,"param_ray_strength",0.0);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame flat=settle(8,0,false);
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_ray_strength",1.5);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame litWall=settle(8,0,false);save_preview(file+".rays",litWall);
   size_t change=pixel_delta(flat,litWall);specific_ok=change>500;
   std::cout<<"PLANE9_WALL rays_delta="<<change<<" PASS="<<specific_ok<<std::endl;
  }
  if(file=="source.firewalker"&&state=="succeeded"){
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"speed",0.0);obs_data_set_double(cfg,"param_flame_height",0.2);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame small=settle(8,0,false);
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_flame_height",1.8);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame tall=settle(8,0,false);save_preview(file+".tall",tall);
   size_t delta=pixel_delta(small,tall);
   specific_ok=delta>500;
   std::cout<<"PLANE9_FIRE height_delta="<<delta<<" PASS="<<specific_ok<<std::endl;
  }
  if(file=="source.mirror_tunnel"&&state=="succeeded"){
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_injection",0.0);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame retained=settle(3,0,false);
   calldata_t cd;calldata_init(&cd);bool reset=proc_handler_call(obs_source_get_proc_handler(fx),"hypershader_reset_history",&cd);calldata_free(&cd);
   Frame cleared=settle(8,0,false);
   auto energy=[](const Frame&f){uint64_t sum=0;for(size_t i=0;i+3<f.size();i+=4)sum+=f[i]+f[i+1]+f[i+2];return sum;};
   auto old=energy(retained),fresh=energy(cleared);
   specific_ok=reset&&old>10000&&fresh==0;
   std::cout<<"PLANE9_MIRROR retained="<<old<<" reset="<<fresh<<" PASS="<<specific_ok<<std::endl;
  }
  if(file=="source.toon_knot"||file=="source.cube_waves"||file=="source.electrosphere"){
   const char* param=file=="source.toon_knot"?"param_tube_radius":file=="source.cube_waves"?"param_amplitude":"param_branch_strength";
   double low=file=="source.toon_knot"?0.045:0.0,high=file=="source.toon_knot"?0.19:1.8;
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"speed",0.0);obs_data_set_double(cfg,param,low);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame small=settle(8,0,false);
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,param,high);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame large=settle(8,0,false);save_preview(file+".control",large);
   size_t delta=pixel_delta(small,large);specific_ok=delta>300;
   std::cout<<"PLANE9_GEOMETRY "<<file<<" control_delta="<<delta<<" PASS="<<specific_ok<<std::endl;
  }
  if((file=="source.fractal_sponge"||file=="source.relief_tunnel")&&state=="succeeded"){
   const char* param=file=="source.fractal_sponge"?"param_carve":"param_relief";
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"speed",0.0);obs_data_set_double(cfg,param,0.0);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame flat=settle(8,0,false);
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,param,1.0);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame shaped=settle(8,0,false);save_preview(file+".detail",shaped);
   size_t delta=pixel_delta(flat,shaped);specific_ok=delta>300;
   std::cout<<"PLANE9_DETAIL "<<file<<" delta="<<delta<<" PASS="<<specific_ok<<std::endl;
  }
  if(file=="source.wave_machine"&&state=="succeeded"){
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"speed",0.0);obs_data_set_double(cfg,"param_rock_force",0.0);obs_data_set_double(cfg,"param_diagnostic",1.0);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame retained=settle(3,0,false);
   calldata_t cd;calldata_init(&cd);bool reset=proc_handler_call(obs_source_get_proc_handler(fx),"hypershader_reset_history",&cd);calldata_free(&cd);
   Frame cleared=settle(10,0,false);
   auto energy=[](const Frame&f){uint64_t sum=0;for(size_t i=0;i+3<f.size();i+=4)sum+=f[i]+f[i+1]+f[i+2];return sum;};
   auto old=energy(retained),fresh=energy(cleared);
   specific_ok=reset&&old>10000&&fresh==0;
   save_preview(file+".state",retained);
   std::cout<<"PLANE9_WAVE retained="<<old<<" reset="<<fresh<<" PASS="<<specific_ok<<std::endl;
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"param_diagnostic",0.0);obs_source_update(fx,cfg);obs_data_release(cfg);
  }
  if((file=="source.information_flow"||file=="source.spider_web"||file=="source.wormhole")&&state=="succeeded"){
   const char* param=file=="source.information_flow"?"param_density":file=="source.spider_web"?"param_strands":"param_twist";
   double low=file=="source.information_flow"?0.15:file=="source.spider_web"?3.0:0.1;
   double high=file=="source.information_flow"?0.85:file=="source.spider_web"?12.0:1.3;
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,"speed",0.0);obs_data_set_double(cfg,param,low);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame small=settle(8,0,false);
   cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,param,high);obs_source_update(fx,cfg);obs_data_release(cfg);
   Frame large=settle(8,0,false);save_preview(file+".control",large);
   size_t delta=pixel_delta(small,large);specific_ok=delta>300;
   std::cout<<"PLANE9_GEOMETRY "<<file<<" control_delta="<<delta<<" PASS="<<specific_ok<<std::endl;
  }
  auto*props=obs_source_properties(fx);auto*p=obs_properties_get(props,key);bool controls=p!=nullptr;obs_properties_destroy(props);
  cfg=obs_source_get_settings(fx);obs_data_set_double(cfg,key,0.0);obs_source_update(fx,cfg);obs_data_release(cfg);
  Frame muted=settle(14,220,true);size_t bypass=pixel_delta(reference,muted),dark=0;
  for(size_t i=0;i+3<muted.size();i+=4)dark+=muted[i]>2||muted[i+1]>2||muted[i+2]>2;
  bool ok=state=="succeeded"&&defaults&&controls&&audio_ok&&projection_ok&&specific_ok&&motion>60&&lit>100&&opaque==W*H&&(source?dark==0:(changed>100&&bypass<30&&(file!="filter.shatter_scene"||muted==reference)));
  std::replace(detail.begin(),detail.end(),'\n',' ');
  std::cout<<"PLANE9 "<<file<<" compile="<<state<<" motion="<<motion<<" changed="<<changed<<" lit="<<lit<<" opaque="<<opaque<<" bypass="<<bypass<<" dark="<<dark<<" control="<<controls<<" defaults="<<defaults<<" PASS="<<ok<<" "<<detail<<std::endl;
  all&=ok;obs_set_output_source(0,nullptr);if(source)obs_source_dec_showing(fx);else obs_source_filter_remove(base,fx);
  obs_source_remove(fx);obs_source_release(fx);drainUI();obs_wait_for_destroy_queue();
 }
 obs_set_output_source(1,nullptr);obs_source_dec_showing(tone);obs_source_remove(tone);obs_source_release(tone);
 obs_source_dec_showing(base);obs_source_remove(base);obs_source_release(base);drainUI();obs_wait_for_destroy_queue();obs_shutdown();
 all=all&&tested>0;std::cout<<"PLANE9_TOTAL tested="<<tested<<" PASS="<<all<<std::endl;return all?0:1;
}
