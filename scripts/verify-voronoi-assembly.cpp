#define main old_graph_main
#include "verify-two-buffer-graph.cpp"
#undef main
#define REQUIRE(x) do {if(!(x)){std::fprintf(stderr,"FAIL assembly line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
int main(int argc,char** argv){
 REQUIRE(argc==6);REQUIRE(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 REQUIRE(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t* m=nullptr;REQUIRE(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);REQUIRE(obs_init_module(m));
 auto *src=obs_source_create("hyper_pframe_test_source","Assembly fixture",nullptr,nullptr);REQUIRE(src);
 auto *cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);obs_data_set_int(cfg,"param_motion_clock",0);
 obs_data_set_double(cfg,"param_assembly",1.0);obs_data_set_double(cfg,"param_effect_mix",1.0);
 auto *filter=obs_source_create("hypershader_filter","Assembly",cfg,nullptr);REQUIRE(filter);
 obs_source_filter_add(src,filter);obs_source_inc_showing(src);
 auto stats=[&](){calldata_t c;calldata_init(&c);REQUIRE(proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_graph_bake_stats_v1",&c));long long n=calldata_int(&c,"baked_draws");calldata_free(&c);return n;};
 Frame assembled;for(int i=0;i<150;i++){assembled=render(src);drain_ui();if(stats()>=2&&assembled.size()==W*H*4)break;std::this_thread::sleep_for(20ms);}
 REQUIRE(stats()==2);REQUIRE(assembled.size()==W*H*4);
 // Geometry is baked into both history slots; all five live passes
 // require only current-frame storage. The reference retains two each.
 const long long copies=std::getenv("HS_ASSEMBLY_PERSISTENT_REFERENCE")?2:1;
 const long long expected=3LL*W*H*4+4+2LL*12*96*16+
   copies*16LL*(5*48+2*((W+7)/8)*((H+7)/8)+48*2+64*160);
 const auto reserved=graphReservation(filter,"reserved_bytes");
 std::printf("ASSEMBLY_RESERVATION bytes=%lld expected=%lld\n",reserved,expected);
 std::fflush(stdout);REQUIRE(reserved==expected);

 auto *props=obs_source_properties(filter);REQUIRE(props);for(auto name:{"param_assembly","param_motion_clock","param_effect_mix","param_tile_gap","param_material","param_audio_lift","param_zoom","param_motion_speed","param_use_bins","param_shadow_strength","param_light_angle","param_thickness","param_antialias","param_camera_mode","param_camera_distance","param_camera_yaw","param_camera_pitch","param_shard_shadow","param_lighting_model","param_roughness","param_metalness","param_ambient_occlusion","param_shadow_softness","param_landing_mode","param_landing_bounce","param_environment_mode","param_environment_strength","param_environment_yaw","param_environment_diffuse","param_environment_specular","param_topology","param_stream_x","param_stream_y","param_stream_auto","param_stream_speed_x","param_stream_speed_y"})REQUIRE(obs_properties_get(props,name));obs_properties_destroy(props);
 auto set=[&](const char* key,double value){obs_data_set_double(cfg,key,value);obs_source_update(filter,cfg);};
 auto flag=[&](const char* key,bool value){obs_data_set_bool(cfg,key,value);obs_source_update(filter,cfg);};
 auto stable=[&](){Frame f;for(int i=0;i<5;i++){f=render(src);drain_ui();std::this_thread::sleep_for(15ms);}return f;};
 auto base=make_frame(10);
 auto save=[&](const char* filename,const Frame& frame){if(const char* path=std::getenv("HS_ASSEMBLY_PREVIEW")){std::string target=std::string(path)+"/"+filename;auto* f=std::fopen(target.c_str(),"wb");REQUIRE(f);std::fprintf(f,"P6\n%u %u\n255\n",W,H);for(size_t i=0;i<frame.size();i+=4)std::fwrite(frame.data()+i,1,3,f);std::fclose(f);}};
 save("assembled.ppm",assembled);REQUIRE(diff(assembled,base)>W*H/3);
 auto countLit=[&](const Frame& f){unsigned n=0;for(size_t i=0;i<f.size();i+=4)n+=f[i]+f[i+1]+f[i+2]>180;return n;};
 REQUIRE(countLit(assembled)>W*H/12);REQUIRE(assembled==stable());
 flag("param_use_bins",false);auto unbinned=stable();REQUIRE(assembled==unbinned);flag("param_use_bins",true);
 set("param_assembly",0.55);auto flying=stable();REQUIRE(diff(assembled,flying)>W*H/12);REQUIRE(flying==stable());save("flying.ppm",flying);
 flag("param_use_bins",false);REQUIRE(flying==stable());flag("param_use_bins",true);
 set("param_background",0.7);set("param_shadow_strength",1);auto shadows=stable();
 flag("param_use_bins",false);REQUIRE(shadows==stable());flag("param_use_bins",true);
 set("param_shadow_strength",0);auto noShadows=stable();REQUIRE(diff(shadows,noShadows)>W*H/200);
 set("param_shadow_strength",1);set("param_light_angle",70);auto relit=stable();REQUIRE(diff(shadows,relit)>W*H/100);
 flag("param_use_bins",false);REQUIRE(relit==stable());flag("param_use_bins",true);
 set("param_shadow_strength",0.4);set("param_light_angle",-35);set("param_background",0.1);
 set("param_tile_gap",0.026);auto gapped=stable();REQUIRE(diff(flying,gapped)>W*H/100);
 obs_data_set_int(cfg,"param_material",1);obs_source_update(filter,cfg);auto textured=stable();REQUIRE(diff(gapped,textured)>W*H/100);
 obs_data_set_int(cfg,"param_antialias",1);obs_source_update(filter,cfg);auto aa=stable();REQUIRE(diff(textured,aa)>W*H/500);
 flag("param_use_bins",false);REQUIRE(aa==stable());flag("param_use_bins",true);
 obs_data_set_int(cfg,"param_antialias",0);obs_source_update(filter,cfg);REQUIRE(textured==stable());
 set("param_thickness",0.08);auto thicker=stable();REQUIRE(diff(textured,thicker)>W*H/200);
 set("param_thickness",0.028);REQUIRE(textured==stable());
 set("param_zoom",1.4);auto zoomed=stable();REQUIRE(diff(textured,zoomed)>W*H/100);
 save("textured.ppm",zoomed);
 obs_data_set_int(cfg,"param_motion_clock",2);obs_source_update(filter,cfg);REQUIRE(zoomed==stable()); // no musical clock: manual fallback
 obs_data_set_int(cfg,"param_motion_clock",1);obs_data_set_double(cfg,"param_motion_speed",0);obs_source_update(filter,cfg);REQUIRE(zoomed==stable());
 set("param_motion_speed",1);auto moving=stable();
 size_t motionChange=0;
 for(int i=0;i<6&&motionChange<=W*H/200;i++){
   std::this_thread::sleep_for(80ms);
   motionChange=std::max(motionChange,diff(moving,stable()));
 }
 std::printf("ASSEMBLY_MOTION changed=%zu\n",motionChange);
 REQUIRE(motionChange>W*H/200);
 obs_data_set_int(cfg,"param_motion_clock",0);obs_source_update(filter,cfg);REQUIRE(zoomed==stable());
 // Perspective, orbit, clipping of projected backdrop shadows and optional
 // inter-shard occlusion must preserve exact accelerated/reference parity.
 obs_data_set_int(cfg,"param_camera_mode",1);obs_source_update(filter,cfg);
 auto perspective=stable();REQUIRE(diff(zoomed,perspective)>W*H/100);
 for(auto a: {0.15,0.55,0.9}){
   set("param_assembly",a);
   for(int angle: {-35,35}){
     set("param_camera_yaw",angle);set("param_camera_pitch",angle*0.6);
     set("param_light_angle",angle*2);set("param_camera_distance",a<0.5?2.5:5);
     auto orbit=stable();REQUIRE(orbit.size()==base.size());
     flag("param_use_bins",false);REQUIRE(orbit==stable());flag("param_use_bins",true);
   }
 }
 set("param_assembly",0.55);set("param_camera_yaw",25);set("param_camera_pitch",-25);
 set("param_camera_distance",3);set("param_light_angle",120);
 set("param_tile_gap",0.001);set("param_scatter",0.25);
 auto lit=stable();set("param_shard_shadow",1);auto occluded=stable();
 REQUIRE(diff(lit,occluded)>W*H/500);
 flag("param_use_bins",false);REQUIRE(occluded==stable());flag("param_use_bins",true);
 obs_data_set_int(cfg,"param_antialias",1);obs_source_update(filter,cfg);auto orbitAA=stable();
 flag("param_use_bins",false);REQUIRE(orbitAA==stable());flag("param_use_bins",true);
 save("orbit.ppm",orbitAA);
 obs_data_set_int(cfg,"param_lighting_model",1);obs_source_update(filter,cfg);
 auto pbr=stable();REQUIRE(diff(orbitAA,pbr)>W*H/100);
 set("param_roughness",0.12);auto glossy=stable();REQUIRE(diff(pbr,glossy)>W*H/500);
 set("param_metalness",1);auto metal=stable();REQUIRE(diff(glossy,metal)>W*H/500);
 set("param_ambient_occlusion",1);auto ao=stable();REQUIRE(diff(metal,ao)>W*H/500);
 flag("param_use_bins",false);REQUIRE(ao==stable());flag("param_use_bins",true);
 save("metal.ppm",ao);
 obs_data_set_int(cfg,"param_lighting_model",0);obs_source_update(filter,cfg);
 set("param_ambient_occlusion",0);set("param_roughness",0.45);set("param_metalness",0);
 REQUIRE(orbitAA==stable());
 obs_data_set_int(cfg,"param_antialias",0);obs_data_set_int(cfg,"param_camera_mode",0);obs_source_update(filter,cfg);
 set("param_camera_yaw",0);set("param_camera_pitch",0);set("param_light_angle",-35);
 set("param_tile_gap",0.026);set("param_scatter",1.2);set("param_shard_shadow",0);
 REQUIRE(zoomed==stable());
 // Soft directional shadows: same mask with or without binning, fractional
 // visibility between hard-shadow and shadow-disabled backdrop samples.
 set("param_background",0.7);set("param_shadow_strength",1);
 auto hard=stable();set("param_shadow_softness",0.28);auto soft=stable();
 REQUIRE(diff(hard,soft)>W*H/200);
 flag("param_use_bins",false);REQUIRE(soft==stable());flag("param_use_bins",true);
 set("param_shadow_strength",0);auto unshadowed=stable();
 unsigned fractional=0;for(size_t i=0;i<soft.size();i+=4)
   if(hard[i]+2<soft[i]&&soft[i]+2<unshadowed[i])fractional++;
 REQUIRE(fractional>W*H/1000);
 set("param_shadow_strength",1);set("param_shadow_softness",0);REQUIRE(hard==stable());
 set("param_shadow_softness",0.28);set("param_shard_shadow",1);
 obs_data_set_int(cfg,"param_camera_mode",1);obs_source_update(filter,cfg);
 set("param_camera_yaw",-35);set("param_camera_pitch",25);
 auto softOrbit=stable();flag("param_use_bins",false);REQUIRE(softOrbit==stable());flag("param_use_bins",true);
 save("soft-shadow.ppm",softOrbit);
 set("param_ambient_occlusion",1);
 auto softAO=stable();flag("param_use_bins",false);REQUIRE(softAO==stable());flag("param_use_bins",true);
 set("param_ambient_occlusion",0);REQUIRE(softOrbit==stable());
 set("param_shadow_softness",0);set("param_shard_shadow",0);
 set("param_shadow_strength",0.4);set("param_background",0.1);
 obs_data_set_int(cfg,"param_camera_mode",0);obs_source_update(filter,cfg);
 set("param_camera_yaw",0);set("param_camera_pitch",0);REQUIRE(zoomed==stable());
 // Landing is deterministic under manual scrubbing, settles to the exact
 // original final pose and can be disabled without changing saved controls.
 set("param_assembly",1);auto settled=stable();
 obs_data_set_int(cfg,"param_landing_mode",1);obs_source_update(filter,cfg);
 REQUIRE(settled==stable());
 set("param_assembly",0.88);auto bounce=stable();REQUIRE(bounce==stable());
 set("param_landing_bounce",0);auto noBounce=stable();REQUIRE(diff(bounce,noBounce)>W*H/1000);
 set("param_landing_bounce",0.5);REQUIRE(bounce==stable());
 flag("param_use_bins",false);REQUIRE(bounce==stable());flag("param_use_bins",true);
 save("landing.ppm",bounce);
 obs_data_set_int(cfg,"param_landing_mode",0);obs_source_update(filter,cfg);
 set("param_assembly",0.55);REQUIRE(zoomed==stable());
 // Real texture inputs, deterministic fallback and independent light lobes.
 auto mode=[&](int value){obs_data_set_int(cfg,"param_environment_mode",value);obs_source_update(filter,cfg);};
 mode(2);REQUIRE(zoomed==stable());
 mode(1);auto studio=stable();REQUIRE(diff(studio,zoomed)>W*H/100);REQUIRE(studio==stable());
 set("param_environment_yaw",90);auto rotated=stable();REQUIRE(diff(studio,rotated)>W*H/500);
 set("param_environment_yaw",0);REQUIRE(studio==stable());
 mode(2);REQUIRE(zoomed==stable());
 auto file=[&](const char* path){obs_data_set_int(cfg,"channel0_type",1);obs_data_set_string(cfg,"channel0_file",path);obs_source_update(filter,cfg);};
 file(argv[4]);Frame warm;for(int i=0;i<30;i++){warm=stable();if(diff(warm,zoomed)>W*H/100)break;}
 REQUIRE(diff(warm,zoomed)>W*H/100);REQUIRE(warm==stable());
 file(argv[5]);Frame cool;for(int i=0;i<30;i++){cool=stable();if(diff(warm,cool)>W*H/100)break;}
 REQUIRE(diff(warm,cool)>W*H/100);REQUIRE(cool==stable());
 set("param_environment_specular",0);auto diffuse=stable();REQUIRE(diff(cool,diffuse)>W*H/1000);
 set("param_environment_diffuse",0);REQUIRE(zoomed==stable());
 set("param_environment_diffuse",1);set("param_environment_specular",1);REQUIRE(cool==stable());
 flag("param_use_bins",false);REQUIRE(cool==stable());flag("param_use_bins",true);
 save("environment.ppm",cool);
 obs_data_set_int(cfg,"param_lighting_model",1);obs_source_update(filter,cfg);
 set("param_metalness",1);set("param_roughness",0.12);
 auto mirror=stable();set("param_roughness",0.95);auto blurred=stable();
 REQUIRE(diff(mirror,blurred)>W*H/500);
 set("param_metalness",0);auto dielectric=stable();REQUIRE(diff(blurred,dielectric)>W*H/500);
 flag("param_use_bins",false);REQUIRE(dielectric==stable());flag("param_use_bins",true);
 save("environment-ggx.ppm",mirror);
 set("param_roughness",0.45);
 obs_data_set_int(cfg,"param_lighting_model",0);obs_source_update(filter,cfg);REQUIRE(cool==stable());
 set("param_environment_strength",0);REQUIRE(zoomed==stable());
 set("param_environment_strength",0.7);
 obs_data_set_int(cfg,"channel0_type",0);obs_source_update(filter,cfg);
 Frame removed;for(int i=0;i<30;i++){removed=stable();if(removed==zoomed)break;}
 REQUIRE(removed==zoomed);mode(0);
 auto topology=[&](int value){obs_data_set_int(cfg,"param_topology",value);obs_source_update(filter,cfg);};
 topology(1);auto stream=stable();REQUIRE(diff(stream,zoomed)>W*H/10);REQUIRE(stream==stable());
 set("param_stream_x",1);REQUIRE(stream==stable());
 set("param_stream_y",1);REQUIRE(stream==stable());
 set("param_stream_x",0.37);set("param_stream_y",0.61);
 auto shifted=stable();REQUIRE(diff(stream,shifted)>W*H/10);
 flag("param_use_bins",false);REQUIRE(shifted==stable());flag("param_use_bins",true);
 set("param_zoom",0.4);auto wideStream=stable();
 set("param_zoom",0.8);REQUIRE(diff(wideStream,stable())>W*H/10);
 set("param_zoom",0.4);REQUIRE(wideStream==stable());
 flag("param_use_bins",false);REQUIRE(wideStream==stable());flag("param_use_bins",true);
 set("param_thickness",0.12);set("param_tumble",3);
 set("param_assembly",0);set("param_shadow_softness",0.3);
 set("param_shadow_strength",1);set("param_shard_shadow",1);set("param_ambient_occlusion",1);
 set("param_stream_x",0);set("param_stream_y",0);auto origin=stable();
 set("param_stream_x",1);set("param_stream_y",1);REQUIRE(origin==stable());
 flag("param_use_bins",false);REQUIRE(origin==stable());flag("param_use_bins",true);
 // Subpixel movement across the whole-period seam must not cause a jump.
 set("param_stream_x",0.999999);auto before=stable();set("param_stream_x",0.000001);auto after=stable();
 REQUIRE(diff(before,after)<W*H/100);
 // Sweep every slot through the recycle boundary at extreme settings.
 for(int i=0;i<8;i++){
   set("param_stream_x",double(i)/8+0.017);set("param_stream_y",double(i)/8+0.041);
   auto f=stable();flag("param_use_bins",false);REQUIRE(f==stable());flag("param_use_bins",true);
 }
 save("streaming.ppm",stable());
 // Compare distinct screen positions exactly one world period apart.
 // Constant backdrop and ceramic remove screen-space source variation.
 obs_data_set_int(cfg,"param_material",0);obs_source_update(filter,cfg);
 set("param_background",0);
 auto periodic=[&](const Frame& f,unsigned dx,unsigned dy){
   unsigned tested=0,bad=0;
   for(unsigned y=0;y+dy<H;y++)for(unsigned x=0;x+dx<W;x++){
      size_t a=4*(y*W+x),b=4*((y+dy)*W+x+dx);
      bool same=true;for(int k=0;k<4;k++)same&=std::abs(int(f[a+k])-int(f[b+k]))<=1;
      tested++;bad+=!same;
   }
   std::printf("ASSEMBLY_PERIODIC dx=%u dy=%u pixels=%u bad=%u\n",dx,dy,tested,bad);
   REQUIRE(tested>W*H/50);REQUIRE(bad<=tested/1000);
 };
 set("param_zoom",192.0/(3.2*H));
 auto repeatedX=stable();periodic(repeatedX,192,0);
 flag("param_use_bins",false);REQUIRE(repeatedX==stable());flag("param_use_bins",true);
 set("param_zoom",132.0/(2.4*H));
 auto repeatedY=stable();periodic(repeatedY,0,132);
 flag("param_use_bins",false);REQUIRE(repeatedY==stable());flag("param_use_bins",true);
 obs_data_set_int(cfg,"param_material",1);obs_source_update(filter,cfg);
 set("param_background",0.1);set("param_zoom",0.4);
 flag("param_stream_auto",true);set("param_stream_speed_x",-0.25);set("param_stream_speed_y",0.15);
 auto drift=stable();std::this_thread::sleep_for(100ms);REQUIRE(diff(drift,stable())>W*H/100);
 flag("param_stream_auto",false);
 topology(0);set("param_zoom",1.4);set("param_thickness",0.028);set("param_tumble",1.1);
 set("param_assembly",0.55);set("param_shadow_softness",0);set("param_shadow_strength",0.4);
 set("param_shard_shadow",0);set("param_ambient_occlusion",0);
 REQUIRE(zoomed==stable());REQUIRE(stats()==2);
 set("param_effect_mix",0);auto dry=stable();REQUIRE(dry==base);REQUIRE(stats()==2);
 set("param_effect_mix",1);auto wet=stable();REQUIRE(wet==zoomed);
 // Verify alpha preservation on non-opaque input through actual filter.
 auto transparent=base;for(size_t i=0;i<transparent.size();i+=4){transparent[i]=transparent[i+1]=transparent[i+2]=0;transparent[i+3]=0;}
 obs_enter_graphics();gs_texture_set_image(active->texture,transparent.data(),W*4,false);obs_leave_graphics();auto empty=stable();REQUIRE(empty.size()==transparent.size());REQUIRE(empty==transparent);
 // Mixed premultiplied alpha fixture. Compare to the actual dry pipeline,
 // rather than assuming libobs's intermediate representation.
 auto translucent=base;
 for(size_t i=0;i<translucent.size();i+=4){
   unsigned a=unsigned(i/4)%7==0?0:128;
   for(int k=0;k<3;k++)translucent[i+k]=uint8_t((unsigned(translucent[i+k])*a+127)/255);
   translucent[i+3]=uint8_t(a);
 }
 obs_enter_graphics();gs_texture_set_image(active->texture,translucent.data(),W*4,false);obs_leave_graphics();
 set("param_effect_mix",0);auto alphaDry=stable();
 set("param_effect_mix",1);auto alphaWet=stable();
 REQUIRE(alphaDry.size()==alphaWet.size());REQUIRE(alphaDry.size()==base.size());
 unsigned visible=0;
 for(size_t i=0;i<alphaDry.size();i+=4){
   REQUIRE(alphaDry[i+3]==alphaWet[i+3]);
   if(alphaDry[i+3]==0)for(int k=0;k<3;k++)REQUIRE(alphaWet[i+k]==0);
   else visible++;
 }
 REQUIRE(visible>W*H/2);REQUIRE(diff(alphaDry,alphaWet)>W*H/100);
 set("param_environment_strength",2);mode(1);auto alphaEnv=stable();
 unsigned envChanged=0;
 for(size_t i=0;i<alphaEnv.size();i+=4)envChanged+=alphaEnv[i]!=alphaWet[i]||alphaEnv[i+1]!=alphaWet[i+1]||alphaEnv[i+2]!=alphaWet[i+2];
 std::printf("ASSEMBLY_ENV_ALPHA changed=%u\n",envChanged);
 REQUIRE(envChanged>W*H/1000);
 for(size_t i=0;i<alphaEnv.size();i+=4){
   REQUIRE(alphaEnv[i+3]==alphaDry[i+3]);
   if(alphaDry[i+3]==0)for(int k=0;k<3;k++)REQUIRE(alphaEnv[i+k]==0);
 }
 mode(0);REQUIRE(alphaWet==stable());
 // Compare deterministic manual states, not wall-clock animation frames.
 if(const char* path=std::getenv("HS_ASSEMBLY_DUMP")){
   FILE* dump=std::fopen(path,"wb");REQUIRE(dump);
   for(const auto* frame:{&assembled,&flying,&shadows,&relit,&gapped,&textured,&aa,&zoomed,
       &orbitAA,&ao,&softOrbit,&softAO,&bounce,&studio,&rotated,&warm,&cool,&diffuse,
       &mirror,&blurred,&dielectric,&stream,&shifted,&wideStream,&origin,&repeatedX,
       &repeatedY,&dry,&wet,&empty,&alphaDry,&alphaWet,&alphaEnv}){
     REQUIRE(frame->size()==W*H*4);
     REQUIRE(std::fwrite(frame->data(),1,frame->size(),dump)==frame->size());
   }
   REQUIRE(std::fclose(dump)==0);
 }

 // Both optional acceleration passes must really execute.
 calldata_t state;calldata_init(&state);REQUIRE(proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_graph_bake_stats_v1",&state));
 const auto live=calldata_int(&state,"live_draws");calldata_free(&state);
 render(src);calldata_init(&state);REQUIRE(proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_graph_bake_stats_v1",&state));
 REQUIRE(calldata_int(&state,"live_draws")-live==5);calldata_free(&state);
 std::printf("ASSEMBLY_PASS manual deterministic, exact primary/shadow bins, AA, materials, gap, thickness, clock fallback/time motion, relighting, orbit, inter-shard shadows, GGX, local AO, fractional soft shadows, landing and receiver masks, panorama swaps, studio lighting, independent diffuse/specular, GGX roughness and alpha, periodic streaming, full-period spatial parity, zoom, exact dry, transparent and mixed premultiplied alpha, baked=%lld\n",stats());
 obs_source_dec_showing(src);obs_source_filter_remove(src,filter);obs_source_release(filter);obs_source_release(src);obs_data_release(cfg);drain_ui();obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
