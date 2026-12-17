#include <obs.h>
#include <obs-module.h>
#include <mutex>
#include <atomic>
#include <cstdlib>
#include <thread>
#include <chrono>
#include <string>
#include <graphics/graphics.h>
#include <util/bmem.h>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
constexpr unsigned W=128,H=96;
using Frame=std::vector<uint8_t>;
static Frame fixture(){
 Frame f(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  auto i=(y*W+x)*4;
  int n=(x%2?6:-6);
  int v=100+n;
  if(y>=24&&y<48)v=x<64?24:232;
  if(y>=48&&y<72)v= x%16<5?60:x%16==5?80:x%16<11?110:160;
  f[i]=f[i+1]=f[i+2]=uint8_t(v);f[i+3]=255;
  if(y<24&&x>=64&&x<96){f[i]=f[i+1]=f[i+2]=uint8_t(100+(x-64)/4*3);}
  if(y<24&&x>=96){f[i]=150;f[i+1]=100;f[i+2]=80;}
  if(y>=72){f[i]=95;f[i+1]=75;f[i+2]=60;f[i+3]=128;}
 }
 return f;
}
static Frame draw(gs_effect_t* fx,const Frame& src,float mix,float clean,float detail,float vibrance,float compare,float split,int profile=0,int quality=1,float band=0,float encoding=1,float pressure=0,float patch=0,float seeking=0,float suspend=1,float nlm=0,float bandwidth=.06f){
 const uint8_t *p=src.data();
 auto*im=gs_texture_create(W,H,GS_RGBA,1,&p,0);
 auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 Frame out;
 if(im&&rt&&stage&&gs_texrender_begin(rt,W,H)){
  vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_blend_state_push();gs_enable_blending(false);gs_set_cull_mode(GS_NEITHER);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  auto set=[&](const char*n,float x){if(auto*q=gs_effect_get_param_by_name(fx,n))gs_effect_set_float(q,x);};
  vec3 res;vec3_set(&res,W,H,float(W)/H);
  gs_effect_set_vec3(gs_effect_get_param_by_name(fx,"hs_resolution"),&res);
  gs_effect_set_texture(gs_effect_get_param_by_name(fx,"image"),im);
  set("effect_mix",mix);set("cleanup",clean);set("detail",detail);set("vibrance",vibrance);
  set("edge_threshold",.08f);set("compare",compare);set("split",split);
  if(auto*q=gs_effect_get_param_by_name(fx,"content_profile"))gs_effect_set_int(q,profile);
  if(auto*q=gs_effect_get_param_by_name(fx,"quality"))gs_effect_set_int(q,quality);
  set("hs_restoration_seeking",seeking);set("suspend_on_seek",suspend);set("nlm_denoise",nlm);set("nlm_bandwidth",bandwidth);set("patch_denoise",patch);set("deband",band);set("hs_restoration_pressure",pressure);
  if(auto*q=gs_effect_get_param_by_name(fx,"hs_color_info")){
   vec4 color;vec4_set(&color,encoding,203,1000,0);gs_effect_set_vec4(q,&color);
  }
  while(gs_effect_loop(fx,"Draw"))gs_draw_sprite(nullptr,0,W,H);
  gs_matrix_pop();gs_projection_pop();gs_blend_state_pop();gs_texrender_end(rt);
  gs_stage_texture(stage,gs_texrender_get_texture(rt));
  uint8_t*data=nullptr;uint32_t stride=0;
  if(gs_stagesurface_map(stage,&data,&stride)){
   out.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(out.data()+y*W*4,data+y*stride,W*4);
   gs_stagesurface_unmap(stage);
  }
 }
 if(im)gs_texture_destroy(im);if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);
 return out;
}
static int at(const Frame&f,unsigned x,unsigned y,unsigned c=0){return f[(y*W+x)*4+c];}
// Independent scalar NLM oracle for the exact bounded search.
static double nlmExpected(const Frame &f,int x,int y,int channel,double sigma){
 auto pixel=[&](int px,int py,int c){return at(f,std::clamp(px,0,int(W)-1),std::clamp(py,0,int(H)-1),c);};
 double total=pixel(x,y,channel),weights=1;
 for(int py=-1;py<=1;++py)for(int px=-1;px<=1;++px)
  if(pixel(x+px,y+py,3)!=255)return pixel(x,y,channel);
 for(int dy=-2;dy<=2;++dy)for(int dx=-2;dx<=2;++dx){
  if(dx==0&&dy==0)continue;
  double error=0;bool opaque=true;
  for(int py=-1;py<=1;++py)for(int px=-1;px<=1;++px){
   opaque&=pixel(x+dx+px,y+dy+py,3)==255;
   for(int c=0;c<3;++c){
    double delta=(pixel(x+px,y+py,c)-pixel(x+dx+px,y+dy+py,c))/255.;
    error+=delta*delta;
   }
  }
  if(!opaque)continue;
  double w=std::exp(-error/(27*sigma*sigma));
  total+=pixel(x+dx,y+dy,channel)*w;weights+=w;
 }
 return total/weights;
}
static std::mutex uiMutex;
static std::vector<std::pair<obs_task_t,void*>> uiTasks;
static void queueUI(obs_task_t task,void*arg,bool wait){
 if(wait)std::abort();
 std::lock_guard<std::mutex> lock(uiMutex);uiTasks.emplace_back(task,arg);
}
static void drainUI(){
 std::vector<std::pair<obs_task_t,void*>> tasks;
 {std::lock_guard<std::mutex> lock(uiMutex);tasks.swap(uiTasks);}
 for(auto&t:tasks)t.first(t.second);
}
static const char* inputName(void*){return "Restoration fixture";}
static unsigned width(void*){return W;}static unsigned height(void*){return H;}
struct FixtureSource {
 gs_texture_t *texture;
 std::atomic<bool> seeking{false};
};
static void seekActivity(void *data,calldata_t *call){
 calldata_set_bool(call,"active",static_cast<FixtureSource*>(data)->seeking.load());
}
static void* create(obs_data_t*,obs_source_t *source){
 auto f=fixture();for(size_t i=3;i<f.size();i+=4)f[i]=255;
 const uint8_t*p=f.data();obs_enter_graphics();
 auto* texture=gs_texture_create(W,H,GS_RGBA,1,&p,0);obs_leave_graphics();
 auto *fixture=new FixtureSource{texture};
 if(!strcmp(obs_source_get_unversioned_id(source),"streaming_media_youtube"))
  proc_handler_add(obs_source_get_proc_handler(source),"void streaming_media_seek_activity_v1(out bool active)",seekActivity,fixture);
 return fixture;
}
static void destroy(void*p){obs_enter_graphics();auto *fixture=static_cast<FixtureSource*>(p);gs_texture_destroy(fixture->texture);obs_leave_graphics();delete fixture;}
static std::atomic<bool> loadPressure{false};
static std::atomic<unsigned> stressFrames{0},rawFrames{0};
static void rawFrame(void*,video_data*){++rawFrames;}
static std::thread::id probeThread;
static void render(void*p,gs_effect_t*){
 if(loadPressure.load()&&std::this_thread::get_id()!=probeThread){
  ++stressFrames;std::this_thread::sleep_for(std::chrono::milliseconds(45));
 }
 obs_source_draw(static_cast<FixtureSource*>(p)->texture,0,0,W,H,false);}
static Frame capture(obs_source_t*source){
 Frame out;obs_enter_graphics();auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(rt&&stage&&gs_texrender_begin(rt,W,H)){
  vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  obs_source_video_render(source);gs_matrix_pop();gs_projection_pop();gs_texrender_end(rt);
  if(auto*texture=gs_texrender_get_texture(rt)){
   gs_stage_texture(stage,texture);uint8_t*data=nullptr;uint32_t stride=0;
   if(gs_stagesurface_map(stage,&data,&stride)){
    out.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(out.data()+y*W*4,data+y*stride,W*4);
    gs_stagesurface_unmap(stage);
   }
  }
 }
 if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);obs_leave_graphics();return out;
}
static bool native(const char*module,const char*data,bool adaptive=false){
 obs_source_info si{};si.id="hs_stream_restore_fixture";si.type=OBS_SOURCE_TYPE_INPUT;si.output_flags=OBS_SOURCE_VIDEO;
 si.get_name=inputName;si.create=create;si.destroy=destroy;si.get_width=width;si.get_height=height;si.video_render=render;obs_register_source(&si);
 si.id="streaming_media_youtube";obs_register_source(&si);
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,module,data)!=MODULE_SUCCESS||!obs_init_module(mod))return false;
 auto*base=obs_source_create(adaptive?"streaming_media_youtube":"hs_stream_restore_fixture","Restoration fixture",nullptr,nullptr);if(!base)return false;
 obs_source_inc_showing(base);obs_set_output_source(0,base);
 auto reference=capture(base);
 auto*settings=obs_data_create();obs_data_set_int(settings,"preset",-1);obs_data_set_int(settings,"preset_schema",2);
 obs_data_set_string(settings,"shader_category","all");
 auto*filter=obs_source_create("hypershader_filter","Stream restoration probe",settings,nullptr);obs_data_release(settings);
 if(!filter){obs_set_output_source(0,nullptr);obs_source_dec_showing(base);obs_source_release(base);return false;}
 auto*props=obs_source_properties(filter);auto*picker=props?obs_properties_get(props,"preset"):nullptr;
 bool catalog=false;
 for(size_t i=0;picker&&i<obs_property_list_item_count(picker);++i)
  catalog|=std::string(obs_property_list_item_name(picker,i)).find(adaptive?"Adaptive Restoration":"Stream Restoration")!=std::string::npos;
 if(props)obs_properties_destroy(props);
 obs_source_filter_add(base,filter);
 settings=obs_source_get_settings(filter);
 obs_data_set_string(settings,"shader_file",adaptive?"shaders/root/stream-restoration/filter.adaptive_restoration.effect":"shaders/root/stream-restoration/filter.stream_restoration.effect");
 obs_data_set_double(settings,"param_effect_mix",1);obs_data_set_double(settings,"param_cleanup",1);
 obs_data_set_double(settings,"param_detail",0);obs_data_set_double(settings,"param_vibrance",0);
 obs_data_set_double(settings,"param_edge_threshold",.08);obs_data_set_double(settings,"param_compare",0);obs_data_set_double(settings,"param_split",.5);
 if(adaptive){obs_data_set_int(settings,"param_content_profile",0);obs_data_set_int(settings,"param_quality",1);obs_data_set_double(settings,"param_deband",0);}
 obs_source_update(filter,settings);obs_data_release(settings);
 Frame wet;bool behavior=false;
 for(int i=0;i<80&&!behavior;++i){
  drainUI();wet=capture(base);
  behavior=wet.size()==reference.size()&&!wet.empty()&&std::abs(at(wet,40,12)-at(wet,41,12))<std::abs(at(reference,40,12)-at(reference,41,12));
  std::this_thread::sleep_for(std::chrono::milliseconds(25));
 }
 props=obs_source_properties(filter);
 bool controls=props&&obs_properties_get(props,"param_cleanup")&&obs_properties_get(props,"param_compare")&&obs_properties_get(props,"param_split");
 if(adaptive)controls=controls&&obs_properties_get(props,"param_content_profile")&&obs_properties_get(props,"param_quality")&&obs_properties_get(props,"param_deband")&&obs_properties_get(props,"param_patch_denoise")&&obs_properties_get(props,"param_nlm_denoise")&&obs_properties_get(props,"param_nlm_bandwidth")&&obs_properties_get(props,"param_suspend_on_seek")&&!obs_properties_get(props,"param_hs_restoration_seeking")&&!obs_properties_get(props,"param_hs_restoration_pressure");
 if(props)obs_properties_destroy(props);
 settings=obs_source_get_settings(filter);obs_data_set_double(settings,"param_compare",1);
 obs_source_update(filter,settings);obs_data_release(settings);
 bool comparison=false;
 for(int i=0;i<80&&!comparison;++i){
  drainUI();auto frame=capture(base);
  if(frame.size()==reference.size()&&!frame.empty()&&behavior){
   comparison=true;
   for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++)for(unsigned c=0;c<4;c++)
    comparison&=std::abs(at(frame,x,y,c)-at(x<64?reference:wet,x,y,c))<=1;
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(25));
 }
 if(adaptive){
  settings=obs_source_get_settings(filter);obs_data_set_double(settings,"param_compare",0);obs_data_set_int(settings,"param_content_profile",3);
  obs_source_update(filter,settings);obs_data_release(settings);
  bool retro=false;
  for(int i=0;i<80&&!retro;++i){drainUI();retro=capture(base)==reference;std::this_thread::sleep_for(std::chrono::milliseconds(25));}
  printf("ADAPTIVE_NATIVE retro=%d\n",retro);comparison&=retro;
  auto patchSettings=[&](double amount,int tier){
   auto *cfg=obs_source_get_settings(filter);
   obs_data_set_int(cfg,"param_content_profile",0);
   obs_data_set_int(cfg,"param_quality",tier);
   obs_data_set_double(cfg,"param_cleanup",0);
   obs_data_set_double(cfg,"param_deband",0);
   obs_data_set_double(cfg,"param_patch_denoise",amount);
   obs_source_update(filter,cfg);obs_data_release(cfg);
  };
  patchSettings(1,2);
  bool patchChanged=false;
  for(int i=0;i<80&&!patchChanged;++i){drainUI();auto f=capture(base);patchChanged=f.size()==reference.size()&&f!=reference;std::this_thread::sleep_for(std::chrono::milliseconds(25));}
  patchSettings(0,2);
  bool patchOff=false;
  for(int i=0;i<80&&!patchOff;++i){drainUI();patchOff=capture(base)==reference;std::this_thread::sleep_for(std::chrono::milliseconds(25));}
  printf("PATCH_NATIVE enabled=%d disabled=%d\n",patchChanged,patchOff);
  comparison&=patchChanged&&patchOff;
  auto nlmSettings=[&](double amount){
   auto*cfg=obs_source_get_settings(filter);
   obs_data_set_double(cfg,"param_nlm_denoise",amount);
   obs_data_set_double(cfg,"param_nlm_bandwidth",.06);
   obs_source_update(filter,cfg);obs_data_release(cfg);
  };
  nlmSettings(1);
  bool nlmChanged=false;
  for(int i=0;i<80&&!nlmChanged;++i){drainUI();auto f=capture(base);nlmChanged=f.size()==reference.size()&&f!=reference;std::this_thread::sleep_for(std::chrono::milliseconds(25));}
  nlmSettings(0);
  bool nlmOff=false;
  for(int i=0;i<80&&!nlmOff;++i){drainUI();nlmOff=capture(base)==reference;std::this_thread::sleep_for(std::chrono::milliseconds(25));}
  printf("NLM_NATIVE enabled=%d disabled=%d\n",nlmChanged,nlmOff);
  comparison&=nlmChanged&&nlmOff;

  settings=obs_source_get_settings(filter);obs_data_set_double(settings,"param_cleanup",1);
  obs_source_update(filter,settings);obs_data_release(settings);

  auto waitPixels=[&](const Frame &expected){
   for(int i=0;i<100;++i){
    drainUI();
    if(capture(base)==expected)return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
   }
   return false;
  };
  const bool restored=waitPixels(wet);
  auto *fixture=static_cast<FixtureSource*>(obs_obj_get_data(base));
  if(!fixture)return false;
  fixture->seeking=true;
  const bool suspended=waitPixels(reference);
  settings=obs_source_get_settings(filter);obs_data_set_double(settings,"param_suspend_on_seek",0);
  obs_source_update(filter,settings);obs_data_release(settings);
  const bool override=waitPixels(wet);
  settings=obs_source_get_settings(filter);obs_data_set_double(settings,"param_suspend_on_seek",1);
  obs_source_update(filter,settings);obs_data_release(settings);
  const bool resuspended=waitPixels(reference);
  fixture->seeking=false;
  const bool resumed=waitPixels(wet);
  printf("SEEK_NATIVE restored=%d suspended=%d override=%d resuspended=%d resumed=%d\n",restored,suspended,override,resuspended,resumed);
  comparison&=restored&&suspended&&override&&resuspended&&resumed;
  fixture->seeking=true;
  const bool originalActive=waitPixels(reference);
  auto *other=obs_source_create("streaming_media_youtube","Other media fixture",nullptr,nullptr);
  auto *plain=obs_source_create("hs_stream_restore_fixture","Non-media fixture",nullptr,nullptr);
  bool isolated=false,nonMedia=false,rebound=false;
  if(other&&plain){
   obs_source_inc_showing(other);obs_source_inc_showing(plain);
   auto waitForSource=[&](obs_source_t *source,const Frame &expected){
    for(int i=0;i<100;++i){drainUI();if(capture(source)==expected)return true;
     std::this_thread::sleep_for(std::chrono::milliseconds(25));}
    return false;
   };
   obs_source_filter_remove(base,filter);obs_source_filter_add(other,filter);
   isolated=waitForSource(other,wet);
   obs_source_filter_remove(other,filter);obs_source_filter_add(plain,filter);
   nonMedia=waitForSource(plain,wet);
   obs_source_filter_remove(plain,filter);obs_source_filter_add(base,filter);
   rebound=waitPixels(reference);
   obs_source_dec_showing(other);obs_source_dec_showing(plain);
  }
  if(other)obs_source_release(other);
  if(plain)obs_source_release(plain);
  fixture->seeking=false;
  const bool finalResume=waitPixels(wet);
  printf("SEEK_BINDING original=%d independent=%d non_media=%d rebound=%d resumed=%d\n",originalActive,isolated,nonMedia,rebound,finalResume);
  comparison&=originalActive&&isolated&&nonMedia&&rebound&&finalResume;
  if(std::getenv("HS_TEST_PRESSURE")){
   obs_add_raw_video_callback(nullptr,rawFrame,nullptr);
   auto selectQuality=[&](int quality){
    auto *settings=obs_source_get_settings(filter);
    obs_data_set_int(settings,"param_content_profile",0);obs_data_set_int(settings,"param_quality",quality);
    obs_data_set_double(settings,"param_deband",1);obs_data_set_double(settings,"param_patch_denoise",1);obs_data_set_double(settings,"param_nlm_denoise",1);obs_data_set_double(settings,"param_compare",0);
    obs_source_update(filter,settings);obs_data_release(settings);
   };
   auto wait=[&](auto predicate,int milliseconds){
    auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);
    do{
     drainUI();
     if(predicate())return true;
     std::this_thread::sleep_for(std::chrono::milliseconds(60));
    }while(std::chrono::steady_clock::now()<until);
    return false;
   };
   selectQuality(0);
   wait([&]{auto f=capture(base);return f!=reference&&f.size()==reference.size();},2000);
   auto economy=capture(base);
   selectQuality(2);
   bool distinct=wait([&]{auto f=capture(base);return f!=economy&&f.size()==economy.size();},2000);
   auto high=capture(base);
   selectQuality(3);
   bool autoHigh=wait([&]{return capture(base)==high;},4000);
   loadPressure.store(true);
   bool sawReceipt=false,sawCap=false;
   auto status=[&]{
    calldata_t c;calldata_init(&c);
    bool call=proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_restoration_pressure_v1",&c);
    const bool available=call&&calldata_bool(&c,"available"),limited=call&&calldata_bool(&c,"limited");
    sawReceipt|=available;sawCap|=limited;calldata_free(&c);return limited;
   };
   uint64_t peak=0;
   bool entered=wait([&]{const auto ns=obs_get_average_frame_time_ns();peak=std::max(peak,ns);const bool pixels=capture(base)==economy;const bool limited=status();return ns>=30000000&&pixels&&limited;},9000);
   printf("PRESSURE_LOAD rendered=%u raw=%u peak_ns=%llu receipt=%d limited=%d\n",stressFrames.load(),rawFrames.load(),(unsigned long long)peak,sawReceipt,sawCap);
   selectQuality(2);
   bool manual=wait([&]{return capture(base)==high;},2000);
   selectQuality(3);
   bool reentered=wait([&]{return capture(base)==economy;},6000);
   loadPressure.store(false);
   bool recovered=wait([&]{return obs_get_average_frame_time_ns()<=25000000&&capture(base)==high;},12000);
   printf("ADAPTIVE_PRESSURE distinct=%d auto_high=%d cap=%d manual=%d reentered=%d recovery=%d avg_ns=%llu\n",
    distinct,autoHigh,entered,manual,reentered,recovered,(unsigned long long)obs_get_average_frame_time_ns());
   obs_source_set_enabled(filter,false);
   bool idle=wait([&]{
    calldata_t c;calldata_init(&c);
    const bool call=proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_restoration_pressure_v1",&c);
    const bool empty=call&&!calldata_bool(&c,"available")&&!calldata_bool(&c,"limited");
    calldata_free(&c);return empty;
   },2500);
   obs_source_set_enabled(filter,true);
   bool resumed=wait([&]{return capture(base)==high;},2500);
   printf("ADAPTIVE_IDLE receipt=%d cap_receipt=%d cleared=%d resumed=%d\n",sawReceipt,sawCap,idle,resumed);
   obs_remove_raw_video_callback(rawFrame,nullptr);
   comparison&=distinct&&autoHigh&&entered&&manual&&reentered&&recovered&&sawReceipt&&sawCap&&idle&&resumed&&stressFrames.load()>0&&rawFrames.load()>0;
  }
 }
 printf("STREAM_RESTORE_NATIVE catalog=%d controls=%d cleanup=%d compare=%d\n",catalog,controls,behavior,comparison);
 obs_source_filter_remove(base,filter);obs_source_release(filter);obs_set_output_source(0,nullptr);
 obs_source_dec_showing(base);obs_source_release(base);drainUI();
 return catalog&&controls&&behavior&&comparison;
}
int main(int argc,char**argv){
 probeThread=std::this_thread::get_id();
 bool adaptive=argc>1&&std::string(argv[1])=="--adaptive";
 if(adaptive){++argv;--argc;}
 if((argc!=2&&argc!=4)||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_audio_info audio{};audio.samples_per_sec=48000;audio.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&audio))return 3;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.output_width=v.base_width=W;v.output_height=v.base_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_enter_graphics();char*err=nullptr;auto*fx=gs_effect_create_from_file(argv[1],&err);
 if(err){fprintf(stderr,"%s\n",err);bfree(err);}
 if(!fx){obs_leave_graphics();obs_shutdown();return 4;}
 auto src=fixture();
 auto dry=draw(fx,src,0,1,1,1,0,.5);
 auto wet=draw(fx,src,1,1,0,0,0,.5);
 auto sharp=draw(fx,src,1,0,1,0,0,.5);
 auto color=draw(fx,src,1,0,0,1,0,.5);
 auto split=draw(fx,src,1,1,0,0,1,.5);
 auto shifted=draw(fx,src,1,1,0,0,1,.25);
 bool valid=dry.size()==src.size()&&wet.size()==src.size()&&sharp.size()==src.size()&&split.size()==src.size()&&shifted.size()==src.size()&&color.size()==src.size();
 bool bypass=valid&&dry==src,alpha=valid,edge=valid,cleanup=valid,sharpen=valid,comparison=valid,vibrance=valid;
 if(valid){
  cleanup=std::abs(at(wet,40,12)-at(wet,41,12))<std::abs(at(src,40,12)-at(src,41,12));
  edge=at(wet,63,36)==24&&at(wet,64,36)==232;
  sharpen=at(sharp,69,60)<at(src,69,60)&&at(sharp,68,60)>=60;
  vibrance=at(color,105,12,0)>at(src,105,12,0)&&at(color,105,12,2)<at(src,105,12,2)&&at(color,40,12)==at(src,40,12);
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   auto i=(y*W+x)*4;
   for(const auto* f:{&wet,&sharp,&split,&shifted,&color}){
    alpha&=(*f)[i+3]==src[i+3];
    if(src[i+3]<255)for(unsigned c=0;c<4;c++)alpha&=(*f)[i+c]==src[i+c];
   }
   for(unsigned c=0;c<4;c++){
    comparison&=split[i+c]==(x<64?src[i+c]:wet[i+c]);
    comparison&=shifted[i+c]==(x<32?src[i+c]:wet[i+c]);
   }
  }
 }
 printf("STREAM_RESTORE dry=%d alpha=%d cleanup=%d strong_edge=%d sharpen=%d vibrance=%d compare=%d\n",bypass,alpha,cleanup,edge,sharpen,vibrance,comparison);
 bool extra=true;
 if(adaptive){
  auto retro=draw(fx,src,1,1,1,1,0,.5,3,2,1);
  auto hdr=draw(fx,src,1,1,1,1,0,.5,0,2,1,3);
  auto unknown=draw(fx,src,1,1,1,1,0,.5,0,2,1,0);
  auto anime=draw(fx,src,1,1,0,0,0,.5,1,2,1);
  auto film=draw(fx,src,1,1,0,0,0,.5,2,2,1);
  auto economical=draw(fx,src,1,1,0,0,0,.5,0,0,1);
  auto high=draw(fx,src,1,1,0,0,0,.5,0,2,1);
  bool profiles=anime.size()==src.size()&&film.size()==src.size()&&anime!=film&&retro==src;
  auto automatic=draw(fx,src,1,1,0,0,0,.5,0,3,1);
  auto withoutBand=draw(fx,src,1,1,0,0,0,.5,0,2,0);
  auto capped=draw(fx,src,1,1,0,0,0,.5,0,3,1,1,1);
  auto manual=draw(fx,src,1,1,0,0,0,.5,0,2,1,1,1);
  bool pressure=capped==economical&&manual==high;
  auto seeking=draw(fx,src,1,1,1,1,0,.5,0,2,1,1,0,1,1,1);
  auto unsuspended=draw(fx,src,1,1,1,1,0,.5,0,2,1,1,0,1,1,0);
  auto normal=draw(fx,src,1,1,1,1,0,.5,0,2,1,1,0,1,0,1);
  bool seekBypass=seeking==src&&unsuspended==normal&&normal!=src;
  printf("SEEK_DIRECT bypass=%d\n",seekBypass);

  bool tiers=economical.size()==src.size()&&high.size()==src.size()&&economical!=high&&automatic==high&&withoutBand==economical;
  bool bands=high.size()==src.size()&&std::abs(at(high,79,12)-at(high,80,12))<std::abs(at(src,79,12)-at(src,80,12));
  bool edgeSafety=high.size()==src.size()&&at(high,63,36)==24&&at(high,64,36)==232;
  bool guard=hdr==src&&unknown==src;
  Frame noisy=src,clean=src;
  uint32_t seed=12345;
  for(unsigned y=0;y<72;++y)for(unsigned x=0;x<W;++x){
   int value=x<64? (x/4%2?160:80):120;
   seed=1664525u*seed+1013904223u;
   int noise=int((seed>>24)%17)-8;
   for(unsigned c=0;c<3;++c){clean[(y*W+x)*4+c]=value;noisy[(y*W+x)*4+c]=value+noise;}
  }
  auto patched=draw(fx,noisy,1,0,0,0,0,.5,0,2,0,1,0,1);
  auto patchDisabled=draw(fx,noisy,1,0,0,0,0,.5,0,2,0,1,0,0);
  auto patchCapped=draw(fx,noisy,1,0,0,0,0,.5,0,3,0,1,1,1);
  auto patchBalanced=draw(fx,noisy,1,0,0,0,0,.5,0,1,0,1,0,1);
  auto patchHdr=draw(fx,noisy,1,0,0,0,0,.5,0,2,0,3,0,1);
  bool patchValid=patched.size()==noisy.size(),patchAlpha=patchValid;
  double dryError=0,wetError=0,low=0,highStripe=0;unsigned count=0;
  if(patchValid){
   for(unsigned y=4;y<68;++y)for(unsigned x=4;x<60;++x){
    double a=at(noisy,x,y)-at(clean,x,y),b=at(patched,x,y)-at(clean,x,y);
    dryError+=a*a;wetError+=b*b;
    if(x/4%2)highStripe+=at(patched,x,y);else low+=at(patched,x,y);
    ++count;
   }
   for(unsigned y=72;y<H;++y)for(unsigned x=0;x<W;++x)for(unsigned c=0;c<4;++c)patchAlpha&=at(patched,x,y,c)==at(noisy,x,y,c);
  }
  bool patchQuality=patchValid&&wetError<dryError*.85&&(highStripe-low)/(count/2)>75;
  bool patchBypass=patchDisabled==noisy&&patchCapped==noisy&&patchBalanced==noisy&&patchHdr==noisy;
  printf("PATCH_DIRECT texture=%d bypass=%d alpha=%d mse_ratio=%.4f\n",patchQuality,patchBypass,patchAlpha,wetError/dryError);
  extra=patchQuality&&patchBypass&&patchAlpha;
  auto nlm=draw(fx,noisy,1,0,0,0,0,.5,0,2,0,1,0,0,0,1,1);
  auto nlmCapped=draw(fx,noisy,1,0,0,0,0,.5,0,3,0,1,1,0,0,1,1);
  auto nlmSeek=draw(fx,noisy,1,0,0,0,0,.5,0,2,0,1,0,0,1,1,1);
  auto nlmBalanced=draw(fx,noisy,1,0,0,0,0,.5,0,1,0,1,0,0,0,1,1);
  auto nlmBoth=draw(fx,noisy,1,0,0,0,0,.5,0,2,0,1,0,1,0,1,1);
  auto nlmColor=draw(fx,src,1,0,0,0,0,.5,0,2,0,1,0,0,0,1,1);
  bool oracle=nlm.size()==noisy.size()&&nlmColor.size()==src.size(),alphaNlm=oracle;
  double err=0,loNlm=0,hiNlm=0;
  if(oracle){
   for(unsigned y=4;y<68;++y)for(unsigned x=4;x<60;++x){
    double delta=at(nlm,x,y)-at(clean,x,y);err+=delta*delta;
    if(x/4%2)hiNlm+=at(nlm,x,y);else loNlm+=at(nlm,x,y);
   }
   for(int y:{0,4,12,24,36,68,70,71,72,95})for(int x:{0,5,17,32,63,64,79,95,96,127})for(int c=0;c<3;++c){
    oracle&=std::abs(at(nlm,x,y,c)-nlmExpected(noisy,x,y,c,.06))<=1.1;
    oracle&=std::abs(at(nlmColor,x,y,c)-nlmExpected(src,x,y,c,.06))<=1.1;
   }
   for(size_t i=0;i<noisy.size();i+=4){
    alphaNlm&=nlm[i+3]==noisy[i+3];
    if(noisy[i+3]<255)for(int c=0;c<4;++c)alphaNlm&=nlm[i+c]==noisy[i+c];
   }
  }
  // Cover all seven rolling rows near edges and narrow translucent holes.
  auto interrupted=noisy;
  for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
   if(x==W/2||y==3||(x==W-2&&y%3==0)){
    const auto i=(y*W+x)*4;
    for(int c=0;c<3;++c)interrupted[i+c]/=2;
    interrupted[i+3]=128;
   }
  }
  bool rollingOracle=true;
  for(float bandwidth : {0.01f,0.15f}){
   auto current=draw(fx,interrupted,1,0,0,0,0,.5,0,2,0,1,0,0,0,1,1,bandwidth);
   if(current.size()!=interrupted.size()){rollingOracle=false;continue;}
   for(int y=0;y<int(H);++y)for(int x=0;x<int(W);++x){
    const int alpha=at(interrupted,x,y,3);
    rollingOracle&=at(current,x,y,3)==alpha;
    for(int c=0;c<3;++c){
     double expected=alpha==255?nlmExpected(interrupted,x,y,c,bandwidth):at(interrupted,x,y,c);
     rollingOracle&=std::abs(at(current,x,y,c)-expected)<=(alpha==255?1.1:0.0);
    }
   }
  }
  oracle&=rollingOracle;
  printf("NLM_ROLLING_EDGE_ORACLE=%d\n",rollingOracle);
  bool nlmQuality=oracle&&err<dryError*.65&&(hiNlm-loNlm)/(count/2)>75;
  bool nlmBypass=nlmCapped==noisy&&nlmSeek==noisy&&nlmBalanced==noisy&&nlmBoth==nlm;
  printf("NLM_DIRECT oracle=%d texture=%d alpha=%d bypass=%d mse_ratio=%.4f\n",oracle,nlmQuality,alphaNlm,nlmBypass,err/dryError);
  extra&=oracle&&nlmQuality&&alphaNlm&&nlmBypass;


  printf("ADAPTIVE_DIRECT profiles=%d tiers=%d hdr_unknown_bypass=%d bands=%d edge_safety=%d pressure=%d\n",profiles,tiers,guard,bands,edgeSafety,pressure);
  extra=extra&&profiles&&tiers&&guard&&bands&&edgeSafety&&pressure&&seekBypass;
 }
 gs_effect_destroy(fx);obs_leave_graphics();
 bool host=argc==2||native(argv[2],argv[3],adaptive);obs_shutdown();return !(bypass&&alpha&&cleanup&&edge&&sharpen&&vibrance&&comparison&&host&&extra);
}
