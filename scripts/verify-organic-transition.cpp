#define main catalog_main
#include "verify-shipped-shaders.cpp"
#undef main
#include <cmath>
#define CHECK(x) do{if(!(x)){std::cerr<<"ORGANIC_FAIL "<<__LINE__<<" "<<#x<<std::endl;std::_Exit(1);}}while(0)
static Fixture *mutableA=nullptr;
static void *colored(obs_data_t*cfg,obs_source_t*){
 auto*f=new Fixture;bool b=obs_data_get_bool(cfg,"fixture_b");Frame pixels(W*H*4);
 for(size_t i=0;i<pixels.size();i+=4){pixels[i]=b?10:230;pixels[i+1]=b?30:15;pixels[i+2]=b?150:20;pixels[i+3]=255;}
 const uint8_t*p=pixels.data();obs_enter_graphics();f->texture=gs_texture_create(W,H,GS_RGBA,1,&p,GS_DYNAMIC);obs_leave_graphics();if(!b)mutableA=f;return f;
}
int main(int argc,char**argv){
 CHECK(argc==3&&obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queueUI);
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&vi)==OBS_VIDEO_SUCCESS);
 obs_source_info info{};info.id="hs_disintegration_fixture";info.type=OBS_SOURCE_TYPE_INPUT;info.output_flags=OBS_SOURCE_VIDEO;info.get_name=fixtureName;info.create=colored;info.destroy=destroy;info.get_width=width;info.get_height=height;info.video_render=render;obs_register_source(&info);
 obs_module_t*mod=nullptr;CHECK(obs_open_module(&mod,argv[1],argv[2])==MODULE_SUCCESS&&obs_init_module(mod));
 auto*opts=obs_data_create();auto*a=obs_source_create(info.id,"A",opts,nullptr);obs_data_set_bool(opts,"fixture_b",true);auto*b=obs_source_create(info.id,"B",opts,nullptr);obs_data_release(opts);
 CHECK(a&&b&&mutableA);obs_source_inc_showing(a);obs_source_inc_showing(b);
 Frame A=capture(a),B=capture(b);CHECK(A.size()==W*H*4&&B.size()==A.size()&&A!=B);
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
 const char*path="shaders/root/vfx-lab/transition.vfx_organic_dissolve.effect";
 obs_data_set_string(cfg,"shader_file",path);obs_data_set_double(cfg,"speed",0);
 obs_data_set_double(cfg,"param_edge_gain",0);
 obs_data_set_double(cfg,"param_growth",1);
 auto*fx=obs_source_create("hypershader_transition","Organic dissolve",cfg,nullptr);CHECK(fx);
 obs_transition_set_size(fx,W,H);obs_transition_set(fx,a);obs_source_inc_showing(fx);obs_set_output_source(0,fx);
 auto*p=obs_source_get_private_settings(fx);obs_data_set_string(p,"hypershader_builder_compile_path",path);obs_data_set_string(p,"hypershader_builder_compile_state","pending");obs_data_release(p);obs_source_update(fx,cfg);
 auto settle=[&](float t){obs_transition_set_manual_time(fx,t);Frame f;for(int i=0;i<4;i++){drainUI();f=capture(fx);std::this_thread::sleep_for(25ms);}CHECK(f.size()==W*H*4);return f;};
 bool ready=false;for(int i=0;i<100;i++){drainUI();capture(fx);std::this_thread::sleep_for(20ms);p=obs_source_get_private_settings(fx);std::string state=obs_data_get_string(p,"hypershader_builder_compile_state"),error=obs_data_get_string(p,"hypershader_builder_compile_error");obs_data_release(p);if(state=="failed"){std::cerr<<error<<std::endl;CHECK(false);}if(state=="succeeded"){ready=true;break;}}
 CHECK(ready);CHECK(obs_transition_start(fx,OBS_TRANSITION_MODE_MANUAL,5000,b));obs_transition_set_manual_torque(fx,0,0);
 CHECK(settle(.000001f)==A);

 auto diff=[](const Frame& x,const Frame& y,int tolerance=3){
  size_t n=0;
  for(size_t i=0;i<x.size();i+=4)
   n+=abs(int(x[i])-int(y[i]))>tolerance||abs(int(x[i+1])-int(y[i+1]))>tolerance||abs(int(x[i+2])-int(y[i+2]))>tolerance;
  return n;
 };
 auto bounds=[&](const Frame& f){
  for(size_t i=0;i<f.size();i+=4)
   if(f[i]<B[i]||f[i]>A[i]||f[i+3]!=255)return false;
  return true;
 };
 auto nearA=settle(.001f);
 CHECK(nearA==A);
 auto prev=nearA;
 size_t backward=0;
 for(int i=1;i<=25;i++){
  auto now=settle(i*.02f);
  for(size_t j=0;j<now.size();j+=4)backward+=now[j]>prev[j]+2;
  prev=now;
 }
 auto grown=prev;
 CHECK(bounds(grown)&&diff(grown,A)>W*H/8&&diff(grown,B)>W*H/8);
 CHECK(grown==settle(.5f));
 CHECK(backward==0);
 // A large forward jump resets; a backward seek to the same progress
 // must reconstruct the same seeded field, not inherit later state.
 settle(.8f);
 auto reset=settle(.5f);
 CHECK(reset==settle(.5f));
 CHECK(diff(grown,reset)>100);
 settle(.1f);
 CHECK(reset==settle(.5f));
 // Verify controls and both alternate chemistries through the real loader.
 auto* props=obs_source_properties(fx);
 CHECK(props&&obs_properties_get(props,"param_growth")&&obs_properties_get(props,"param_pattern")&&
       obs_properties_get(props,"param_seed_scale")&&obs_properties_get(props,"param_edge_gain"));
 obs_properties_destroy(props);
 auto run=[&](int model,double growth){
  obs_data_set_int(cfg,"param_pattern",model);
  obs_data_set_double(cfg,"param_growth",growth);
  obs_source_update(fx,cfg);
  settle(.001f);
  Frame out;
  for(int i=1;i<=25;i++)out=settle(i*.02f);
  return out;
 };
 auto staticField=run(0,0.0);
 auto cells=run(1,1.0),maze=run(2,1.0);
 CHECK(bounds(staticField)&&bounds(cells)&&bounds(maze));
 CHECK(diff(staticField,grown)>100&&diff(cells,maze)>100);
 std::cout<<"ORGANIC_PRESETS static_delta="<<diff(staticField,grown)<<" chemistry_delta="<<diff(cells,maze)<<std::endl;
 auto nearB=settle(.999f);
 CHECK(nearB==B&&settle(.999999f)==B);
 std::cout<<"ORGANIC_PASS=1 growth_delta="<<diff(grown,reset)<<" reverse_pixels="<<backward<<" hold=exact seeks=exact endpoints=exact"<<std::endl;
 obs_set_output_source(0,nullptr);obs_source_dec_showing(fx);obs_transition_clear(fx);obs_source_remove(fx);obs_source_release(fx);obs_data_release(cfg);obs_source_dec_showing(a);obs_source_dec_showing(b);obs_source_release(a);obs_source_release(b);drainUI();obs_wait_for_destroy_queue();obs_shutdown();
}
