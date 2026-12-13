// Verify interactive controls and premultiplied-alpha behavior through libobs.
#define main graph_fixture_main
#include "verify-two-buffer-graph.cpp"
#undef main
#define CHECK(x) do {if(!(x)){fprintf(stderr,"PBR_SPHERE_FAIL line %d: %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
static obs_property_t* findProperty(obs_properties_t* props,const char* key){
 if(!props)return nullptr;
 if(auto*p=obs_properties_get(props,key))return p;
 for(auto*p=obs_properties_first(props);p;obs_property_next(&p)){
  if(obs_property_get_type(p)==OBS_PROPERTY_GROUP)
   if(auto*found=findProperty(obs_property_group_content(p),key))return found;
 }
 return nullptr;
}
int main(int argc,char**argv){
 CHECK(argc==4);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t*m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 auto*source=obs_source_create("hyper_pframe_test_source","PBR sphere source",nullptr,nullptr);CHECK(source&&active);
 auto*cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);auto*filter=obs_source_create("hypershader_filter","PBR sphere",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(source,filter);obs_source_inc_showing(source);
 auto fill=[&](unsigned a){Frame f(W*H*4);for(size_t i=0;i<f.size();i+=4){f[i]=192*a/255;f[i+1]=100*a/255;f[i+2]=48*a/255;f[i+3]=a;}
 obs_enter_graphics();gs_texture_set_image(active->texture,f.data(),W*4,false);obs_leave_graphics();return f;};
 auto draw=[&](){auto f=render(source);drain_ui();CHECK(f.size()==W*H*4);return f;};
 auto set=[&](const char*key,double value){obs_data_set_double(cfg,key,value);obs_source_update(filter,cfg);};
 auto live=[&](){calldata_t c;calldata_init(&c);CHECK(proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_graph_bake_stats_v1",&c));auto n=calldata_int(&c,"live_draws");calldata_free(&c);return n;};
 auto input=fill(255);
 for(int i=0;i<150&&live()<2;i++){draw();std::this_thread::sleep_for(20ms);}CHECK(live()>=2);
 auto base=draw();CHECK(diff(input,base)>1000);
 for(int k=0;k<4;k++)CHECK(base[k]==input[k]);
 auto*props=obs_source_properties(filter);CHECK(props);
 for(auto*key:{"param_pbr_mix","param_pbr_metal","param_pbr_rough","param_pbr_coat","param_pbr_angle","param_pbr_intensity"})CHECK(findProperty(props,key));
 const bool layered=findProperty(props,"param_layer_gradient")!=nullptr;
 if(layered){CHECK(findProperty(props,"param_layer_texture"));CHECK(findProperty(props,"param_layer_rim"));}
 obs_properties_destroy(props);
 if(layered){
  set("param_layer_gradient",0);auto gradient=draw();CHECK(diff(base,gradient)>100);
  set("param_layer_texture",0);auto texture=draw();CHECK(diff(gradient,texture)>100);
  set("param_layer_rim",0);auto rim=draw();CHECK(diff(texture,rim)>100);
  set("param_layer_gradient",0.35);set("param_layer_texture",0.25);set("param_layer_rim",0.4);
  CHECK(draw()==base);
  printf("LAYER_CONTROLS_PASS controls=3 independent_changes=3 restored=exact\n");
 }
 set("param_pbr_rough",0.8);auto rough=draw();CHECK(diff(base,rough)>100);
 set("param_pbr_metal",1);auto metal=draw();CHECK(diff(rough,metal)>100);
 set("param_pbr_coat",1);auto coat=draw();CHECK(diff(metal,coat)>100);
 set("param_pbr_angle",-60);auto angle=draw();CHECK(diff(coat,angle)>100);
 set("param_pbr_intensity",0);auto dark=draw();CHECK(diff(angle,dark)>100);
 set("param_pbr_mix",0);CHECK(draw()==input);
 set("param_pbr_mix",1);set("param_pbr_intensity",3.2);
 fill(0);auto transparent=draw();for(auto x:transparent)CHECK(x==0);
 fill(128);auto mixed=draw();for(size_t i=0;i<mixed.size();i+=4){CHECK(abs(int(mixed[i+3])-128)<=1);for(int k=0;k<3;k++)CHECK(mixed[i+k]<=mixed[i+3]+1);}
 printf("PBR_SPHERE_PASS controls=6 changed_rgb_channels=%zu dry=exact transparent=exact alpha=preserved\n",diff(input,base));
 obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_data_release(cfg);drain_ui();
 obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
