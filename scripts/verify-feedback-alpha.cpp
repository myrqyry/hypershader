// Actual OBS filter composition, including partially transparent source edges.
#define main shipped_main
#include "verify-shipped-shaders.cpp"
#undef main
static void* mixed(obs_data_t*,obs_source_t*) {
 auto*f=new Fixture;Frame data(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  size_t i=(y*W+x)*4;unsigned a=x<W/4?0:x<W/2?64:x<3*W/4?128:255;
  unsigned colors[]={230u,90u,190u};
  for(int c=0;c<3;c++)data[i+c]=a?colors[c]:0;
  data[i+3]=a;
 }
 const uint8_t*p=data.data();obs_enter_graphics();f->texture=gs_texture_create(W,H,GS_RGBA,1,&p,0);obs_leave_graphics();return f;
}
int main(int argc,char**argv){
 if(argc!=4||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_source_info fixture{};fixture.id="hs_feedback_alpha_input";fixture.type=OBS_SOURCE_TYPE_INPUT;fixture.output_flags=OBS_SOURCE_VIDEO;
 fixture.get_name=fixtureName;fixture.create=mixed;fixture.destroy=destroy;fixture.get_width=width;fixture.get_height=height;fixture.video_render=render;obs_register_source(&fixture);
 obs_module_t*m=nullptr;if(obs_open_module(&m,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(m))return 4;
 auto*src=obs_source_create(fixture.id,"Mixed alpha",nullptr,nullptr);obs_source_inc_showing(src);
 auto ref=capture(src);
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
 auto*f=obs_source_create("hypershader_filter","Feedback alpha",cfg,nullptr);obs_data_release(cfg);if(!f)return 5;
 obs_source_filter_add(src,f);obs_set_output_source(0,src);
 std::string name=argv[3],path="shaders/root/"+name+".effect";
 auto*priv=obs_source_get_private_settings(f);obs_data_set_string(priv,"hypershader_builder_compile_path",path.c_str());obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
 const char*key=name=="optical_halation"?"param_bloom_intensity":name=="ink_reaction_buffers"?"param_source_mix":"param_effect_mix";
 bool reverse=name=="ink_reaction_buffers";
 cfg=obs_source_get_settings(f);obs_data_set_string(cfg,"shader_file",path.c_str());obs_data_set_double(cfg,key,reverse?1:0);obs_source_update(f,cfg);obs_data_release(cfg);
 auto wait=[&](int frames){Frame out;for(int i=0;i<frames;i++){drainUI();out=capture(src);std::this_thread::sleep_for(18ms);}return out;};
 auto dry=wait(60);
 priv=obs_source_get_private_settings(f);std::string state=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);
 cfg=obs_source_get_settings(f);obs_data_set_double(cfg,key,reverse?0:1);
 if(name=="optical_halation")obs_data_set_double(cfg,"param_bloom_threshold",0.2);obs_source_update(f,cfg);obs_data_release(cfg);
 auto wet=wait(45);
 unsigned dryBad=0,alphaBad=0,rangeBad=0,changed=0;
 if(ref.size()!=W*H*4||dry.size()!=ref.size()||wet.size()!=ref.size())return 6;
 for(size_t i=0;i<ref.size();i+=4){
  for(int c=0;c<4;c++)dryBad+=abs(int(ref[i+c])-int(dry[i+c]))>2;
  alphaBad+=abs(int(wet[i+3])-int(ref[i+3]))>1;
  for(int c=0;c<3;c++){rangeBad+=int(wet[i+c])>int(wet[i+3])+1;changed+=abs(int(wet[i+c])-int(ref[i+c]))>8;}
 }
 bool pass=state=="succeeded"&&dryBad==0&&alphaBad==0&&rangeBad==0&&changed>W*H/4;
 if(name=="filter.afterimage_press"){
  auto compose=[&](double base,double effect,int mode){
   auto*s=obs_source_get_settings(f);obs_data_set_double(s,"compose_base_opacity",base);obs_data_set_double(s,"compose_effect_opacity",effect);obs_data_set_int(s,"compose_blend_mode",mode);obs_source_update(f,s);obs_data_release(s);return wait(20);
  };
  // Freeze the artistic output to the input for deterministic composition.
  auto*s=obs_source_get_settings(f);obs_data_set_double(s,key,0);obs_source_update(f,s);obs_data_release(s);
  auto baseOnly=compose(1,0,0),effectOnly=compose(0,1,0),half=compose(0,.5,0),over=compose(1,.5,0);
  if(baseOnly.size()!=ref.size()||effectOnly.size()!=ref.size()||half.size()!=ref.size()||over.size()!=ref.size())return 7;
  unsigned compositionBad=0;
  for(size_t i=0;i<ref.size();i+=4){
   double a=ref[i+3]/255.0,combined=1+.5*(1-a);
   for(int c=0;c<4;c++){
    compositionBad+=std::abs(int(baseOnly[i+c])-int(ref[i+c]))>2;
    compositionBad+=std::abs(int(effectOnly[i+c])-int(ref[i+c]))>2;
    compositionBad+=std::abs(int(half[i+c])-ref[i+c]*.5)>2;
    compositionBad+=std::abs(int(over[i+c])-ref[i+c]*combined)>2;
   }
  }
  auto*p=obs_source_properties(f);bool reserved=p&&!obs_properties_get(p,"param_hs_history_associated");if(p)obs_properties_destroy(p);
  auto restored=compose(1,1,0);
  bool restore=restored==dry;
  std::cout<<"AFTERIMAGE_COMPOSE errors="<<compositionBad<<" restore="<<restore<<" reserved="<<reserved<<" PASS="<<(compositionBad==0&&restore&&reserved)<<std::endl;
  pass&=compositionBad==0&&restore&&reserved;
 }

 auto sample=[&](const Frame&x){size_t i=(H/2*W+5*W/8)*4;return std::to_string(x[i])+","+std::to_string(x[i+1])+","+std::to_string(x[i+2])+","+std::to_string(x[i+3]);};
 std::cout<<"FEEDBACK_ALPHA "<<name<<" compile="<<state<<" dry_bad="<<dryBad<<" alpha_bad="<<alphaBad<<" bounds_bad="<<rangeBad<<" changed="<<changed<<" sample_ref="<<sample(ref)<<" dry="<<sample(dry)<<" wet="<<sample(wet)<<" PASS="<<pass<<std::endl;
 obs_set_output_source(0,nullptr);obs_source_filter_remove(src,f);obs_source_release(f);obs_source_dec_showing(src);obs_source_release(src);drainUI();obs_wait_for_destroy_queue();obs_shutdown();return pass?0:1;
}
