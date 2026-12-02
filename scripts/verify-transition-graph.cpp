#define main catalog_main
#include "verify-shipped-shaders.cpp"
#undef main
#include <cmath>
struct GraphFixture {gs_texture_t* texture;unsigned w,h;};
static void *solid(obs_data_t *cfg,obs_source_t*){
 auto*f=new GraphFixture{};bool b=obs_data_get_bool(cfg,"fixture_b");
 f->w=obs_data_get_int(cfg,"fixture_width")?obs_data_get_int(cfg,"fixture_width"):W;
 f->h=obs_data_get_int(cfg,"fixture_height")?obs_data_get_int(cfg,"fixture_height"):H;
 Frame frame(f->w*f->h*4);
 for(size_t i=0;i<frame.size();i+=4){frame[i]=b?30:210;frame[i+1]=b?192:64;frame[i+2]=b?220:40;frame[i+3]=255;}
 const uint8_t *ptr=frame.data();obs_enter_graphics();f->texture=gs_texture_create(f->w,f->h,GS_RGBA,1,&ptr,0);obs_leave_graphics();return f;
}
static void freeSolid(void*p){auto*f=static_cast<GraphFixture*>(p);obs_enter_graphics();gs_texture_destroy(f->texture);obs_leave_graphics();delete f;}
static unsigned solidWidth(void*p){return static_cast<GraphFixture*>(p)->w;}
static unsigned solidHeight(void*p){return static_cast<GraphFixture*>(p)->h;}
static void drawSolid(void*p,gs_effect_t*){auto*f=static_cast<GraphFixture*>(p);obs_source_draw(f->texture,0,0,f->w,f->h,false);}
#define CHECK(x) do{if(!(x)){std::cerr<<"TRANSITION_GRAPH_FAIL "<<__LINE__<<" "<<#x<<std::endl;std::_Exit(1);}}while(0)
int main(int argc,char**argv){
 CHECK(argc==3&&obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queueUI);
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&vi)==OBS_VIDEO_SUCCESS);
 obs_source_info info{};info.id="hs_transition_graph_fixture";info.type=OBS_SOURCE_TYPE_INPUT;info.output_flags=OBS_SOURCE_VIDEO;info.get_name=fixtureName;info.create=solid;info.destroy=freeSolid;info.get_width=solidWidth;info.get_height=solidHeight;info.video_render=drawSolid;obs_register_source(&info);
 obs_module_t*mod=nullptr;CHECK(obs_open_module(&mod,argv[1],argv[2])==MODULE_SUCCESS&&obs_init_module(mod));
 auto*opts=obs_data_create();auto*a=obs_source_create(info.id,"A",opts,nullptr);obs_data_set_bool(opts,"fixture_b",true);auto*b=obs_source_create(info.id,"B",opts,nullptr);obs_data_release(opts);
 CHECK(a&&b);obs_source_inc_showing(a);obs_source_inc_showing(b);
 // Flat distinguishable colors make quarter-resolution sampling exact.
 Frame A=capture(a),B=capture(b);CHECK(A.size()==W*H*4&&B.size()==A.size()&&A!=B);
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);obs_data_set_double(cfg,"speed",0);
 const char*path="shaders/tests/transition_state_graph.effect";
 obs_data_set_string(cfg,"shader_file",path);
 auto*fx=obs_source_create("hypershader_transition","State graph",cfg,nullptr);CHECK(fx);
 obs_transition_set_size(fx,W,H);obs_transition_set(fx,a);obs_source_inc_showing(fx);obs_set_output_source(0,fx);
 auto*p=obs_source_get_private_settings(fx);obs_data_set_string(p,"hypershader_builder_compile_path",path);obs_data_set_string(p,"hypershader_builder_compile_state","pending");obs_data_release(p);obs_source_update(fx,cfg);
 auto settle=[&](float t){obs_transition_set_manual_time(fx,t);Frame f;for(int i=0;i<4;i++){drainUI();f=capture(fx);std::this_thread::sleep_for(25ms);}CHECK(f.size()==W*H*4);return f;};
 bool ready=false;
 for(int i=0;i<100;i++){drainUI();capture(fx);std::this_thread::sleep_for(20ms);p=obs_source_get_private_settings(fx);std::string state=obs_data_get_string(p,"hypershader_builder_compile_state"),error=obs_data_get_string(p,"hypershader_builder_compile_error");obs_data_release(p);if(state=="failed"){std::cerr<<error<<std::endl;CHECK(false);}if(state=="succeeded"){ready=true;break;}}
 CHECK(ready);CHECK(obs_transition_start(fx,OBS_TRANSITION_MODE_MANUAL,5000,b));obs_transition_set_manual_torque(fx,0,0);
 auto check=[&](const Frame&f,float red,float blue){
  size_t i=4*((H/2)*W+W*5/6);
  std::cout<<"TRANSITION_GRAPH_PIXEL "<<int(f[i])<<","<<int(f[i+1])<<","<<int(f[i+2])<<" expected "<<red<<",192,"<<blue<<std::endl;
  CHECK(std::abs(int(f[i])-red*255)<3&&std::abs(int(f[i+1])-192)<3&&std::abs(int(f[i+2])-blue*255)<3);
 };
 CHECK(settle(.000001f)==A);
 check(settle(.05f),.2f,.05f);
 check(settle(.10f),.25f,.10f);
 auto repeated=settle(.10f);check(repeated,.25f,.10f);CHECK(repeated==settle(.10f));
 check(settle(.15f),.30f,.15f);
 check(settle(.70f),.2f,.70f);
 check(settle(.75f),.25f,.75f);
 check(settle(.35f),.2f,.35f);
 CHECK(settle(.999999f)==B); CHECK(settle(1.f)==B);
 // Begin a second transition with opposite source ownership. State must
 // reset even when its first sampled progress is not zero.
 obs_transition_clear(fx);obs_transition_set(fx,b);CHECK(obs_transition_start(fx,OBS_TRANSITION_MODE_MANUAL,5000,a));obs_transition_set_manual_torque(fx,0,0);
 auto again=settle(.08f);auto i=4*((H/2)*W+W*5/6);
 std::cout<<"TRANSITION_GRAPH_RESTART "<<int(again[i])<<","<<int(again[i+1])<<","<<int(again[i+2])<<" expected "<<51<<","<<int(A[i+1])<<" time "<<obs_transition_get_time(fx)<<std::endl;
 CHECK(std::abs(int(again[i])-51)<3&&std::abs(int(again[i+1])-int(A[i+1]))<3);
 auto advanced=settle(.13f);CHECK(std::abs(int(advanced[i])-64)<3);
 obs_transition_clear(fx);obs_transition_set(fx,a);
 CHECK(obs_transition_start(fx,OBS_TRANSITION_MODE_MANUAL,5000,b));obs_transition_set_manual_torque(fx,0,0);
 check(settle(.15f),.2f,.15f);
 // Use real differently sized scenes: libobs's set_size request
 // alone did not alter the actual callback extent in this fixture.
 check(settle(.20f),.25f,.20f);
 opts=obs_data_create();obs_data_set_int(opts,"fixture_width",1024);obs_data_set_int(opts,"fixture_height",768);
 auto*bigA=obs_source_create(info.id,"Big A",opts,nullptr);obs_data_set_bool(opts,"fixture_b",true);auto*bigB=obs_source_create(info.id,"Big B",opts,nullptr);obs_data_release(opts);
 CHECK(bigA&&bigB);obs_source_inc_showing(bigA);obs_source_inc_showing(bigB);
 obs_transition_clear(fx);obs_transition_set_size(fx,0,0);obs_transition_set(fx,bigA);
 CHECK(obs_transition_start(fx,OBS_TRANSITION_MODE_MANUAL,5000,bigB));obs_transition_set_manual_torque(fx,0,0);
 auto large=settle(.25f);
 auto center=4*((H/2)*W+W/2);
 std::cout<<"TRANSITION_GRAPH_SIZE large "<<obs_source_get_width(fx)<<"x"<<obs_source_get_height(fx)<<" red "<<int(large[center])<<std::endl;
 CHECK(obs_source_get_width(fx)==1024&&obs_source_get_height(fx)==768&&std::abs(int(large[center])-210)<3);
 obs_transition_clear(fx);obs_transition_set_size(fx,W,H);obs_transition_set(fx,a);
 CHECK(obs_transition_start(fx,OBS_TRANSITION_MODE_MANUAL,5000,b));obs_transition_set_manual_torque(fx,0,0);
 check(settle(.30f),.2f,.30f);
 obs_source_dec_showing(bigA);obs_source_dec_showing(bigB);obs_source_release(bigA);obs_source_release(bigB);

 obs_set_output_source(0,nullptr);obs_source_dec_showing(fx);obs_transition_clear(fx);obs_source_remove(fx);obs_source_release(fx);obs_data_release(cfg);obs_source_dec_showing(a);obs_source_dec_showing(b);obs_source_release(a);obs_source_release(b);drainUI();obs_wait_for_destroy_queue();obs_shutdown();
 std::cout<<"TRANSITION_GRAPH_PASS=1"<<std::endl;
}
