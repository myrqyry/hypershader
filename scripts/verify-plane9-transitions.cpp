#define main hs_shipped_catalog_main
#include "verify-shipped-shaders.cpp"
#undef main
#include <fstream>
#include <cstdlib>
#include <cmath>
static void* transitionFixture(obs_data_t* cfg,obs_source_t*){
 auto*f=new Fixture;Frame frame(W*H*4);bool b=obs_data_get_bool(cfg,"fixture_b");
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  size_t i=(y*W+x)*4;bool tile=(x/13+y/11)%2;
  frame[i]=b?25+x*70/W:130+x*120/W;
  frame[i+1]=b?100+y*150/H:20+y*65/H;
  frame[i+2]=b?(tile?240:110):(tile?65:15);frame[i+3]=255;
 }
 const uint8_t*p=frame.data();obs_enter_graphics();f->texture=gs_texture_create(W,H,GS_RGBA,1,&p,0);obs_leave_graphics();return f;
}
static size_t delta(const Frame&a,const Frame&b,int tolerance=5){
 if(a.size()!=W*H*4||b.size()!=a.size())return W*H;
 size_t n=0;for(size_t i=0;i<a.size();i+=4)n+=std::abs(int(a[i])-int(b[i]))>tolerance||std::abs(int(a[i+1])-int(b[i+1]))>tolerance||std::abs(int(a[i+2])-int(b[i+2]))>tolerance;return n;
}
static void preview(const std::string&name,const Frame&frame){
 const char*dir=std::getenv("HS_PLANE9_PREVIEW_DIR");if(!dir||frame.size()!=W*H*4)return;
 std::ofstream f(fs::path(dir)/(name+".ppm"),std::ios::binary);f<<"P6\n"<<W<<" "<<H<<"\n255\n";
 for(size_t i=0;i<frame.size();i+=4)f.write(reinterpret_cast<const char*>(frame.data()+i),3);
}
int main(int argc,char**argv){
 if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_source_info fixture{};fixture.id="hs_plane9_transition_fixture";fixture.type=OBS_SOURCE_TYPE_INPUT;fixture.output_flags=OBS_SOURCE_VIDEO;fixture.get_name=fixtureName;fixture.create=transitionFixture;fixture.destroy=destroy;fixture.get_width=width;fixture.get_height=height;fixture.video_render=render;obs_register_source(&fixture);
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*opts=obs_data_create();auto*a=obs_source_create(fixture.id,"A",opts,nullptr);obs_data_set_bool(opts,"fixture_b",true);auto*b=obs_source_create(fixture.id,"B",opts,nullptr);obs_data_release(opts);
 obs_source_inc_showing(a);obs_source_inc_showing(b);
 Frame A=capture(a),B=capture(b),blend=A;for(size_t i=0;i<blend.size();i++)blend[i]=(int(A[i])+int(B[i]))/2;
 bool all=A.size()==W*H*4&&B.size()==A.size()&&delta(A,B)>W*H/2;std::vector<Frame> mids;
 for(const std::string name:{"burn","shatter","cube_switch","swirl_grid","water","shockwave","crumble","cylinder","banded_swirl","pixelate","bars","blinds","block","circle_reveal","circle_stretch","clock_swipe","close_horizontal","column","crossfade","cube","dissolve","dropfade","erode","explode","line_reveal","lines","pour","radial_blur","random_circle","ripple","rotate","shrink","slide_in","smooth_swirl_grid","swirl","thrown_shard","turn","tv_off","wave"}){
  if(const char* only=std::getenv("HS_PLANE9_ONLY");only&&name!=only)continue;
  std::string path="shaders/root/transition.plane9_"+name+".effect";
  opts=obs_data_create();obs_data_set_int(opts,"preset",-1);obs_data_set_int(opts,"preset_schema",2);obs_data_set_double(opts,"speed",0);obs_data_set_string(opts,"shader_file",path.c_str());
  auto*fx=obs_source_create("hypershader_transition",name.c_str(),opts,nullptr);obs_data_release(opts);if(!fx)return 5;
  obs_transition_set_size(fx,W,H);obs_transition_set(fx,a);obs_source_inc_showing(fx);obs_set_output_source(0,fx);
  auto*priv=obs_source_get_private_settings(fx);obs_data_set_string(priv,"hypershader_builder_compile_path",path.c_str());obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
  opts=obs_source_get_settings(fx);obs_source_update(fx,opts);obs_data_release(opts);
  for(int i=0;i<40;i++){drainUI();capture(fx);std::this_thread::sleep_for(25ms);}
  bool started=obs_transition_start(fx,OBS_TRANSITION_MODE_MANUAL,5000,b);
  obs_transition_set_manual_torque(fx,0,0);
  bool clock=true;
  auto settle=[&](float t,int count){obs_transition_set_manual_time(fx,t);Frame f;for(int i=0;i<count;i++){drainUI();f=capture(fx);std::this_thread::sleep_for(25ms);}clock&=std::abs(obs_transition_get_time(fx)-t)<0.001;std::cout<<"PLANE9_TRANSITION_CLOCK "<<name<<" requested="<<t<<" actual="<<obs_transition_get_time(fx)<<" started="<<started<<std::endl;return f;};
  Frame first=settle(0.000001f,8);
  std::string state;priv=obs_source_get_private_settings(fx);state=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);
  Frame early=settle(.25,8),mid=settle(.5,8),late=settle(.75,8);
  auto* props=obs_source_properties(fx);bool control=props&&obs_properties_get(props,"param_strength")&&obs_properties_get(props,"param_curve");
  if(props)obs_properties_destroy(props);
  opts=obs_source_get_settings(fx);double original=obs_data_get_double(opts,"param_strength");double curve=obs_data_get_double(opts,"param_curve");
  obs_data_set_double(opts,"param_strength",0.25);obs_source_update(fx,opts);obs_data_release(opts);
  Frame low=settle(.5,8);
  opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_strength",1.75);obs_source_update(fx,opts);obs_data_release(opts);
  Frame high=settle(.5,8);
  opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_strength",original);obs_data_set_double(opts,"param_curve",0.8);obs_source_update(fx,opts);obs_data_release(opts);
  Frame curved=settle(.5,8);
  opts=obs_source_get_settings(fx);obs_data_set_double(opts,"param_curve",curve);obs_source_update(fx,opts);obs_data_release(opts);
  Frame last=settle(.999999f,8);
  size_t controlDelta=delta(low,high),curveDelta=delta(mid,curved);
  control=control&&original>0.9&&original<1.1&&std::abs(curve)<.001&&controlDelta>100&&curveDelta>100;
  preview(name+".25",early);preview(name+".50",mid);preview(name+".75",late);
  size_t da=delta(first,A,1),db=delta(last,B,1),ma=delta(mid,A),mb=delta(mid,B),dm=delta(mid,blend),movement=delta(early,late);
  size_t opaque=0;for(size_t i=3;i<mid.size();i+=4)opaque+=mid[i]==255;
  bool distinct=true;for(auto&prior:mids)distinct&=delta(prior,mid)>200;mids.push_back(mid);
  bool ok=started&&clock&&state=="succeeded"&&first==A&&last==B&&ma>300&&mb>300&&(name=="crossfade"?dm==0:dm>300)&&control&&movement>500&&opaque==W*H&&distinct;
  std::cout<<"PLANE9_TRANSITION "<<name<<" state="<<state<<" start_delta="<<da<<" end_delta="<<db<<" mid_A="<<ma<<" mid_B="<<mb<<" mid_crossfade="<<dm<<" motion="<<movement<<" opaque="<<opaque<<" strength_delta="<<controlDelta<<" curve_delta="<<curveDelta<<" control="<<control<<" distinct="<<distinct<<" PASS="<<ok<<std::endl;
  all&=ok;obs_set_output_source(0,nullptr);obs_source_dec_showing(fx);obs_transition_clear(fx);obs_source_remove(fx);obs_source_release(fx);drainUI();obs_wait_for_destroy_queue();
 }
 obs_source_dec_showing(a);obs_source_dec_showing(b);obs_source_remove(a);obs_source_remove(b);obs_source_release(a);obs_source_release(b);drainUI();obs_wait_for_destroy_queue();obs_shutdown();
 all=all&&!mids.empty();std::cout<<"PLANE9_TRANSITION_TOTAL tested="<<mids.size()<<" PASS="<<all<<std::endl;return all?0:1;
}
