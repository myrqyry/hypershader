#define main graph_fixture_main
#include "verify-two-buffer-graph.cpp"
#undef main
#define CHECK(x) do {if(!(x)){fprintf(stderr,"STACK_FILTER_FAIL %d: %s\n",__LINE__,#x);std::_Exit(1);}}while(0)
int main(int argc,char**argv){
 CHECK(argc==4);CHECK(obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t*m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 auto*source=obs_source_create("hyper_pframe_test_source","Stack source",nullptr,nullptr);CHECK(source&&active);
 auto*cfg=obs_data_create();obs_data_set_string(cfg,"shader_file",argv[3]);auto*filter=obs_source_create("hypershader_filter","Stack filter",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(source,filter);obs_source_inc_showing(source);
 auto fill=[&](unsigned a){Frame f(W*H*4);for(size_t i=0;i<f.size();i+=4){f[i]=192*a/255;f[i+1]=100*a/255;f[i+2]=48*a/255;f[i+3]=a;}
 obs_enter_graphics();gs_texture_set_image(active->texture,f.data(),W*4,false);obs_leave_graphics();return f;};
 auto draw=[&](){auto f=render(source);drain_ui();CHECK(f.size()==W*H*4);return f;};
 auto set=[&](const char*key,double value){obs_data_set_double(cfg,key,value);obs_source_update(filter,cfg);};
 auto input=fill(255);Frame styled;
 for(int i=0;i<150;i++){styled=draw();if(diff(input,styled)>1000)break;std::this_thread::sleep_for(20ms);}
 CHECK(diff(input,styled)>1000);
 set("param_stack_mix",0);CHECK(draw()==input);
 set("param_stack_mix",1);CHECK(draw()==styled);
 auto partial=fill(128);auto result=draw();CHECK(diff(partial,result)>100);
 for(size_t i=0;i<result.size();i+=4){CHECK(abs(int(result[i+3])-128)<=1);for(int c=0;c<3;c++)CHECK(result[i+c]<=result[i+3]+1);}
 auto transparent=fill(0);CHECK(draw()==transparent);
 set("param_stack_mix",0);CHECK(draw()==transparent);
 printf("STACK_FILTER_PASS dry=exact restore=exact transparent=exact partial_alpha=preserved\n");
 obs_source_dec_showing(source);obs_source_filter_remove(source,filter);obs_source_release(filter);obs_source_release(source);obs_data_release(cfg);drain_ui();obs_queue_task(OBS_TASK_DESTROY,+[](void*){},nullptr,true);obs_shutdown();return 0;
}
