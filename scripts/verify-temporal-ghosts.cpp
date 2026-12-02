#define main original_graph_test_main
#include "verify-two-buffer-graph.cpp"
#undef main
#include <algorithm>
#define CHECK(x) do{if(!(x)){std::cerr<<"GHOST_FAIL "<<__LINE__<<" "<<#x<<std::endl;std::_Exit(1);}}while(0)
int main(int argc,char**argv){
 CHECK(argc==3&&obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&vi)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t*mod=nullptr;CHECK(obs_open_module(&mod,argv[1],argv[2])==MODULE_SUCCESS&&obs_init_module(mod));
 auto*base=obs_source_create(source_info.id,"Temporal ghost fixture",nullptr,nullptr);CHECK(base&&active);
 auto pattern=[&](int center){Frame f(W*H*4,0);for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){auto i=4*(y*W+x);f[i+3]=255;if(center>=0&&std::abs(int(x)-center)<11&&y>45&&y<90)f[i]=f[i+1]=f[i+2]=255;}obs_enter_graphics();gs_texture_set_image(active->texture,f.data(),W*4,false);obs_leave_graphics();};
 pattern(-1);
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
 auto*filter=obs_source_create("hypershader_filter","Temporal ghosts",cfg,nullptr);CHECK(filter);obs_source_filter_add(base,filter);obs_source_inc_showing(base);
 const char*path="shaders/root/filter.temporal_ghosts.effect";
 auto*priv=obs_source_get_private_settings(filter);obs_data_set_string(priv,"hypershader_builder_compile_path",path);obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
 obs_data_set_string(cfg,"shader_file",path);obs_source_update(filter,cfg);
 auto step=[&](int n){Frame f;for(int i=0;i<n;i++){drain_ui();f=render(base);std::this_thread::sleep_for(34ms);}return f;};
 bool ready=false;for(int i=0;i<100;i++){step(1);priv=obs_source_get_private_settings(filter);std::string state=obs_data_get_string(priv,"hypershader_builder_compile_state");std::string error=obs_data_get_string(priv,"hypershader_builder_compile_error");obs_data_release(priv);if(state=="failed"){std::cerr<<error<<std::endl;CHECK(false);}if(state=="succeeded"){ready=true;break;}}
 CHECK(ready);
 auto*props=obs_source_properties(filter);CHECK(props&&obs_properties_get(props,"param_ghost_count")&&obs_properties_get(props,"param_spacing")&&obs_properties_get(props,"param_subject_only"));obs_properties_destroy(props);
 auto apply=[&](){obs_source_update(filter,cfg);};
 obs_data_set_double(cfg,"param_spacing",.18);obs_data_set_double(cfg,"param_decay",.83);obs_data_set_double(cfg,"param_effect_mix",1);obs_data_set_int(cfg,"param_ghost_count",4);apply();
 auto clear=[&](){obs_data_set_bool(cfg,"param_clear_ghosts",true);apply();step(3);obs_data_set_bool(cfg,"param_clear_ghosts",false);apply();};
 auto pixel=[&](const Frame&f,int x){CHECK(f.size()==W*H*4);return int(f[4*((H/2)*W+x)]);};
 auto energy=[&](const Frame&f){long total=0;for(size_t i=0;i<f.size();i+=4)total+=f[i];return total;};
 clear();pattern(25);step(7);pattern(70);step(6);pattern(115);step(6);pattern(160);step(6);pattern(205);auto trail=step(1);
 std::cout<<"GHOST_MULTITAP "<<pixel(trail,25)<<","<<pixel(trail,70)<<","<<pixel(trail,115)<<","<<pixel(trail,160)<<","<<pixel(trail,205)<<std::endl;
 CHECK(pixel(trail,205)>245&&pixel(trail,70)>20&&pixel(trail,115)>20&&pixel(trail,160)>20);
 // Capture an unchanged frame while paused; changing the tap count
 // removes distant ghosts without mutating the actual source.
 obs_data_set_double(cfg,"speed",0);apply();step(2);
 auto four=step(1);obs_data_set_int(cfg,"param_ghost_count",1);apply();
 auto one=step(2);CHECK(pixel(one,205)>245&&energy(one)<energy(four));
 obs_data_set_int(cfg,"param_ghost_count",4);apply();auto held=step(2);
 CHECK(held==step(3));
 obs_data_set_double(cfg,"speed",1);apply();
 std::cout<<"GHOST_TAPS four="<<energy(four)<<" one="<<energy(one)<<" freeze=1"<<std::endl;
 pattern(-1);auto early=energy(step(2)),later=energy(step(12)),expired=energy(step(30));
 std::cout<<"GHOST_DECAY "<<early<<" -> "<<later<<" -> "<<expired<<std::endl;CHECK(early>later&&later>expired&&expired==0);
 pattern(50);step(8);pattern(150);step(2);obs_data_set_bool(cfg,"param_clear_ghosts",true);apply();auto reset=step(3);CHECK(pixel(reset,50)==0&&pixel(reset,150)>245);
 obs_data_set_bool(cfg,"param_clear_ghosts",false);obs_data_set_bool(cfg,"param_subject_only",true);apply();pattern(80);step(8);pattern(170);auto missing=step(4);CHECK(pixel(missing,80)==0&&pixel(missing,170)>245);
 obs_source_dec_showing(base);obs_source_filter_remove(base,filter);obs_source_release(filter);obs_source_release(base);obs_data_release(cfg);drain_ui();obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();
 std::cout<<"GHOST_PASS=1"<<std::endl;
}
