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
 CHECK(argc==3);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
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
 obs_source_dec_showing(base);obs_source_filter_remove(base,filter);obs_source_release(filter);obs_source_release(base);obs_data_release(cfg);drain_ui();obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();
 std::cout<<"PARTICLE_PASS=1"<<std::endl;
}
