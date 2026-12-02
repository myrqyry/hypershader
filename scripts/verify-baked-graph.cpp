#define main original_graph_test_main
#include "verify-two-buffer-graph.cpp"
#undef main
#define CHECK(x) do { if(!(x)){std::fprintf(stderr,"FAIL baked graph %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);} } while(0)
struct Stats { long long baked,hits,live; };
static Stats stats(obs_source_t *f) {
 calldata_t c;calldata_init(&c);
 CHECK(proc_handler_call(obs_source_get_proc_handler(f),"hypershader_graph_bake_stats_v1",&c));
 Stats r{calldata_int(&c,"baked_draws"),calldata_int(&c,"baked_hits"),calldata_int(&c,"live_draws")};
 calldata_free(&c);return r;
}
int main(int argc,char **argv) {
 CHECK(argc==6);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t *m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 auto *source=obs_source_create("hyper_pframe_test_source","Bake fixture",nullptr,nullptr);CHECK(source);auto *fixture_data=active;CHECK(fixture_data);
 auto *cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);
 auto *filter=obs_source_create("hypershader_filter","Bake graph",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(source,filter);obs_source_inc_showing(source);
 auto check=[&](){
  for(int i=0;i<150;++i){auto f=render(source);drain_ui();if(stats(filter).baked>=2 && f.size()==W*H*4 && f[2]<3) return f;std::this_thread::sleep_for(20ms);}
  CHECK(false);return Frame{};
 };
 auto first=check();
 auto *reference_source=obs_source_create("hyper_pframe_test_source","Unbaked reference",nullptr,nullptr);CHECK(reference_source);
 auto *ref_cfg=obs_data_create();obs_data_set_string(ref_cfg,"shader_file",argv[5]);
 auto *reference_filter=obs_source_create("hypershader_filter","Live reference graph",ref_cfg,nullptr);CHECK(reference_filter);
 obs_data_release(ref_cfg);obs_source_filter_add(reference_source,reference_filter);obs_source_inc_showing(reference_source);
 Frame ref0,ref1;
 for(int j=0;j<150;++j){
  auto a=render(reference_source);drain_ui();
  if(stats(reference_filter).live>=4&&a.size()==first.size()&&a[2]<3) {
   if(a[1]<128)ref0=a;else ref1=a;
   if(!ref0.empty()&&!ref1.empty())break;
  }
  std::this_thread::sleep_for(20ms);
 }
 CHECK(!ref0.empty()&&!ref1.empty());
 CHECK(stats(reference_filter).baked==0&&stats(reference_filter).hits==0);
 auto before=stats(filter);
 CHECK(before.baked==2);
 // Draw includes dynamic graph-frame parity and a static spatial gradient.
 for(unsigned j=0;j<8;++j){
  auto f=render(source);CHECK(f.size()==first.size());CHECK(f[2]<3);
  CHECK(f[1]!=first[1]);CHECK(f[0]==first[0]);
  CHECK(f==(f[1]<128?ref0:ref1));first=f;
 }
 auto after=stats(filter);
 CHECK(after.baked==before.baked&&after.hits-before.hits==8&&after.live-before.live==8);
 // Reload a new immutable gradient; old baked textures must not survive.
 obs_data_set_string(cfg,"shader_file",argv[4]);obs_source_update(filter,cfg);
 bool changed=false;
 for(int i=0;i<150;++i){auto f=render(source);drain_ui();if(stats(filter).baked>=before.baked+2&&f.size()==W*H*4&&f[2]<3&&f[0]>first[0]+40){changed=true;break;}std::this_thread::sleep_for(20ms);}
 CHECK(changed);auto end=stats(filter);CHECK(end.baked==4);
 // Resize the upstream fixture while keeping the same shader: both
 // retained textures must be recreated for the new output dimensions.
 obs_enter_graphics();fixture_data->width=W/2;fixture_data->height=H/2;obs_leave_graphics();
 bool resized=false;
 for(int i=0;i<150;++i){render(source);drain_ui();if(stats(filter).baked>=6){resized=true;break;}std::this_thread::sleep_for(20ms);}
 CHECK(resized&&stats(filter).baked==6);
 const auto resize_before=stats(filter);render(source);render(source);
 CHECK(stats(filter).baked==resize_before.baked&&stats(filter).hits==resize_before.hits+2);
 obs_source_dec_showing(reference_source);obs_source_filter_remove(reference_source,reference_filter);
 obs_source_release(reference_filter);obs_source_release(reference_source);
 std::printf("BAKE_PASS baked=%lld hits=%lld live=%lld reload_bakes=%lld\n",before.baked,after.hits-before.hits,after.live-before.live,end.baked-before.baked);
 obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_data_release(cfg);
 drain_ui();obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
