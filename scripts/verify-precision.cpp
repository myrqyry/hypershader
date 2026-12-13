// Native OBS source readback for the exact integer-oracle fixture.
#include <cmath>
#include "precision-expected.h"
#define main graph_fixture_main
#include "verify-two-buffer-graph.cpp"
#undef main
#define CHECK(x) do {if(!(x)){fprintf(stderr,"PRECISION_FAIL line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
int main(int argc,char**argv){
 CHECK(argc==4||argc==5);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;
 v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);
 obs_module_t*m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);
 obs_data_set_string(cfg,"shader_file",argv[3]);
 if(argc==5){
  const bool custom=std::string(argv[4])=="custom";
  obs_data_set_int(cfg,"param_center_preset",custom?3:1);obs_data_set_int(cfg,"param_precision_mode",1);
  if(custom){obs_data_set_int(cfg,"param_center_x0",1<<19);obs_data_set_int(cfg,"param_center_x3",1022*1024);}
  obs_data_set_int(cfg,"param_zoom_bits",48);obs_data_set_int(cfg,"param_iterations",64);
  obs_data_set_int(cfg,"param_view_mode",1);
 }auto*source=obs_source_create("hypershader_source","Precision fixture",cfg,nullptr);CHECK(source);
 obs_source_inc_showing(source);obs_set_output_source(0,source);
 std::vector<uint8_t> frame;bool pass=false;
 for(int i=0;i<40&&!pass;i++){
   drain_ui();frame=render(source);
   pass=frame.size()==W*H*4;
   for(size_t j=0;j<frame.size()&&pass;j+=4)pass=frame[j]>=250&&frame[j+1]>=250&&frame[j+2]>=250&&frame[j+3]==255;
   if(argc==5){
     // At a 2^-48 viewport around the exact left tip, standard float32
     // collapses all real coordinates to -2. Check against the independent
     // integer escape-count oracle at separated sample locations.
     pass=frame.size()==W*H*4;
     if(pass){
       const unsigned xs[]={0,30,60,90,119,120,150,180,210,239};
       const unsigned ys[]={1,68,134};
       const unsigned scenario=std::string(argv[4])=="custom"?1:0;
       for(unsigned j=0;j<3;j++)for(unsigned k=0;k<10;k++){
         size_t ix=(ys[j]*W+xs[k])*4;
         int want=int(std::lround(expected[scenario][j][k]*255.0/64.0));
         pass=pass&&std::abs(int(frame[ix])-want)<=4&&frame[ix+3]==255;
       }
     }
   }
   if(!pass)std::this_thread::sleep_for(25ms);
 }
 CHECK(pass);printf("PRECISION_NATIVE_PASS pixels=%zu mode=%s\n",frame.size()/4,argc==5?argv[4]:"arithmetic");
 obs_set_output_source(0,nullptr);obs_source_dec_showing(source);obs_source_release(source);obs_data_release(cfg);drain_ui();
 obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();
}
