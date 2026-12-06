// Offline, isolated libobs OpenGL timing. Never retrieve blocking GPU
// timestamps from a production filter render callback.
#define main old_graph_main
#include "verify-two-buffer-graph.cpp"
#undef main
#include <algorithm>
#include <cmath>
#include <cstdlib>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"BENCH_FAIL line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
int main(int argc,char** argv) {
 CHECK(argc==6);
 unsigned width=unsigned(std::atoi(argv[4])),height=unsigned(std::atoi(argv[5]));
 CHECK(width>=128&&width<=1920&&height>=128&&height<=1080);
 CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=width;v.base_height=v.output_height=height;
 v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t* m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 auto* src=obs_source_create("hyper_pframe_test_source","Assembly timing fixture",nullptr,nullptr);CHECK(src&&active);
 // Reuse the small deterministic texture, scaled by the source renderer.
 active->width=width;active->height=height;
 auto* cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);
 obs_data_set_int(cfg,"param_motion_clock",0);obs_data_set_double(cfg,"param_assembly",0.55);
 obs_data_set_double(cfg,"param_effect_mix",1);
 auto* filter=obs_source_create("hypershader_filter","Assembly timing",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(src,filter);obs_source_inc_showing(src);
 obs_enter_graphics();
 auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* stage=gs_stagesurface_create(width,height,GS_RGBA);
 auto* timer=gs_timer_create();
 CHECK(target&&stage&&timer);obs_leave_graphics();
 auto draw=[&](bool timed,Frame* pixels){
   obs_enter_graphics();gs_texrender_reset(target);
   CHECK(gs_texrender_begin(target,width,height));
   gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,float(width),0,float(height),-100,100);
   if(timed)gs_timer_begin(timer);
   obs_source_video_render(src);
   if(timed)gs_timer_end(timer);
   gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
   if(pixels){
     gs_stage_texture(stage,gs_texrender_get_texture(target));
     uint8_t* ptr=nullptr;uint32_t pitch=0;
     CHECK(gs_stagesurface_map(stage,&ptr,&pitch));CHECK(pitch>=width*4);
     pixels->resize(size_t(width)*height*4);
     for(unsigned y=0;y<height;y++)std::memcpy(pixels->data()+size_t(y)*width*4,ptr+size_t(y)*pitch,width*4);
     gs_stagesurface_unmap(stage);
   }
   uint64_t ticks=0;
   if(timed)CHECK(gs_timer_get_data(timer,&ticks)&&ticks);
   obs_leave_graphics();drain_ui();
   return double(ticks)/1000000.0;
 };
 auto baked=[&](){calldata_t c;calldata_init(&c);CHECK(proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_graph_bake_stats_v1",&c));long long n=calldata_int(&c,"baked_draws");calldata_free(&c);return n;};
 for(int i=0;i<150&&baked()<2;i++){draw(false,nullptr);std::this_thread::sleep_for(20ms);}
 CHECK(baked()==2);
 auto configure=[&](int profile,bool bins){
   obs_data_set_bool(cfg,"param_use_bins",bins);
   obs_data_set_int(cfg,"param_camera_mode",profile?1:0);
   obs_data_set_double(cfg,"param_camera_yaw",25);obs_data_set_double(cfg,"param_camera_pitch",-20);
   obs_data_set_double(cfg,"param_background",0.7);obs_data_set_double(cfg,"param_shadow_strength",0.8);
   obs_data_set_double(cfg,"param_shadow_softness",profile?0.28:0);
   obs_data_set_double(cfg,"param_shard_shadow",profile?1:0);
   obs_data_set_double(cfg,"param_ambient_occlusion",profile?1:0);
   obs_data_set_int(cfg,"param_lighting_model",profile?1:0);
   obs_data_set_int(cfg,"param_antialias",profile==2?1:0);
   obs_data_set_int(cfg,"param_environment_mode",profile==3?1:0);
   obs_data_set_int(cfg,"param_topology",profile==4?1:0);
   obs_data_set_double(cfg,"param_zoom",profile==4?0.4:1.0);
   obs_source_update(filter,cfg);drain_ui();
 };
 auto median=[](std::vector<double> a){std::sort(a.begin(),a.end());return (a[a.size()/2-1]+a[a.size()/2])*0.5;};
 for(int profile=0;profile<5;profile++){
   Frame a,b;configure(profile,true);draw(false,nullptr);draw(false,&a);
   configure(profile,false);draw(false,nullptr);draw(false,&b);
   CHECK(a==b&&a.size()==size_t(width)*height*4);
   unsigned visible=0;for(size_t i=0;i<a.size();i+=4)visible+=a[i]+a[i+1]+a[i+2]>180;
   CHECK(visible>width*height/100);
   std::vector<double> samples[2];
   // Alternate order to reduce drift. Warm once after each setting change;
   // measure the entire native draw, including mask generation and capture.
   for(int trial=0;trial<8;trial++)for(int j=0;j<2;j++){
     int mode=(trial+j)%2;configure(profile,mode==1);draw(false,nullptr);
     double ms=draw(true,nullptr);CHECK(std::isfinite(ms)&&ms>0);samples[mode].push_back(ms);
   }
   double off=median(samples[0]),on=median(samples[1]);
   printf("ASSEMBLY_GPU profile=%d size=%ux%u samples=8 unbinned_ms=%.4f binned_ms=%.4f ratio=%.3f pixel_parity=1\n",profile,width,height,off,on,off/on);fflush(stdout);
 }
 obs_enter_graphics();gs_timer_destroy(timer);gs_stagesurface_destroy(stage);gs_texrender_destroy(target);obs_leave_graphics();
 obs_source_dec_showing(src);obs_source_filter_remove(src,filter);obs_source_release(filter);obs_source_release(src);obs_data_release(cfg);drain_ui();
 obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
