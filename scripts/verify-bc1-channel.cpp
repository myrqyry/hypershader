// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the registered source, not an isolated texture loader.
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
static bool colored(const Frame &frame,bool alpha=false)
{
 if(frame.size()!=W*H*4)return false;
 const auto *a=frame.data()+(H/2*W+W/4)*4;
 const auto *b=frame.data()+(H/2*W+3*W/4)*4;
 return a[0]>240&&a[1]<10&&(alpha?(a[2]>=62&&a[2]<=66):a[2]<10)&&a[3]>240&&
        b[0]<10&&b[1]>240&&(alpha?(b[2]>=190&&b[2]<=194):b[2]<10)&&b[3]>240;
}
int main(int argc,char**argv){
 if(argc!=7||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*cfg=obs_data_create();
 obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
 obs_data_set_int(cfg,"source_width",W);obs_data_set_int(cfg,"source_height",H);
 auto*src=obs_source_create("hypershader_source","BC1 channel probe",cfg,nullptr);obs_data_release(cfg);
 if(!src)return 5;
 obs_source_inc_showing(src);obs_set_output_source(0,src);
 const char*path="shaders/tests/bc1_channel_probe.effect";
 auto*priv=obs_source_get_private_settings(src);
 obs_data_set_string(priv,"hypershader_builder_compile_path",path);
 obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
 cfg=obs_source_get_settings(src);obs_data_set_string(cfg,"shader_file",path);
 obs_source_update(src,cfg);obs_data_release(cfg);
 auto request=[&](int type,const char *file){
  auto*settings=obs_source_get_settings(src);
  obs_data_set_int(settings,"channel0_type",type);
  obs_data_set_string(settings,"channel0_file",file);
  obs_source_update(src,settings);obs_data_release(settings);
 };
 auto wait=[&](){Frame out;for(int i=0;i<40;i++){drainUI();out=capture(src);std::this_thread::sleep_for(25ms);}return out;};
 const auto blank=wait();
 priv=obs_source_get_private_settings(src);
 std::string state=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);
 request(1,argv[3]);const auto valid=wait();
 request(1,argv[4]);const auto bad=wait();
 request(0,"");const auto cleared=wait();
 request(1,argv[3]);const auto restored=wait();
 request(1,argv[5]);const auto bc3=wait();
 request(1,argv[6]);const auto mismatch=wait();
 request(1,argv[3]);const auto bc1Again=wait();
 const bool alphaOK=colored(bc3,true)&&bc3!=valid&&mismatch==bc3&&bc1Again==valid;
 std::cout<<"BC3_SOURCE sampled_alpha="<<colored(bc3,true)<<" mismatch_retained="<<(mismatch==bc3)<<" bc1_restored="<<(bc1Again==valid)<<" PASS="<<alphaOK<<std::endl;
 // A second real registered source must sample the same immutable texture,
 // and destroying it must not invalidate the original source.
 auto*peerSettings=obs_source_get_settings(src);
 auto*peer=obs_source_create("hypershader_source","BC1 shared peer",peerSettings,nullptr);
 obs_data_release(peerSettings);
 bool peerEqual=false, peerRetired=false;
 if(peer){
   obs_source_inc_showing(peer);
   for(int i=0;i<80;i++){
     drainUI();auto frame=capture(peer);
     if(frame==valid&&colored(frame)){peerEqual=true;break;}
     std::this_thread::sleep_for(25ms);
   }
   obs_source_dec_showing(peer);obs_source_remove(peer);obs_source_release(peer);
   drainUI();obs_wait_for_destroy_queue();
   peerRetired=wait()==valid;
 }
 std::cout<<"COMPRESSED_SOURCE_PEER equal="<<peerEqual<<" survives="<<peerRetired<<" PASS="<<(peerEqual&&peerRetired)<<std::endl;
 const bool ok=peerEqual&&peerRetired&&alphaOK&&state=="succeeded"&&colored(valid)&&valid!=blank&&bad==valid&&cleared==blank&&restored==valid;
 std::cout<<"BC1_SOURCE compile="<<state<<" colored="<<colored(valid)<<" invalid_retained="<<(bad==valid)
          <<" cleared="<<(cleared==blank)<<" restored="<<(restored==valid)<<" PASS="<<ok<<std::endl;
 obs_set_output_source(0,nullptr);obs_source_dec_showing(src);obs_source_remove(src);obs_source_release(src);
 drainUI();obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
