// Real installed-module timing; isolated source graph, not a streaming FPS test.
#define main old_diffusion_main
#include "verify-diffusion-gpu.cpp"
#undef main
#include <cstdlib>
#define CHECK(x) do {if(!(x)){std::cerr<<"HARMONIC_BENCH_FAIL "<<__LINE__<<" "<<#x<<std::endl;std::_Exit(1);}}while(0)
int main(int argc,char**argv){
 CHECK(argc==6);
 W=std::atoi(argv[4]);H=std::atoi(argv[5]);
 CHECK((W==1920&&H==1080)||(W==3840&&H==2160));
 CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue);
 obs_audio_info a{};a.samples_per_sec=48000;a.speakers=SPEAKERS_STEREO;CHECK(obs_reset_audio(&a));
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);
 obs_module_t*mod=nullptr;CHECK(obs_open_module(&mod,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(mod));
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);obs_data_set_int(cfg,"preset",1);obs_data_set_int(cfg,"preset_schema",2);
 obs_data_set_string(cfg,"shader_file","shaders/curve-import-test/blank.effect");
 auto*src=obs_source_create("hypershader_source","Timing fixture",cfg,nullptr);obs_data_release(cfg);CHECK(src);obs_source_inc_showing(src);
 cfg=obs_data_create();obs_data_set_int(cfg,"preset",1);obs_data_set_int(cfg,"preset_schema",2);
 const char*path="shaders/curve-import-test/harmonic.effect";obs_data_set_string(cfg,"shader_file",path);
 obs_data_set_int(cfg,"channel0_type",1);obs_data_set_string(cfg,"channel0_file",(std::string(argv[3])+"/constraints.png").c_str());
 obs_data_set_double(cfg,"param_diagnostics",4);obs_data_set_double(cfg,"param_auto_stop",1);
 auto*filter=obs_source_create("hypershader_filter","Harmonic timing",cfg,nullptr);obs_data_release(cfg);CHECK(filter);
 obs_source_filter_add(src,filter);
 auto set=[&](const char*k,double v){auto*d=obs_source_get_settings(filter);obs_data_set_double(d,k,v);obs_source_update(filter,d);obs_data_release(d);};
 auto status=[&](bool green){
  auto f=capture(src);CHECK(f.size()==size_t(W)*H*4);auto i=4*((H/2)*W+W/2);
  return green?f[i]==0&&f[i+1]==255:f[i]==255&&f[i+1]==0;
 };
 bool stopped=false;for(int i=0;i<150;i++){drain();if(status(true)){stopped=true;break;}std::this_thread::sleep_for(20ms);}CHECK(stopped);
 obs_enter_graphics();auto*target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*timer=gs_timer_create();CHECK(target&&timer);obs_leave_graphics();
 auto draw=[&](bool timed){
  drain();obs_enter_graphics();gs_texrender_reset(target);CHECK(gs_texrender_begin(target,W,H));
  vec4 zero{};gs_clear(GS_CLEAR_COLOR,&zero,0,0);gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  if(timed)gs_timer_begin(timer);
  obs_source_video_render(src);
  if(timed)gs_timer_end(timer);
  gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
  uint64_t ticks=0;if(timed)CHECK(gs_timer_get_data(timer,&ticks)&&ticks);
  obs_leave_graphics();std::this_thread::sleep_for(20ms);
  return double(ticks)/1e6;
 };
 auto configure=[&](unsigned mode){
  obs_source_set_enabled(filter,mode!=0);
  if(mode){
   set("param_diagnostics",4);set("param_auto_stop",mode==2?1:0);
   bool matched=false;for(int i=0;i<100;i++){drain();if(status(mode==2)){matched=true;break;}std::this_thread::sleep_for(20ms);}CHECK(matched);
   set("param_diagnostics",0);
  }
  draw(false);
 };
 std::vector<double> samples[3];
 for(unsigned trial=0;trial<4;trial++)for(unsigned j=0;j<3;j++){
  unsigned mode=(trial+j)%3;configure(mode);
  for(int i=0;i<3;i++)samples[mode].push_back(draw(true));
 }
 const char*names[]={"source_only","continuous","settled"};
 for(unsigned mode=0;mode<3;mode++){
  auto&t=samples[mode];std::sort(t.begin(),t.end());
  std::cout<<"HARMONIC_BENCH size="<<W<<"x"<<H<<" mode="<<names[mode]<<" samples="<<t.size()<<" median_ms="<<(t[5]+t[6])*.5<<" min_ms="<<t.front()<<" max_ms="<<t.back()<<std::endl;
 }
 obs_enter_graphics();gs_timer_destroy(timer);gs_texrender_destroy(target);obs_leave_graphics();
 obs_source_filter_remove(src,filter);obs_source_remove(filter);obs_source_release(filter);obs_source_dec_showing(src);obs_source_remove(src);obs_source_release(src);drain();obs_wait_for_destroy_queue();obs_shutdown();return 0;
}
