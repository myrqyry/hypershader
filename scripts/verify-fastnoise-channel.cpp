// Audit every shipped effect through the real loader and its advertised OBS lane.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <filesystem>
#include <iostream>
#include <vector>
#include <algorithm>
#include <chrono>
#include <thread>
#include <mutex>
#include <cstring>
#include "shader/shader_display_name.h"
namespace fs=std::filesystem;
using namespace std::chrono_literals;
constexpr unsigned W=160,H=96;
using Frame=std::vector<uint8_t>;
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
static Frame capture(obs_source_t*source){
 Frame out;obs_enter_graphics();
 auto*target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(target&&stage&&gs_texrender_begin(target,W,H)){
 gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
 struct vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);obs_source_video_render(source);
 gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
 if(auto*tex=gs_texrender_get_texture(target)){
 gs_stage_texture(stage,tex);uint8_t*p=nullptr;uint32_t pitch=0;
 if(gs_stagesurface_map(stage,&p,&pitch)){out.resize(W*H*4);for(unsigned y=0;y<H;y++)std::memcpy(out.data()+y*W*4,p+y*pitch,W*4);gs_stagesurface_unmap(stage);}}}
 if(stage)gs_stagesurface_destroy(stage);if(target)gs_texrender_destroy(target);obs_leave_graphics();return out;
}
int main(int argc,char**argv){
 if(argc!=5||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*cfg=obs_data_create();
 obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
 obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);
 auto*src=obs_source_create("hypershader_source","Noise channel probe",cfg,nullptr);obs_data_release(cfg);
 if(!src)return 5;
 obs_source_inc_showing(src);obs_set_output_source(0,src);
 const bool atelier=std::string(argv[3])=="atelier";
 const char* path=atelier?"shaders/root/source.noise_atelier.effect":"shaders/tests/fastnoise_channel_probe.effect";
 auto*priv=obs_source_get_private_settings(src);obs_data_set_string(priv,"hypershader_builder_compile_path",path);
 obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
 cfg=obs_source_get_settings(src);obs_data_set_string(cfg,"shader_file",path);
 if(atelier){obs_data_set_int(cfg,"param_noise_mode",4);obs_data_set_int(cfg,"param_palette_mode",0);}
 obs_source_update(src,cfg);obs_data_release(cfg);
 Frame blank;
 std::string state;
 for(int i=0;i<100;i++){drainUI();blank=capture(src);std::this_thread::sleep_for(25ms);
   priv=obs_source_get_private_settings(src);state=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);
   if(state=="failed"||(state=="succeeded"&&i>=20))break;
 }
 auto*props=obs_source_properties(src);auto*type=obs_properties_get(props,"channel0_type");
 bool option=false;
 if(type)for(size_t i=0;i<obs_property_list_item_count(type);i++)option|=obs_property_list_item_int(type,i)==4;
 obs_properties_destroy(props);
 const bool enabled=std::string(argv[3])!="disabled";
 auto request=[&](int mode,int seed,int size,int channel=4,int octaves=3,bool tile=true){
   auto*cfg=obs_source_get_settings(src);
   obs_data_set_int(cfg,"channel0_type",channel);
   obs_data_set_string(cfg,"channel0_file",argv[4]);
   obs_data_set_int(cfg,"channel0_noise_mode",mode);
   obs_data_set_int(cfg,"channel0_noise_seed",seed);
   obs_data_set_int(cfg,"channel0_noise_size",size);
   obs_data_set_int(cfg,"channel0_noise_octaves",octaves);
   obs_data_set_int(cfg,"channel0_noise_scale",8);
   obs_data_set_bool(cfg,"channel0_noise_tile",tile);
   obs_source_update(src,cfg);obs_data_release(cfg);
 };
 auto wait=[&](){Frame out;for(int i=0;i<30;i++){drainUI();out=capture(src);std::this_thread::sleep_for(25ms);}return out;};
 auto varied=[](const Frame& f){
   if(f.size()!=W*H*4)return false;
   unsigned lo=255,hi=0;for(size_t i=0;i<f.size();i+=4){lo=std::min(lo,unsigned(f[i]));hi=std::max(hi,unsigned(f[i]));if(f[i+3]!=255||f[i]!=f[i+1]||f[i]!=f[i+2])return false;}return hi-lo>25;
 };
 bool ok=state=="succeeded"&&option==enabled&&!varied(blank);
 request(0,17,128);auto a=wait();
 if(enabled){
   auto*controls=obs_source_properties(src);
   auto*seed=obs_properties_get(controls,"channel0_noise_seed");
   auto*file=obs_properties_get(controls,"channel0_file");
   ok&=seed&&obs_property_visible(seed)&&file&&!obs_property_visible(file);
   obs_properties_destroy(controls);
 }
 if(enabled){
   request(0,29,128);auto b=wait();
   request(0,17,128);auto repeat=wait();
   // Independent source with the same recipe uses the shared CPU field;
   // each retains its own graphics texture and survives peer destruction.
   auto *copySettings=obs_data_create();
   obs_data_set_int(copySettings,"preset",-1);obs_data_set_int(copySettings,"preset_schema",2);
   obs_data_set_int(copySettings,"source_width",W);obs_data_set_int(copySettings,"source_height",H);
   auto *peer=obs_source_create("hypershader_source","Noise cache peer",copySettings,nullptr);
   obs_data_release(copySettings);
   bool peerEqual=false,peerRetired=false;
   if(peer){
     obs_source_inc_showing(peer);
     auto *peerPriv=obs_source_get_private_settings(peer);
     obs_data_set_string(peerPriv,"hypershader_builder_compile_path",path);
     obs_data_set_string(peerPriv,"hypershader_builder_compile_state","pending");
     obs_data_release(peerPriv);
     auto *peerSettings=obs_source_get_settings(peer);
     obs_data_set_string(peerSettings,"shader_file",path);
     if(atelier){obs_data_set_int(peerSettings,"param_noise_mode",4);obs_data_set_int(peerSettings,"param_palette_mode",0);}
     obs_data_set_int(peerSettings,"channel0_type",4);
     obs_data_set_int(peerSettings,"channel0_noise_mode",0);
     obs_data_set_int(peerSettings,"channel0_noise_seed",17);
     obs_data_set_int(peerSettings,"channel0_noise_size",128);
     obs_data_set_int(peerSettings,"channel0_noise_octaves",3);
     obs_data_set_int(peerSettings,"channel0_noise_scale",8);
     obs_data_set_bool(peerSettings,"channel0_noise_tile",true);
     obs_source_update(peer,peerSettings);obs_data_release(peerSettings);
     for(int i=0;i<80;i++){
       drainUI();auto frame=capture(peer);
       if(frame==a&&varied(frame)){peerEqual=true;break;}
       std::this_thread::sleep_for(25ms);
     }
     obs_source_dec_showing(peer);obs_source_remove(peer);obs_source_release(peer);
     drainUI();obs_wait_for_destroy_queue();
     peerRetired=wait()==a;
   }
   ok&=peerEqual&&peerRetired;
   std::cout<<"FASTNOISE_PEER equal="<<peerEqual<<" independent="<<peerRetired<<std::endl;

   request(1,17,128);auto ridge=wait();
   request(2,17,128);auto cell=wait();
   request(3,17,128);auto warp=wait();
   request(0,17,128,4,1);auto one=wait();
   request(0,17,128,4,3,false);auto unwrapped=wait();
   request(0,29,128);auto target=wait();
   request(3,555,1024);std::this_thread::sleep_for(5ms);request(0,29,128);
   bool noStale=true;Frame latest;for(int i=0;i<30;i++){drainUI();latest=capture(src);noStale&=latest==target;std::this_thread::sleep_for(25ms);}
   request(0,29,999999);auto invalid=wait();
   request(3,333,1024);request(0,0,128,0);auto cleared=wait();
   ok&=varied(a)&&varied(b)&&varied(ridge)&&varied(cell)&&varied(warp)&&varied(one)&&varied(unwrapped)&&a!=b&&a==repeat&&a!=ridge&&a!=cell&&a!=warp&&a!=one&&a!=unwrapped&&latest==target&&noStale&&invalid==target&&cleared==blank;
   std::cout<<"FASTNOISE_CHANNEL seed="<<(a!=b)<<" repeat="<<(a==repeat)<<" ridged="<<(a!=ridge)<<" cellular="<<(a!=cell)<<" warp="<<(a!=warp)<<" octave="<<(a!=one)<<" tile="<<(a!=unwrapped)<<" latest="<<(latest==target&&noStale)<<" invalid_retained="<<(invalid==target)<<" cleared="<<(cleared==blank)<<std::endl;
 }else ok&=a==blank;
 // Exercise real OBS decoding and type retirement on both builds.
 request(0,0,128,1);auto image=wait();
 request(0,17,128);auto replacement=wait();
 request(0,0,128,1);auto imageAgain=wait();
 auto*imageProps=obs_source_properties(src);
 auto*seedProp=obs_properties_get(imageProps,"channel0_noise_seed");
 auto*fileProp=obs_properties_get(imageProps,"channel0_file");
 bool visibility=fileProp&&obs_property_visible(fileProp)&&(!seedProp||!obs_property_visible(seedProp));
 obs_properties_destroy(imageProps);
 request(0,0,128,0);auto empty=wait();
 bool switching=varied(image)&&imageAgain==image&&empty==blank&&visibility&&
   (enabled?varied(replacement)&&replacement!=image:replacement==blank);
 ok&=switching;
 std::cout<<"FASTNOISE_IMAGE_SWITCH image="<<varied(image)<<" restored="<<(imageAgain==image)<<" cleared="<<(empty==blank)<<" visibility="<<visibility<<" PASS="<<switching<<std::endl;
 obs_set_output_source(0,nullptr);obs_source_dec_showing(src);obs_source_remove(src);obs_source_release(src);drainUI();obs_wait_for_destroy_queue();obs_shutdown();
 std::cout<<"FASTNOISE_RESULT option="<<option<<" enabled="<<enabled<<" compile="<<state<<" PASS="<<ok<<std::endl;
 return ok?0:1;
}
