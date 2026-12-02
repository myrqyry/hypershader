#define main catalog_main
#include "verify-shipped-shaders.cpp"
#undef main
#include <cmath>
#define CHECK(x) do{if(!(x)){std::cerr<<"DISINTEGRATION_FAIL "<<__LINE__<<" "<<#x<<std::endl;std::_Exit(1);}}while(0)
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
 const char*path="shaders/root/vfx-lab/transition.vfx_ember_particles.effect";
 obs_data_set_string(cfg,"shader_file",path);obs_data_set_double(cfg,"speed",0);
 obs_data_set_double(cfg,"param_edge_gain",0);obs_data_set_double(cfg,"param_particle_mix",1);
 obs_data_set_double(cfg,"param_particle_speed",.18);obs_data_set_double(cfg,"param_particle_gravity",.15);
 obs_data_set_double(cfg,"param_particle_life",.5);obs_data_set_double(cfg,"param_particle_size",.034);
 auto*fx=obs_source_create("hypershader_transition","Boundary particles",cfg,nullptr);CHECK(fx);
 obs_transition_set_size(fx,W,H);obs_transition_set(fx,a);obs_source_inc_showing(fx);obs_set_output_source(0,fx);
 auto*p=obs_source_get_private_settings(fx);obs_data_set_string(p,"hypershader_builder_compile_path",path);obs_data_set_string(p,"hypershader_builder_compile_state","pending");obs_data_release(p);obs_source_update(fx,cfg);
 auto settle=[&](float t){obs_transition_set_manual_time(fx,t);Frame f;for(int i=0;i<4;i++){drainUI();f=capture(fx);std::this_thread::sleep_for(25ms);}CHECK(f.size()==W*H*4);return f;};
 bool ready=false;for(int i=0;i<100;i++){drainUI();capture(fx);std::this_thread::sleep_for(20ms);p=obs_source_get_private_settings(fx);std::string state=obs_data_get_string(p,"hypershader_builder_compile_state"),error=obs_data_get_string(p,"hypershader_builder_compile_error");obs_data_release(p);if(state=="failed"){std::cerr<<error<<std::endl;CHECK(false);}if(state=="succeeded"){ready=true;break;}}
 CHECK(ready);CHECK(obs_transition_start(fx,OBS_TRANSITION_MODE_MANUAL,5000,b));obs_transition_set_manual_torque(fx,0,0);
 CHECK(settle(.000001f)==A);
 for(int i=1;i<=10;i++)settle(i*.05f);
 // At fixed progress change outgoing scene color. Red pixels must now
 // originate exclusively from retained birth-time samples, not current A.
 Frame green=A;for(size_t i=0;i<green.size();i+=4){green[i]=8;green[i+1]=230;green[i+2]=25;}
 obs_enter_graphics();gs_texture_set_image(mutableA->texture,green.data(),W*4,false);obs_leave_graphics();
 auto detached=settle(.5f);
 auto redPixels=[](const Frame&f){size_t n=0;for(size_t i=0;i<f.size();i+=4)n+=f[i]>65&&f[i]>f[i+1]+15;return n;};
 size_t red=redPixels(detached);std::cout<<"DISINTEGRATION_CAPTURED_RED "<<red<<std::endl;CHECK(red>30);
 CHECK(detached==settle(.5f));
 // Disable rendering, not simulation. The base must use current inputs,
 // and switching rendering back restores exactly the held particles.
 obs_data_set_double(cfg,"param_particle_mix",0);obs_source_update(fx,cfg);
 auto plain=settle(.5f);CHECK(redPixels(plain)==0);
 // Render the original stateless preset on the same inputs. Zero debris
 // must be precisely the same erosion operation, not an approximate copy.
 auto*plainCfg=obs_data_create();obs_data_set_int(plainCfg,"preset",-1);obs_data_set_int(plainCfg,"preset_schema",2);
 const char*plainPath="shaders/root/vfx-lab/transition.vfx_ember_dissolve.effect";
 obs_data_set_string(plainCfg,"shader_file",plainPath);obs_data_set_double(plainCfg,"speed",0);obs_data_set_double(plainCfg,"param_edge_gain",0);
 auto*plainFx=obs_source_create("hypershader_transition","Plain erosion reference",plainCfg,nullptr);CHECK(plainFx);
 obs_transition_set_size(plainFx,W,H);obs_transition_set(plainFx,a);obs_source_inc_showing(plainFx);
 p=obs_source_get_private_settings(plainFx);obs_data_set_string(p,"hypershader_builder_compile_path",plainPath);obs_data_set_string(p,"hypershader_builder_compile_state","pending");obs_data_release(p);obs_source_update(plainFx,plainCfg);
 bool plainReady=false;for(int i=0;i<100;i++){drainUI();capture(plainFx);std::this_thread::sleep_for(20ms);p=obs_source_get_private_settings(plainFx);std::string state=obs_data_get_string(p,"hypershader_builder_compile_state");obs_data_release(p);CHECK(state!="failed");if(state=="succeeded"){plainReady=true;break;}}
 CHECK(plainReady&&obs_transition_start(plainFx,OBS_TRANSITION_MODE_MANUAL,5000,b));obs_transition_set_manual_torque(plainFx,0,0);obs_transition_set_manual_time(plainFx,.5f);
 Frame reference;for(int i=0;i<4;i++){drainUI();reference=capture(plainFx);std::this_thread::sleep_for(25ms);}
 CHECK(reference==plain);
 obs_source_dec_showing(plainFx);obs_transition_clear(plainFx);obs_source_remove(plainFx);obs_source_release(plainFx);obs_data_release(plainCfg);drainUI();
 std::cout<<"DISINTEGRATION_ZERO_DEBRIS_PARITY=1"<<std::endl;

 obs_data_set_double(cfg,"param_particle_mix",1);obs_source_update(fx,cfg);CHECK(settle(.5f)==detached);
 auto rewound=settle(.30f);CHECK(redPixels(rewound)==0);
 CHECK(settle(.999999f)==B);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(fx);obs_transition_clear(fx);obs_source_remove(fx);obs_source_release(fx);obs_data_release(cfg);obs_source_dec_showing(a);obs_source_dec_showing(b);obs_source_release(a);obs_source_release(b);drainUI();obs_wait_for_destroy_queue();obs_shutdown();
 std::cout<<"DISINTEGRATION_PASS=1"<<std::endl;
}
