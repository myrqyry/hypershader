// Native preset picker switch regression, optionally with actual upstream plugins.
#define main old_graph_main
#include "verify-two-buffer-graph.cpp"
#undef main
#define CHECK(x) do{if(!(x)){fprintf(stderr,"SWITCH_FAIL %d %s\n",__LINE__,#x);std::fflush(stderr);std::_Exit(1);}}while(0)
int main(int argc,char**argv){
 CHECK((argc==3||argc==5||argc==7)&&obs_startup("en-US",nullptr,nullptr));obs_set_ui_task_handler(queue_ui);
 obs_audio_info a{};a.samples_per_sec=48000;a.speakers=SPEAKERS_STEREO;CHECK(obs_reset_audio(&a));
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;v.base_width=v.output_width=1920;v.base_height=v.output_height=1080;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 CHECK(obs_reset_video(&v)==OBS_VIDEO_SUCCESS);obs_register_source(&source_info);
 obs_module_t*m=nullptr;CHECK(obs_open_module(&m,argv[1],argv[2])==MODULE_SUCCESS);CHECK(obs_init_module(m));
 if(argc>=5){obs_module_t*sight=nullptr;CHECK(obs_open_module(&sight,argv[3],argv[4])==MODULE_SUCCESS);CHECK(obs_init_module(sight));}
 if(argc==7){obs_module_t*emu=nullptr;CHECK(obs_open_module(&emu,argv[5],argv[6])==MODULE_SUCCESS);CHECK(obs_init_module(emu));}
 auto*src=obs_source_create("hyper_pframe_test_source","Switch fixture",nullptr,nullptr);CHECK(src&&active);active->width=1280;active->height=720;
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"preset",1);obs_data_set_int(cfg,"preset_schema",2);obs_data_set_bool(cfg,"sight_use_tracking",true);obs_data_set_string(cfg,"shader_category","all");
 obs_source_t *emu=nullptr,*tracking=nullptr;
 if(argc==7){
   auto*cfg=obs_data_create();
   obs_data_set_int(cfg,"mode",10);
   obs_data_set_double(cfg,"bloom_threshold",.82);obs_data_set_double(cfg,"bloom_intensity",.95);
   obs_data_set_double(cfg,"bloom_radius",26);obs_data_set_double(cfg,"bloom_softness",.18);
   obs_data_set_double(cfg,"bloom_dust_amount",.025);obs_data_set_double(cfg,"bloom_ghost_amount",.08);
   emu=obs_source_create("emulens","Switch bloom fixture",cfg,nullptr);obs_data_release(cfg);CHECK(emu);
   obs_source_filter_add(src,emu);
   cfg=obs_data_create();
   obs_data_set_int(cfg,"face_inference_edge",640);obs_data_set_bool(cfg,"face_perceptual_dedup",true);
   obs_data_set_int(cfg,"face_face_quality_mode",2);obs_data_set_bool(cfg,"face_draw_overlay",false);
   tracking=obs_source_create("lll.sight.unified_tracking_filter","Switch tracking fixture",cfg,nullptr);
   obs_data_release(cfg);CHECK(tracking);obs_source_filter_add(src,tracking);
 }
 auto*filter=obs_source_create("hypershader_filter","Switch filter",cfg,nullptr);CHECK(filter);
 obs_source_filter_add(src,filter);obs_source_inc_showing(src);obs_set_output_source(0,src);
 obs_enter_graphics();auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);obs_leave_graphics();CHECK(rt);
 auto draw=[&](){obs_enter_graphics();gs_texrender_reset(rt);CHECK(gs_texrender_begin(rt,1920,1080));gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,1920,0,1080,-100,100);obs_source_video_render(src);gs_matrix_pop();gs_projection_pop();gs_texrender_end(rt);obs_leave_graphics();drain_ui();std::this_thread::sleep_for(20ms);};
 for(int j=0;j<3;j++){
  for(const char*path:{"shaders/root/tessera/filter.tessera_tracking_ink.effect","shaders/root/filter.voronoi_assembly.effect"}){
   fprintf(stderr,"SWITCH %s\n",path);
   auto*props=obs_source_properties(filter);CHECK(props);
   auto*picker=obs_properties_get(props,"preset");CHECK(picker);
   const char*name=strstr(path,"voronoi")?"Voronoi Assembly":"Tracking Ink";
   long long id=0;
   for(size_t i=0;i<obs_property_list_item_count(picker);i++){
     const char*label=obs_property_list_item_name(picker,i);
     if(label&&strstr(label,name)&&!strstr(label,"Transition"))id=obs_property_list_item_int(picker,i);
   }
   CHECK(id!=0);
   auto*s=obs_source_get_settings(filter);obs_data_set_int(s,"preset",id);
   CHECK(obs_property_modified(picker,s));
   std::string selected=obs_data_get_string(s,"shader_file");fprintf(stderr,"SELECTED %s\n",selected.c_str());CHECK(selected.find(path)!=std::string::npos);
   obs_source_update(filter,s);obs_data_release(s);obs_properties_destroy(props);
   bool loaded=false;
   for(int i=0;i<120;i++){draw();auto*p=obs_source_get_private_settings(filter);std::string status=obs_data_get_string(p,"hypershader_live_state"),live=obs_data_get_string(p,"hypershader_live_path");obs_data_release(p);if(status=="ready"&&live==selected){loaded=true;break;}CHECK(status!="failed");}
   CHECK(loaded);
   for(int i=0;i<12;i++){draw();if(i%5==0){auto*p=obs_source_properties(filter);CHECK(p);obs_properties_destroy(p);}}
   fprintf(stderr,"SWITCH_PASS %s\n",path);
  }
 }
 obs_enter_graphics();gs_texrender_destroy(rt);obs_leave_graphics();
 obs_set_output_source(0,nullptr);obs_source_filter_remove(src,filter);obs_source_release(filter);if(tracking){obs_source_filter_remove(src,tracking);obs_source_release(tracking);}if(emu){obs_source_filter_remove(src,emu);obs_source_release(emu);}obs_source_dec_showing(src);obs_source_release(src);obs_data_release(cfg);drain_ui();obs_wait_for_destroy_queue();obs_shutdown();return 0;
}
