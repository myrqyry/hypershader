// Compare source and migrated effects through the actual filter scheduler.
#define main graph_fixture_main
#include "verify-two-buffer-graph.cpp"
#undef main
#define CHECK(x) do {if(!(x)){fprintf(stderr,"MIGRATION_FAIL line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
struct Counts {long long baked,live,hits;};
static Counts counts(obs_source_t* filter){
 calldata_t c;calldata_init(&c);CHECK(proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_graph_bake_stats_v1",&c));
 Counts r{calldata_int(&c,"baked_draws"),calldata_int(&c,"live_draws"),calldata_int(&c,"baked_hits")};calldata_free(&c);return r;
}
struct Capture {std::vector<Frame> frames;Counts stats;};
static Capture record(const char* shader,const std::string& mode){
 auto* src=obs_source_create("hyper_pframe_test_source","Migration source",nullptr,nullptr);CHECK(src&&active);
 auto* fixture=active;auto* cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",shader);
 auto* filter=obs_source_create("hypershader_filter","Migration filter",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(src,filter);obs_source_inc_showing(src);
 auto fill=[&](int offset,bool alpha=false){
  Frame f=make_frame(offset);
  if(alpha)for(size_t i=0;i<f.size();i+=4){unsigned a=(i/4)%3==0?0:128;for(int k=0;k<3;k++)f[i+k]=f[i+k]*a/255;f[i+3]=a;}
  obs_enter_graphics();gs_texture_set_image(fixture->texture,f.data(),W*4,false);obs_leave_graphics();
 };
 fill(10);
 Capture out{};
 for(int i=0;i<150;++i){
  auto f=render(src);drain_ui();
  if(counts(filter).live>0){CHECK(f.size()==W*H*4);out.frames.push_back(f);break;}
  std::this_thread::sleep_for(20ms);
 }
 CHECK(out.frames.size()==1);
 for(int i=0;i<12;++i){
  fill(20+i*5,i>=8);
  if(i==4&&mode!="baked"&&mode!="fixed"){
   obs_data_set_double(cfg,mode=="ordered"?"param_output_gain":"param_glow",0.2);
   obs_source_update(filter,cfg);
  }
  if(i==9){obs_enter_graphics();fixture->width=W/2;fixture->height=H/2;obs_leave_graphics();}
  auto f=render(src);drain_ui();CHECK(f.size()==W*H*4);out.frames.push_back(f);
 }
 out.stats=counts(filter);
 CHECK(out.stats.live>=13);
 if((mode=="baked"||mode=="fixed"))CHECK(out.stats.baked==4&&out.stats.hits>0);
 if(mode!="baked"&&mode!="fixed")CHECK(out.stats.baked==0);
 if(mode=="ordered"){
  auto* props=obs_source_properties(filter);CHECK(props);auto* p=obs_properties_get(props,"param_output_gain");
  CHECK(p&&std::string(obs_property_description(p))=="Output Gain");obs_properties_destroy(props);
 }
 CHECK(out.frames[0]!=out.frames[3]);
 obs_source_dec_showing(src);obs_source_filter_remove(src,filter);obs_source_release(filter);obs_source_release(src);obs_data_release(cfg);
 drain_ui();obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);
 return out;
}
int main(int argc,char** argv){
 CHECK(argc==6);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t* m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 auto a=record(argv[3],argv[5]),b=record(argv[4],argv[5]);
 CHECK(a.frames.size()==b.frames.size());
 for(size_t i=0;i<a.frames.size();++i){
  if(a.frames[i]!=b.frames[i]){
   size_t mismatches=0;int maxDelta=0;
   for(size_t j=0;j<a.frames[i].size();++j){int delta=abs(int(a.frames[i][j])-int(b.frames[i][j]));mismatches+=delta!=0;maxDelta=std::max(maxDelta,delta);}
   fprintf(stderr,"Migration pixel mismatch mode=%s frame=%zu bytes=%zu maxDelta=%d\n",argv[5],i,mismatches,maxDelta);return 1;
  }
 }
 CHECK(a.stats.baked==b.stats.baked&&a.stats.hits==b.stats.hits&&a.stats.live==b.stats.live);
 printf("MIGRATION_PASS %s frames=%zu pixels=%zu baked=%lld live=%lld hits=%lld exact=1\n",argv[5],a.frames.size(),a.frames.size()*W*H,a.stats.baked,a.stats.live,a.stats.hits);
 obs_shutdown();return 0;
}
