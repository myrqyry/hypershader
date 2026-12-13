// Real native filter graph: independently solved CPU field, exact fixed mask,
// progress across frames, residual and reset. Never uses the live OBS profile.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <vector>
#include <mutex>
#include <thread>
#include <chrono>
#include <string>
#include <fstream>
#include <iostream>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <filesystem>
using namespace std::chrono_literals;
using Frame=std::vector<uint8_t>;
static std::mutex guard;
static std::vector<std::pair<obs_task_t,void*>> tasks;
static void queue(obs_task_t f,void*p,bool wait){if(wait)std::abort();std::lock_guard lock(guard);tasks.emplace_back(f,p);}
static void drain(){std::vector<std::pair<obs_task_t,void*>> t;{std::lock_guard lock(guard);t.swap(tasks);}for(auto&v:t)v.first(v.second);}
static unsigned W=128,H=64;
static Frame capture(obs_source_t* src){
 Frame f;obs_enter_graphics();
 auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(rt&&stage&&gs_texrender_begin(rt,W,H)){
  vec4 zero{};gs_clear(GS_CLEAR_COLOR,&zero,0,0);gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,W,0,H,-100,100);
  obs_source_video_render(src);gs_matrix_pop();gs_projection_pop();gs_texrender_end(rt);
  gs_stage_texture(stage,gs_texrender_get_texture(rt));uint8_t*p=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&p,&pitch)){f.resize(W*H*4);for(unsigned y=0;y<H;y++)memcpy(f.data()+y*W*4,p+y*pitch,W*4);gs_stagesurface_unmap(stage);}
 }
 if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);obs_leave_graphics();return f;
}
static Frame read(const std::string&path){std::ifstream f(path,std::ios::binary);return Frame((std::istreambuf_iterator<char>(f)),{});}
static unsigned worst(const Frame&a,const Frame&b){
 if(a.size()!=W*H*4||a.size()!=b.size())return 1000;
 unsigned e=0;for(size_t i=0;i<a.size();i++)e=std::max(e,unsigned(std::abs(int(a[i])-int(b[i]))));return e;
}
int main(int argc,char**argv){
 if(argc!=5||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queue);
 obs_audio_info a{};a.samples_per_sec=48000;a.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&a))return 3;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);obs_data_set_int(cfg,"preset",1);obs_data_set_int(cfg,"preset_schema",2);
 obs_data_set_string(cfg,"shader_file","shaders/curve-import-test/blank.effect");
 auto*src=obs_source_create("hypershader_source","Harmonic fixture",cfg,nullptr);obs_data_release(cfg);if(!src)return 5;
 obs_source_inc_showing(src);obs_set_output_source(0,src);
 for(int i=0;i<20;i++){drain();capture(src);std::this_thread::sleep_for(20ms);}
 auto dry=capture(src);
 cfg=obs_data_create();obs_data_set_int(cfg,"preset",1);obs_data_set_int(cfg,"preset_schema",2);
 const char*path="shaders/curve-import-test/harmonic.effect";
 obs_data_set_string(cfg,"shader_file",path);
 obs_data_set_double(cfg,"param_diagnostics",2);obs_data_set_double(cfg,"param_reset_field",1);
 auto*filter=obs_source_create("hypershader_filter","Harmonic GPU",cfg,nullptr);obs_data_release(cfg);if(!filter)return 6;
 auto*priv=obs_source_get_private_settings(filter);obs_data_set_string(priv,"hypershader_builder_compile_path",path);obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
 obs_source_filter_add(src,filter);
 std::string state;
 auto wait=[&](int n){Frame f;for(int i=0;i<n;i++){drain();f=capture(src);std::this_thread::sleep_for(18ms);}return f;};
 auto set=[&](const char*k,double v){auto*d=obs_source_get_settings(filter);obs_data_set_double(d,k,v);obs_source_update(filter,d);obs_data_release(d);};
 for(int i=0;i<200;i++){wait(1);priv=obs_source_get_private_settings(filter);state=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);if(state=="failed"||state=="succeeded")break;}
 auto ref=read(std::string(argv[3])+"/field.rgba"),mask=read(std::string(argv[3])+"/mask.rgba");
 const std::string caseName=argv[4];
 bool texture=caseName=="texture",missing_ok=true,wrong_ok=true,wrong_size_ok=true,recovery_ok=true;
 auto bind=[&](const std::string& file){
   auto*d=obs_source_get_settings(filter);
   obs_data_set_int(d,"channel0_type",file.empty()?0:1);
   obs_data_set_string(d,"channel0_file",file.c_str());
   obs_source_update(filter,d);obs_data_release(d);
 };
 if(texture){
   missing_ok=worst(dry,wait(8))==0;
   bind(std::string(argv[3])+"/constraints.png");
   wait(30);
 }
 auto initial=wait(8);set("param_reset_field",0);
 auto early=wait(4),final=early;
 const int budget=caseName=="linear"?110:600;
 int captures=0;
 const auto started=std::chrono::steady_clock::now();
 while(captures<budget){
   const int batch=std::min(10,budget-captures);
   final=wait(batch);captures+=batch;
   if(worst(final,ref)<=3)break;
 }
 const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
 auto initial_error=worst(initial,ref),early_error=worst(early,ref),final_error=worst(final,ref);
 set("param_diagnostics",0);auto display=wait(6);
 unsigned display_error=worst(display,read(std::string(argv[3])+"/display.rgba"));
 set("param_diagnostics",1);auto gotmask=wait(6);
 unsigned mask_error=worst(gotmask,mask);
 unsigned fixed_error=0;if(final.size()==ref.size()&&ref.size()==mask.size()&&ref.size()==W*H*4){for(size_t i=0;i<ref.size();i+=4)if(mask[i]==255)for(int c=0;c<3;c++)fixed_error=std::max(fixed_error,unsigned(std::abs(int(final[i+c])-int(ref[i+c]))));}else fixed_error=1000;
 set("param_diagnostics",3);auto residual=wait(6);unsigned maxres=0;for(size_t i=0;i<residual.size();i++)if(i%4!=3)maxres=std::max(maxres,unsigned(residual[i]));
 // Observe the GPU's own status rather than the CPU-reference early exit.
 auto statusIs=[](const Frame& f,bool green){
   if(f.size()!=W*H*4)return false;
   const size_t i=4*((H/2)*W+W/2);
   return green?f[i]==0&&f[i+1]==255:f[i]==255&&f[i+1]==0;
 };
 set("param_diagnostics",4);
 bool stopped=false;int settleCaptures=0;
 while(settleCaptures<600){
   auto s=wait(10);settleCaptures+=10;
   if(statusIs(s,true)){stopped=true;break;}
 }
 set("param_diagnostics",2);auto settled=wait(5),frozen=wait(20);
 bool frozen_ok=stopped&&worst(settled,ref)<=3&&worst(settled,frozen)==0;
 set("param_diagnostics",4);set("param_auto_stop",0);
 bool disabled_ok=statusIs(wait(5),false);
 set("param_auto_stop",1);
 bool enabled_ok=statusIs(wait(10),true);
 bool swap_ok=true,reload_ok=true,reload_preserved=true;
 if(texture){
   // Replace valid atlas while frozen, without touching reset.
   bind(std::string(argv[3])+"/changed.png");
   auto newref=read(std::string(argv[3])+"/changed-field.rgba");
   set("param_diagnostics",2);
   Frame changed;for(int i=0;i<60;i++){changed=wait(10);if(worst(changed,newref)<=3)break;}
   set("param_diagnostics",4);
   bool changedStopped=false;for(int i=0;i<60;i++){if(statusIs(wait(10),true)){changedStopped=true;break;}}
   set("param_diagnostics",2);
   swap_ok=changedStopped&&worst(wait(10),newref)<=3;
   auto changedPath=std::string(argv[3])+"/changed.png";
   auto clickReload=[&](){
     auto*p=obs_source_properties(filter);
     auto*b=p?obs_properties_get(p,"channel0_reload_image"):nullptr;
     bool found=b&&obs_property_visible(b);
     if(found)obs_property_button_clicked(b,filter);
     if(p)obs_properties_destroy(p);
     return found;
   };
   std::filesystem::copy_file(std::string(argv[3])+"/constraints.png",changedPath,std::filesystem::copy_options::overwrite_existing);
   auto before=wait(10);
   reload_ok=clickReload()&&worst(before,newref)<=3;
   for(int i=0;i<60;i++){auto f=wait(10);if(worst(f,ref)<=3)break;}
   reload_ok&=worst(wait(10),ref)<=3;
   std::ofstream(changedPath,std::ios::binary|std::ios::trunc)<<"not an image";
   reload_preserved=clickReload()&&worst(wait(40),ref)<=3;
   bind(std::string(argv[3])+"/constraints.png");
   wait(30);
 }
 set("param_diagnostics",4);set("param_reset_field",1);
 bool reset_status=statusIs(wait(8),false);
 set("param_diagnostics",2);auto reset=wait(8);
 if(texture){
   bind(std::string(argv[3])+"/wrong.png");
   wrong_ok=worst(dry,wait(35))==0;
   bind(std::string(argv[3])+"/wrong-size.png");
   wrong_size_ok=worst(dry,wait(35))==0;
   bind(std::string(argv[3])+"/constraints.png");
   recovery_ok=worst(initial,wait(35))<=1;
   bind("");
   missing_ok&=worst(dry,wait(8))==0;
 }
 set("param_effect_mix",0);auto bypass=wait(6);
 bool ok=state=="succeeded"&&((caseName=="dense"||caseName=="gradient"||caseName=="random")|| (initial_error>20&&early_error<initial_error))&&final_error<=3&&display_error<=3&&mask_error==0&&fixed_error<=1&&maxres<=5&&worst(initial,reset)<=1&&worst(dry,bypass)==0&&missing_ok&&wrong_ok&&wrong_size_ok&&recovery_ok&&frozen_ok&&disabled_ok&&enabled_ok&&swap_ok&&reset_status&&reload_ok&&reload_preserved;
 std::cout<<"HARMONIC_GPU case="<<caseName<<" captures="<<captures<<" seconds="<<seconds<<" state="<<state<<" initial_error="<<initial_error<<" early_error="<<early_error<<" final_error="<<final_error<<" display_error="<<display_error<<" mask_error="<<mask_error<<" fixed_error="<<fixed_error<<" residual_code="<<maxres<<" reset_error="<<worst(initial,reset)<<" dry_error="<<worst(dry,bypass)<<" missing="<<missing_ok<<" wrong="<<wrong_ok<<" wrong_size="<<wrong_size_ok<<" recovery="<<recovery_ok<<" settle_captures="<<settleCaptures<<" stopped="<<stopped<<" frozen="<<frozen_ok<<" disabled="<<disabled_ok<<" enabled="<<enabled_ok<<" swap="<<swap_ok<<" reset_status="<<reset_status<<" reload="<<reload_ok<<" reload_preserved="<<reload_preserved<<" PASS="<<ok<<std::endl;
 obs_source_filter_remove(src,filter);obs_source_remove(filter);obs_source_release(filter);obs_set_output_source(0,nullptr);obs_source_dec_showing(src);obs_source_remove(src);obs_source_release(src);drain();obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
