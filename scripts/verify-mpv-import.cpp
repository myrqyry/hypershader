// Actual native filter readback, not a standalone GLSL compiler test.
#include <cmath>
#define main graph_fixture_main
#include "verify-two-buffer-graph.cpp"
#undef main
#define CHECK(x) do {if(!(x)){fprintf(stderr,"MPV_IMPORT_FAIL line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
int main(int argc,char** argv) {
 CHECK(argc==4);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;
 v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t* m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 auto* source=obs_source_create("hyper_pframe_test_source","Hook fixture",nullptr,nullptr);CHECK(source&&active);
 auto input=render(source);CHECK(input.size()==W*H*4);
 auto* cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);
 auto* filter=obs_source_create("hypershader_filter","Imported hooks",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(source,filter);obs_source_inc_showing(source);
 auto live=[&](){calldata_t c;calldata_init(&c);CHECK(proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_graph_bake_stats_v1",&c));auto n=calldata_int(&c,"live_draws");calldata_free(&c);return n;};
 for(int i=0;i<150&&live()<3;i++){render(source);drain_ui();std::this_thread::sleep_for(20ms);}
 CHECK(live()>=3);
 auto output=render(source);CHECK(output.size()==input.size());
 unsigned maxDelta=0;
 for(size_t i=0;i<input.size();i++){
    const int expected=(i%4==3)?input[i]:int(std::lround(input[i]*.75));
    maxDelta=std::max(maxDelta,unsigned(std::abs(int(output[i])-expected)));
 }
 CHECK(maxDelta<=1);
 printf("MPV_NATIVE_PASS pixels=%zu maxDelta=%u\n",input.size()/4,maxDelta);
 obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_data_release(cfg);drain_ui();
 obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
