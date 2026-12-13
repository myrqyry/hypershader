// Compare a CPU-evaluated typed module to actual native baked RGBA32F data.
#define main graph_fixture_main
#include "verify-two-buffer-graph.cpp"
#undef main
#include <fstream>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"MATERIAL_FAIL line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
int main(int argc,char** argv){
 CHECK(argc==5||(argc==6&&std::string(argv[5])=="live"));const bool live=argc==6;CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t* m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 std::ifstream in(argv[4],std::ios::binary);Frame expected((std::istreambuf_iterator<char>(in)),{});CHECK(expected.size()==8*8*4);
 auto* source=obs_source_create("hyper_pframe_test_source","Material source",nullptr,nullptr);CHECK(source);
 auto* cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);auto* filter=obs_source_create("hypershader_filter","Material lab",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(source,filter);obs_source_inc_showing(source);
 auto baked=[&](){calldata_t c;calldata_init(&c);CHECK(proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_graph_bake_stats_v1",&c));auto n=calldata_int(&c,live?"live_draws":"baked_draws");calldata_free(&c);return n;};
 Frame actual;
 for(int i=0;i<150;i++){actual=render(source);drain_ui();if(live?baked()>=2:baked()==2)break;std::this_thread::sleep_for(20ms);}
 CHECK((live?baked()>=2:baked()==2)&&actual.size()==W*H*4);
 CHECK(actual==render(source));
 size_t mismatch=0;int maxDelta=0;
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  size_t dst=4*(y*W+x),ref=4*((y*8/H)*8+x*8/W);
  for(unsigned k=0;k<4;k++){int delta=abs(int(actual[dst+k])-int(expected[ref+k]));maxDelta=std::max(maxDelta,delta);mismatch+=delta>1;}
 }
 printf("MATERIAL_COMPARE samples=64 pixels=%u maxDelta=%d outliers=%zu\n",W*H,maxDelta,mismatch);
 CHECK(mismatch==0);CHECK(actual[0]!=actual[(W*H-1)*4]);
 obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_data_release(cfg);drain_ui();
 obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
