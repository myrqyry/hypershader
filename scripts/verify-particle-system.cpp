#define main original_graph_test_main
#include "verify-two-buffer-graph.cpp"
#undef main
#include <cmath>
#define CHECK(x) do { if(!(x)){std::cerr<<"PARTICLE_FAIL line "<<__LINE__<<": "<<#x<<std::endl;std::_Exit(1);} } while(0)
struct Moment {int n=0;double x=0,y=0;};
static Moment measure(const Frame &f){
 CHECK(f.size()==W*H*4);Moment m;
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  size_t i=4*(y*W+x);if(f[i]>25||f[i+1]>25||f[i+2]>25){m.n++;m.x+=x;m.y+=y;}
 }
 if(m.n){m.x/=m.n;m.y/=m.n;}return m;
}
int main(int argc,char**argv){
 CHECK(argc==5);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_audio_info audio{};audio.samples_per_sec=48000;audio.speakers=SPEAKERS_STEREO;CHECK(obs_reset_audio(&audio));
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t *mod=nullptr;CHECK(obs_open_module(&mod,argv[1],argv[2])==MODULE_SUCCESS&&obs_init_module(mod));
 auto*base=obs_source_create("hyper_pframe_test_source","Particle fixture",nullptr,nullptr);CHECK(base&&active);
 Frame black(W*H*4,0);for(size_t i=3;i<black.size();i+=4)black[i]=255;
 obs_enter_graphics();gs_texture_set_image(active->texture,black.data(),W*4,false);obs_leave_graphics();
 auto*cfg=obs_data_create();
 obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
 auto*filter=obs_source_create("hypershader_filter","Particle filter",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(base,filter);obs_source_inc_showing(base);
 const char *path="shaders/root/filter.particle_fountain.effect";
 auto*p=obs_source_get_private_settings(filter);obs_data_set_string(p,"hypershader_builder_compile_path",path);obs_data_set_string(p,"hypershader_builder_compile_state","pending");obs_data_release(p);
 obs_data_set_string(cfg,"shader_file",path);obs_source_update(filter,cfg);
 auto step=[&](int frames){Frame f;for(int i=0;i<frames;i++){drain_ui();f=render(base);std::this_thread::sleep_for(34ms);}return f;};
 bool ready=false;
 for(int i=0;i<120;i++){step(1);p=obs_source_get_private_settings(filter);std::string state=obs_data_get_string(p,"hypershader_builder_compile_state");std::string error=obs_data_get_string(p,"hypershader_builder_compile_error");obs_data_release(p);if(state=="failed"){std::cerr<<error<<std::endl;CHECK(false);}if(state=="succeeded"){ready=true;break;}}
 CHECK(ready);
 // The simulation retains two RGBA16F state textures. The presentation
 // pass has no temporal dependency and owns one RGBA16F sprite texture.
 step(3);
 const long long expected=3LL*W*H*4+4+2LL*((W+7)/8)*((H+7)/8)*8+8LL*((W+3)/4)*((H+3)/4);
 const auto reserved=graphReservation(filter,"reserved_bytes");
 std::cout<<"PARTICLE_RESERVATION bytes="<<reserved<<" expected="<<expected<<std::endl;
 CHECK(reserved==expected);

 auto*extra=obs_source_properties(filter);
 for(auto key:{"param_emitter2_rate","param_emitter_shape","param_collision_mode","param_turbulence","param_sprite_texture","param_alpha_curve_mid","param_audio_emit_gain"})CHECK(obs_properties_get(extra,key));
 CHECK(obs_property_visible(obs_properties_get(extra,"channel0_group"))&&obs_property_visible(obs_properties_get(extra,"audio_source")));
 obs_properties_destroy(extra);
 auto*props=obs_source_properties(filter);CHECK(props&&obs_properties_get(props,"param_emission_rate")&&obs_properties_get(props,"param_gravity_y")&&obs_properties_get(props,"param_lifetime")&&obs_properties_get(props,"param_particle_size"));obs_properties_destroy(props);
 auto set=[&](const char*k,double x){obs_data_set_double(cfg,k,x);obs_source_update(filter,cfg);};
 set("param_emission_rate",64);set("param_lifetime",1.2);set("param_particle_size",.025);set("param_launch_speed",.35);set("param_spread",0);set("param_gravity_y",0);set("param_drag",0);set("param_emitter_x",.5);set("param_emitter_y",.65);set("param_emitter_radius",0);
 auto f=step(30);auto m=measure(f);std::cout<<"PARTICLE_EMISSION "<<m.n<<" centroid "<<m.x<<","<<m.y<<std::endl;CHECK(m.n>10&&m.y<H*.63);
 set("param_emission_rate",0);
 auto early=measure(step(4));auto expired=measure(step(45));
 std::cout<<"PARTICLE_EXPIRY "<<early.n<<" -> "<<expired.n<<std::endl;CHECK(early.n>0&&expired.n==0);
 set("param_emission_rate",64);set("param_gravity_y",1.4);auto falling=measure(step(30));
 std::cout<<"PARTICLE_GRAVITY "<<falling.n<<" centroid "<<falling.y<<std::endl;CHECK(falling.n>10&&falling.y>m.y+5);
 auto frozen=step(3);obs_data_set_double(cfg,"speed",0);obs_source_update(filter,cfg);step(2);auto a=step(1),b=step(5);CHECK(a==b);
 obs_data_set_double(cfg,"speed",1);obs_source_update(filter,cfg);
 obs_data_set_bool(cfg,"param_clear_particles",true);obs_source_update(filter,cfg);CHECK(measure(step(3)).n==0);
 auto clear=[&](){obs_data_set_bool(cfg,"param_clear_particles",true);obs_source_update(filter,cfg);step(3);obs_data_set_bool(cfg,"param_clear_particles",false);obs_source_update(filter,cfg);};
 auto seti=[&](const char*k,int x){obs_data_set_int(cfg,k,x);obs_source_update(filter,cfg);};
 auto sides=[&](const Frame&f){int l=0,r=0;for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){auto i=4*(y*W+x);if(f[i]>25||f[i+1]>25||f[i+2]>25){if(x<W*.4)l++;if(x>W*.6)r++;}}return std::pair<int,int>(l,r);};
 set("param_emitter_x",.23);set("param_emitter_y",.5);set("param_emitter2_x",.77);set("param_emitter2_y",.5);
 set("param_emission_rate",120);set("param_emitter2_rate",120);set("param_launch_speed",0);set("param_emitter2_speed",0);set("param_gravity_y",0);set("param_lifetime",3);set("param_life_jitter",0);set("param_fade_in",0);set("param_fade_out",.01);set("param_end_size",1);
 set("param_emitter_radius",0);set("param_emitter2_radius",0);clear();
 auto dual=sides(step(30));std::cout<<"PARTICLE_DUAL "<<dual.first<<","<<dual.second<<std::endl;CHECK(dual.first>20&&dual.second>20);
 set("param_emitter2_rate",0);clear();auto single=sides(step(30));CHECK(single.first>20&&single.second==0);
 // Same static birth center; rectangle distributes particles more widely than point.
 set("param_emitter_x",.5);set("param_emitter_radius",.16);seti("param_emitter_shape",1);clear();
 auto point=measure(step(30));seti("param_emitter_shape",3);clear();auto rectangle=measure(step(35));
 std::cout<<"PARTICLE_SHAPE "<<point.n<<" -> "<<rectangle.n<<std::endl;CHECK(rectangle.n>point.n*2);
 seti("param_emitter_shape",0);clear();auto disk=measure(step(35));CHECK(disk.n>point.n*2);
 seti("param_emitter_shape",2);clear();auto ring=step(35);
 auto center=4*((H/2)*W+W/2);CHECK(measure(ring).n>point.n*2&&ring[center]<10&&ring[center+1]<10&&ring[center+2]<10);
 seti("param_emitter_shape",4);clear();auto line=step(35);int outer=0;
 for(unsigned y=0;y<H;y++)if(y<H*.43||y>H*.57)for(unsigned x=0;x<W;x++){auto i=4*(y*W+x);outer+=line[i]>25||line[i+1]>25||line[i+2]>25;}
 std::cout<<"PARTICLE_SHAPES disk="<<disk.n<<" ring="<<measure(ring).n<<" line="<<measure(line).n<<" line_outer="<<outer<<std::endl;
 CHECK(measure(line).n>point.n&&outer==0);

 // Downward launch, rectangular boundary vs unrestricted flight.
 seti("param_emitter_shape",1);set("param_emitter_radius",0);set("param_launch_speed",.7);set("param_launch_direction",.5);
 set("param_collision_center_y",.5);set("param_collision_half_y",.2);set("param_collision_half_x",.45);
 set("param_bounce",1);seti("param_collision_mode",1);clear();auto bounded=step(30);int below=0;
 for(unsigned y=unsigned(H*.78);y<H;y++)for(unsigned x=0;x<W;x++){auto i=4*(y*W+x);below+=bounded[i]>25||bounded[i+1]>25||bounded[i+2]>25;}
 seti("param_collision_mode",0);clear();auto free=step(30);int freeBelow=0;
 for(unsigned y=unsigned(H*.78);y<H;y++)for(unsigned x=0;x<W;x++){auto i=4*(y*W+x);freeBelow+=free[i]>25||free[i+1]>25||free[i+2]>25;}
 std::cout<<"PARTICLE_COLLISION "<<below<<" vs "<<freeBelow<<std::endl;CHECK(below==0&&freeBelow>10&&measure(bounded).n>0);
 seti("param_collision_mode",2);clear();auto floor=step(30);int floorBelow=0;
 for(unsigned y=unsigned(H*.78);y<H;y++)for(unsigned x=0;x<W;x++){auto i=4*(y*W+x);floorBelow+=floor[i]>25||floor[i+1]>25||floor[i+2]>25;}
 CHECK(floorBelow==0&&measure(floor).n>0);seti("param_collision_mode",0);

 // Turbulence introduces spatial displacement from a point at zero velocity.
 set("param_launch_speed",0);set("param_turbulence",0);clear();auto calm=measure(step(30));
 set("param_turbulence",2);clear();auto windy=measure(step(40));
 std::cout<<"PARTICLE_TURBULENCE "<<calm.n<<" -> "<<windy.n<<std::endl;CHECK(windy.n>calm.n);
 set("param_turbulence",0);clear();step(20);
 // Freeze before changing purely visual lifetime controls and sprite texture.
 obs_data_set_double(cfg,"speed",0);obs_source_update(filter,cfg);step(3);auto opaque=measure(step(2));
 set("param_alpha_curve_start",0);set("param_alpha_curve_mid",0);set("param_alpha_curve_end",0);
 CHECK(measure(step(3)).n==0&&opaque.n>0);
 set("param_alpha_curve_start",1);set("param_alpha_curve_mid",1);set("param_alpha_curve_end",1);
 auto normal=step(3);CHECK(measure(normal).n>0);
 seti("param_sprite_texture",1);obs_data_set_int(cfg,"channel0_type",1);obs_data_set_string(cfg,"channel0_file",argv[3]);obs_source_update(filter,cfg);
 bool texture=false;
 for(int j=0;j<45;j++){auto img=step(1);if(measure(img).n==0){texture=true;break;}}
 // Transparent image extinguishes sprites; removal restores procedural fallback.
 CHECK(texture);
 for(auto k:{"param_color_r","param_color_g","param_color_b","param_end_r","param_end_g","param_end_b"})set(k,1);
 obs_data_set_string(cfg,"channel0_file",argv[4]);obs_source_update(filter,cfg);bool colored=false;
 for(int j=0;j<45;j++){auto img=step(1);int red=0;for(size_t i=0;i+3<img.size();i+=4)red+=img[i]>60&&img[i+1]<10&&img[i+2]<10;if(red>10){colored=true;break;}}
 CHECK(colored);
 obs_data_set_int(cfg,"channel0_type",0);obs_source_update(filter,cfg);bool restored=false;
 for(int j=0;j<45;j++){if(measure(step(1)).n>0){restored=true;break;}}CHECK(restored);
 std::cout<<"PARTICLE_TEXTURE transparent=1 rgb=1 restored=1"<<std::endl;
 obs_data_set_double(cfg,"speed",1);obs_source_update(filter,cfg);
 // Real PCM source, no emission baseline; sound alone creates births.
 obs_source_info audioInfo{};audioInfo.id="hs_particle_pcm_fixture";audioInfo.type=OBS_SOURCE_TYPE_INPUT;audioInfo.output_flags=OBS_SOURCE_AUDIO;
 audioInfo.get_name=+[](void*){return "Particle PCM";};audioInfo.create=+[](obs_data_t*,obs_source_t*)->void*{return new int(1);};audioInfo.destroy=+[](void*p){delete static_cast<int*>(p);};
 obs_register_source(&audioInfo);auto* tone=obs_source_create("hs_particle_pcm_fixture","Particle Test Tone",nullptr,nullptr);CHECK(tone);
 obs_source_inc_showing(tone);obs_set_output_source(1,tone);
 obs_data_set_string(cfg,"audio_source","Particle Test Tone");obs_data_set_int(cfg,"input_mode",0);obs_data_set_bool(cfg,"enable_sound",true);obs_source_update(filter,cfg);
 set("param_emission_rate",0);set("param_audio_emit_gain",120);seti("param_audio_emit_mode",1);clear();
 double phase=0;auto pcm=[&](int n,bool on){Frame f;for(int i=0;i<n;i++){
 float samples[1600];for(auto &x:samples){x=on?.8f*std::sin(phase):0;phase+=6.2831853*220/48000;}
 obs_source_audio a{};a.frames=1600;a.samples_per_sec=48000;a.speakers=SPEAKERS_STEREO;a.format=AUDIO_FORMAT_FLOAT_PLANAR;a.timestamp=os_gettime_ns();a.data[0]=a.data[1]=(uint8_t*)samples;obs_source_output_audio(tone,&a);f=step(1);}return f;};
 auto silent=measure(pcm(35,false)),loud=measure(pcm(65,true));
 std::cout<<"PARTICLE_AUDIO "<<silent.n<<" -> "<<loud.n<<std::endl;CHECK(silent.n==0&&loud.n>10);
 obs_data_set_string(cfg,"audio_source","");obs_source_update(filter,cfg);obs_set_output_source(1,nullptr);obs_source_dec_showing(tone);obs_source_release(tone);
 obs_source_dec_showing(base);obs_source_filter_remove(base,filter);obs_source_release(filter);obs_source_release(base);obs_data_release(cfg);drain_ui();obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();
 std::cout<<"PARTICLE_PASS=1"<<std::endl;
}
