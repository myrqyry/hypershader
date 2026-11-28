// Native OBS integration: the dedicated hypershader scope must load
// its preset, preserve alpha, and respond to PCM from a selected OBS source.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/platform.h>
#include <array>
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <chrono>
#include <algorithm>
using namespace std::chrono_literals;
constexpr unsigned W=256,H=256;
using Frame=std::vector<uint8_t>;
static const char* fixture_name(void*) { return "OBS PCM fixture"; }
static void* fixture_create(obs_data_t*,obs_source_t*) {return new int(1);}
static void fixture_destroy(void* p) {delete (int*)p;}
static obs_source_info fixture_info={
 .id="hyper_visualizer_pcm_fixture",.type=OBS_SOURCE_TYPE_INPUT,
 .output_flags=OBS_SOURCE_AUDIO,.get_name=fixture_name,
 .create=fixture_create,.destroy=fixture_destroy,
};
static Frame render(obs_source_t* source) {
 Frame frame(W*H*4,0);
 obs_enter_graphics();
 auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* staging=gs_stagesurface_create(W,H,GS_RGBA);
 if(target&&staging&&gs_texrender_begin(target,W,H)) {
   gs_projection_push();gs_matrix_push();gs_matrix_identity();
   gs_ortho(0,float(W),0,float(H),-100,100);
   struct vec4 clear={0,0,0,0};
   gs_clear(GS_CLEAR_COLOR,&clear,0,0);
   obs_source_video_render(source);
   gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
   if(auto* tex=gs_texrender_get_texture(target)) {
     gs_stage_texture(staging,tex);
     uint8_t* ptr=nullptr;uint32_t pitch=0;
     if(gs_stagesurface_map(staging,&ptr,&pitch)) {
       for(unsigned y=0;y<H;y++)memcpy(frame.data()+y*W*4,ptr+y*pitch,W*4);
       gs_stagesurface_unmap(staging);
     }
   }
 }
 if(staging)gs_stagesurface_destroy(staging);
 if(target)gs_texrender_destroy(target);
 obs_leave_graphics();
 return frame;
}
struct Stereo {bool enabled,valid;double l,r,c,w,b;};
static Stereo status(obs_source_t*s){
 calldata_t cd;calldata_init(&cd);
 bool called=proc_handler_call(obs_source_get_proc_handler(s),"hypershader_stereo_status",&cd);
 Stereo r{called&&calldata_bool(&cd,"enabled"),called&&calldata_bool(&cd,"valid"),calldata_float(&cd,"left"),calldata_float(&cd,"right"),calldata_float(&cd,"correlation"),calldata_float(&cd,"width"),calldata_float(&cd,"balance")};
 calldata_free(&cd);return r;
}
static bool near(double a,double b,double tolerance=.04){return std::abs(a-b)<tolerance;}
int main(int argc,char**argv){
 if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_audio_info audio={};audio.samples_per_sec=48000;audio.speakers=SPEAKERS_STEREO;
 if(!obs_reset_audio(&audio))return 3;
 obs_video_info video={};video.graphics_module="libobs-opengl";video.fps_num=30;video.fps_den=1;
 video.base_width=W;video.base_height=H;video.output_width=W;video.output_height=H;
 video.output_format=VIDEO_FORMAT_RGBA;video.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&video)!=OBS_VIDEO_SUCCESS)return 4;
 obs_register_source(&fixture_info);
 obs_module_t*module=nullptr;
 if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 5;
 auto*input=obs_source_create("hyper_visualizer_pcm_fixture","Stereo PCM",nullptr,nullptr);
 auto*s=obs_data_create();obs_data_set_string(s,"shader_file","shaders/root/source.stereo_vectorscope.effect");
 obs_data_set_int(s,"source_width",W);obs_data_set_int(s,"source_height",H);
 auto*viz=obs_source_create("hypershader_source","Stereo visualization",s,nullptr);obs_data_release(s);
 if(!viz||!input)return 6;
 s=obs_source_get_settings(viz);
 bool defaults=obs_data_get_bool(s,"stereo_analysis")&&obs_data_get_bool(s,"enable_sound")&&obs_data_get_int(s,"input_mode")==2;
 obs_data_set_int(s,"input_mode",0);obs_data_set_string(s,"audio_source","Stereo PCM");
 obs_data_set_bool(s,"enable_sound",true);obs_data_set_bool(s,"stereo_analysis",true);
 obs_data_set_double(s,"param_trace_gain",1);obs_data_set_double(s,"param_glow",0);obs_data_set_double(s,"param_grid_opacity",0);
 obs_data_set_double(s,"param_opacity",1);
 obs_source_update(viz,s);obs_data_release(s);
 obs_source_inc_showing(viz);obs_source_inc_showing(input);
 obs_set_output_source(0,viz);obs_set_output_source(1,input);
 double phase=0;
 auto settle=[&](int n,int mode){
  Frame f;
  for(int i=0;i<n;i++){
   std::array<float,1024> l{},r{};
   for(unsigned j=0;j<l.size();j++){
    const float a=.7f*std::sin(phase);
    l[j]=mode==4?0:a;
    r[j]=mode==0?a:mode==1?-a:mode==2?.7f*std::cos(phase):0;
    phase+=6.283185307179586*750./48000.;if(phase>6.283185307179586)phase-=6.283185307179586;
   }
   obs_source_audio pcm={};pcm.frames=l.size();pcm.samples_per_sec=48000;pcm.speakers=SPEAKERS_STEREO;
   pcm.format=AUDIO_FORMAT_FLOAT_PLANAR;pcm.timestamp=os_gettime_ns();
   pcm.data[0]=(const uint8_t*)l.data();pcm.data[1]=(const uint8_t*)r.data();
   obs_source_output_audio(input,&pcm);f=render(viz);std::this_thread::sleep_for(24ms);
  }return f;
 };
 auto extent=[](const Frame&f){
  int minx=W,maxx=0,miny=H,maxy=0;
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++)if(f[(y*W+x)*4+3]>30){
   minx=std::min(minx,int(x));maxx=std::max(maxx,int(x));miny=std::min(miny,int(y));maxy=std::max(maxy,int(y));
  }
  return std::array<int,2>{maxx-minx,maxy-miny};
 };
 settle(50,0);
 auto*p=obs_source_properties(viz);auto*st=obs_properties_get(p,"stereo_analysis");
 bool props=st&&obs_property_visible(st)&&obs_property_get_type(st)==OBS_PROPERTY_BOOL;obs_properties_destroy(p);
 bool ok=defaults&&props;
 for(int mode=0;mode<5;mode++){
  auto f=settle(25,mode);auto v=status(viz);auto e=extent(f);
  bool metric=v.enabled&&v.valid&&near(v.c,mode==0?1:mode==1?-1:0)&&near(v.w,mode==0||mode==4?0:mode==1?1:sqrt(.5))&&near(v.b,mode==3?-1:0);
  bool geometry=mode==0?e[0]<8&&e[1]>100:mode==1?e[0]>100&&e[1]<8:mode==2?e[0]>80&&e[1]>80:mode==3?e[0]>60&&e[1]>60: e[0]<8&&e[1]<8;
  printf("STEREO_VECTOR mode=%d corr=%.3f width=%.3f balance=%.3f left=%.3f right=%.3f extent=%d,%d metrics=%d geometry=%d PASS=%d\n",mode,v.c,v.w,v.b,v.l,v.r,e[0],e[1],metric,geometry,metric&&geometry);
  ok&=metric&&geometry;
 }
 // Actual shader probe verifies native scalar uniforms and paired RG texture.
 s=obs_source_get_settings(viz);obs_data_set_string(s,"shader_file","shaders/tests/stereo_probe.effect");obs_source_update(viz,s);obs_data_release(s);
 settle(35,1);
 auto f=settle(15,1);
 auto at=[&](const Frame&f,unsigned x,unsigned y,unsigned channel){return int(f[(y*W+x)*4+channel]);};
 // Probe upper region: corr remapped to 0, width=1, valid=1.
 bool uniforms=at(f,64,32,0)<4&&at(f,64,32,1)>250&&at(f,64,32,2)>250&&at(f,192,32,0)<4&&near(at(f,192,32,1)/255.,.495)&&near(at(f,192,32,2)/255.,.495);
 int paired=0,distinct=0;
 for(unsigned x=0;x<W;x++){
  int a=at(f,x,200,0),b=at(f,x,200,1);
  paired+=std::abs(a+b-255)<=2;distinct+=std::abs(a-b)>40;
 }
 bool pcm=paired>240&&distinct>100;
 printf("STEREO_SHADER uniforms=%d paired=%d distinct=%d PASS=%d\n",uniforms,paired,distinct,uniforms&&pcm);
 ok&=uniforms&&pcm;
 // No stale image or metrics after PCM stops; opt-out and re-enable.
 for(int i=0;i<20;i++){f=render(viz);std::this_thread::sleep_for(25ms);}
 bool stale=!status(viz).valid&&at(f,64,32,2)==0&&std::abs(at(f,64,200,0)-128)<=2&&std::abs(at(f,64,200,1)-128)<=2;
 s=obs_source_get_settings(viz);obs_data_set_bool(s,"stereo_analysis",false);obs_source_update(viz,s);obs_data_release(s);
 f=settle(20,0);
 bool off=!status(viz).enabled&&at(f,64,32,2)==0;
 s=obs_source_get_settings(viz);obs_data_set_bool(s,"stereo_analysis",true);obs_source_update(viz,s);obs_data_release(s);
 f=settle(20,0);
 bool back=status(viz).valid&&at(f,64,32,0)>250&&at(f,64,32,1)<4&&at(f,64,32,2)>250;
 printf("STEREO_LIFECYCLE stale=%d off=%d back=%d PASS=%d\n",stale,off,back,stale&&off&&back);
 ok&=stale&&off&&back;
 auto*old=obs_source_get_weak_source(input);
 obs_set_output_source(1,nullptr);obs_source_dec_showing(input);obs_source_remove(input);obs_source_release(input);input=nullptr;
 bool released=false;
 for(int i=0;i<60;i++){
  f=render(viz);std::this_thread::sleep_for(25ms);
  if(obs_weak_source_expired(old)){released=true;break;}
 }
 obs_weak_source_release(old);
 for(int i=0;i<15;i++){f=render(viz);std::this_thread::sleep_for(25ms);}
 bool neutral=!status(viz).valid&&at(f,64,32,2)==0&&near(at(f,64,200,0),128,3)&&near(at(f,64,200,1),128,3);
 input=obs_source_create("hyper_visualizer_pcm_fixture","Stereo PCM",nullptr,nullptr);
 if(!input)return 7;
 obs_source_inc_showing(input);obs_set_output_source(1,input);
 s=obs_source_get_settings(viz);obs_source_update(viz,s);obs_data_release(s);
 f=settle(25,1);
 bool rebound=status(viz).valid&&at(f,64,32,0)<4&&at(f,64,32,1)>250&&at(f,64,32,2)>250;
 printf("STEREO_ROUTE released=%d neutral=%d rebound=%d PASS=%d\n",released,neutral,rebound,released&&neutral&&rebound);
 ok&=released&&neutral&&rebound;
 // Also qualify the master mix callback (stereo conversion requested by libobs).
 s=obs_source_get_settings(viz);obs_data_set_string(s,"audio_source","");obs_data_set_int(s,"input_mode",2);obs_source_update(viz,s);obs_data_release(s);
 f=settle(45,2);
 auto mix=status(viz);bool mixOk=mix.valid&&near(mix.c,0,.1)&&near(mix.w,sqrt(.5),.1)&&at(f,64,32,2)>250;
 printf("STEREO_MIX corr=%.3f width=%.3f PASS=%d\n",mix.c,mix.w,mixOk);
 ok&=mixOk;
 s=obs_source_get_settings(viz);obs_data_set_string(s,"shader_file","shaders/tests/stereo_graph.effect");obs_source_update(viz,s);obs_data_release(s);
 int graphPairs=0,graphValid=0,graphDistinct=0,consecutive=0;
 // The shader swap compiles asynchronously; require the new revision and
 // ten consecutive matching graph frames within a bounded warmup.
 for(int frame=0;frame<150&&consecutive<10;frame++){
  f=settle(1,1);
  auto*priv=obs_source_get_private_settings(viz);
  bool ready=std::string(obs_data_get_string(priv,"hypershader_live_path"))=="shaders/tests/stereo_graph.effect"&&
             std::string(obs_data_get_string(priv,"hypershader_live_state"))=="ready";
  obs_data_release(priv);
  graphPairs=graphValid=graphDistinct=0;
  for(unsigned x=0;x<W;x++){
   int a=at(f,x,128,0),b=at(f,x,128,1);
   graphPairs+=std::abs(a+b-255)<=2;graphValid+=at(f,x,128,2)>250;graphDistinct+=std::abs(a-b)>40;
  }
  bool pass=ready&&graphPairs>240&&graphValid>240&&graphDistinct>100;
  consecutive=pass?consecutive+1:0;
 }
 bool graph=consecutive==10;
 printf("STEREO_GRAPH paired=%d valid=%d distinct=%d consecutive=%d PASS=%d\n",graphPairs,graphValid,graphDistinct,consecutive,graph);
 ok&=graph;
 s=obs_source_get_settings(viz);obs_data_set_string(s,"audio_source","");obs_data_set_bool(s,"enable_sound",false);obs_data_set_int(s,"input_mode",0);obs_source_update(viz,s);obs_data_release(s);
 for(int i=0;i<8;i++){render(viz);std::this_thread::sleep_for(25ms);}
 obs_set_output_source(0,nullptr);obs_set_output_source(1,nullptr);
 obs_source_dec_showing(viz);obs_source_dec_showing(input);obs_source_remove(viz);obs_source_remove(input);obs_source_release(viz);obs_source_release(input);
 std::this_thread::sleep_for(80ms);obs_shutdown();
 printf("STEREO_PASS=%d defaults=%d properties=%d\n",ok,defaults,props);return ok?0:1;
}
