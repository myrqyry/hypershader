// Exercise the example generated from the declarative pipeline through the
// production libobs filter, including feedback and a user-editable uniform.
#define main graph_fixture_main
#include "verify-two-buffer-graph.cpp"
#undef main
#define CHECK(x) do {if(!(x)){fprintf(stderr,"PIPELINE_EXAMPLE_FAIL line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
int main(int argc,char** argv) {
 CHECK(argc==4);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;
 v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t* m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 auto* source=obs_source_create("hyper_pframe_test_source","Pipeline glow fixture",nullptr,nullptr);CHECK(source&&active);
 auto* cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);
 auto* filter=obs_source_create("hypershader_filter","Generated pipeline",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(source,filter);obs_source_inc_showing(source);
 auto fill=[&](uint8_t c,uint8_t a=255){
   Frame f(W*H*4);
   for(size_t i=0;i<f.size();i+=4){f[i]=f[i+1]=f[i+2]=c;f[i+3]=a;}
   obs_enter_graphics();gs_texture_set_image(active->texture,f.data(),W*4,false);obs_leave_graphics();
 };
 auto draw=[&](){auto f=render(source);drain_ui();CHECK(f.size()==W*H*4);return f;};
 auto live=[&](){calldata_t c;calldata_init(&c);CHECK(proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_graph_bake_stats_v1",&c));auto n=calldata_int(&c,"live_draws");calldata_free(&c);return n;};
 fill(192);
 for(int i=0;i<150&&live()<4;i++){draw();std::this_thread::sleep_for(20ms);}
 CHECK(live()>=4);
 auto bright=draw();CHECK(bright[0]>192&&bright[3]==255);
 fill(0);auto trail=draw();CHECK(trail[0]>20&&trail[0]<192&&trail[3]==255);
 auto faded=draw();CHECK(faded[0]<trail[0]&&faded[0]>0);
 auto* props=obs_source_properties(filter);CHECK(props&&obs_properties_get(props,"param_glow")&&obs_properties_get(props,"param_feedback"));obs_properties_destroy(props);
 obs_data_set_double(cfg,"param_glow",0);obs_source_update(filter,cfg);auto dry=draw();
 for(size_t i=0;i<dry.size();i+=4)CHECK(dry[i]==0&&dry[i+1]==0&&dry[i+2]==0&&dry[i+3]==255);
 obs_data_set_double(cfg,"param_glow",1);obs_source_update(filter,cfg);fill(0,0);auto clear=draw();
 for(auto x:clear)CHECK(x==0);
 printf("PIPELINE_EXAMPLE_PASS bright=%u trail=%u faded=%u dry=exact transparent=exact\n",bright[0],trail[0],faded[0]);
 obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_data_release(cfg);drain_ui();
 obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
