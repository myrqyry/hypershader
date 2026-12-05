// Loads the actual hypershader OBS module: native source playback, absent
// tracking passthrough, and camera-output feedback under isolated libobs.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <thread>
#include <string>
#include <chrono>
#include <vector>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cstdlib>
#include <mutex>
#include "interop/sight_matte_v1.h"
#include "interop/sight_matte_gpu_v1.h"
using namespace std::chrono_literals;
// Mirror the real main-thread dispatch used by Sight's isolated smoke.
std::mutex ui_mutex;
std::vector<std::pair<obs_task_t, void*>> ui_tasks;
void queue_ui(obs_task_t task,void* arg,bool wait){
 if(!task)return;
 if(wait){std::fprintf(stderr,"Unexpected synchronous UI task\n");std::abort();}
 std::lock_guard<std::mutex> lock(ui_mutex);ui_tasks.emplace_back(task,arg);
}
void drain_ui(){
 std::vector<std::pair<obs_task_t,void*>> tasks;
 {std::lock_guard<std::mutex> lock(ui_mutex);tasks.swap(ui_tasks);}
 for(auto& t:tasks)t.first(t.second);
}
constexpr unsigned W=320,H=192;
using Frame=std::vector<uint8_t>;
struct Fixture{gs_texture_t* tex=nullptr;};
Frame pattern(int step){
 Frame f(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  auto i=(y*W+x)*4;
  bool stripe=x>=unsigned(10+(step%11)*17)&&x<unsigned(75+(step%11)*17)&&y>40&&y<150;
  f[i]=stripe?235:uint8_t(40+x*110/W);
  f[i+1]=stripe?116:uint8_t(25+y*150/H);
  f[i+2]=stripe?52:uint8_t(70+x*60/W);
  f[i+3]=255;
 }
 return f;
}
const char* name(void*){return "moving local image";}
unsigned width(void*){return W;} unsigned height(void*){return H;}
void* create(obs_data_t*,obs_source_t*){
 auto* f=new Fixture;auto pixels=pattern(0);const uint8_t* ptr=pixels.data();
 obs_enter_graphics();f->tex=gs_texture_create(W,H,GS_RGBA,1,&ptr,GS_DYNAMIC);obs_leave_graphics();
 return f;
}
void destroy(void* data){
 auto* f=(Fixture*)data;
 obs_enter_graphics();if(f->tex)gs_texture_destroy(f->tex);obs_leave_graphics();
 delete f;
}
void video_render(void* data,gs_effect_t*){auto* f=(Fixture*)data;if(f->tex)obs_source_draw(f->tex,0,0,W,H,false);}
obs_source_info fixture_info {
 .id="original_instrument_input",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name,.create=create,.destroy=destroy,.get_width=width,.get_height=height,
 .video_render=video_render
};
Frame capture(obs_source_t* src){
 drain_ui();Frame pixels;obs_enter_graphics();
 auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(target&&stage&&gs_texrender_begin(target,W,H)){
  gs_projection_push();gs_matrix_push();gs_matrix_identity();
  gs_ortho(0,float(W),0,float(H),-100,100);
  obs_source_video_render(src);
  gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
  gs_stage_texture(stage,gs_texrender_get_texture(target));
  uint8_t* ptr=nullptr;uint32_t stride=0;
  if(gs_stagesurface_map(stage,&ptr,&stride)){
   pixels.resize(W*H*4);
   for(unsigned y=0;y<H;y++)memcpy(pixels.data()+y*W*4,ptr+y*stride,W*4);
   gs_stagesurface_unmap(stage);
  }
 }
 if(stage)gs_stagesurface_destroy(stage);
 if(target)gs_texrender_destroy(target);
 obs_leave_graphics();return pixels;
}
size_t delta(const Frame& a,const Frame& b){
 if(a.empty()||b.empty()||a.size()!=b.size())return 0;
 size_t n=0;for(size_t i=0;i<a.size();i+=4)for(int j=0;j<3;j++)n+=abs(int(a[i+j])-int(b[i+j]))>5;
 return n;
}
// Real model + production Living Field graph, isolated OBS context.
int main(int argc,char**argv){
 if(argc!=7||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_register_source(&fixture_info);
 obs_module_t *sight=nullptr,*hyper=nullptr;
 if(obs_open_module(&sight,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(sight)||
    obs_open_module(&hyper,argv[3],argv[4])!=MODULE_SUCCESS||!obs_init_module(hyper))return 4;
 auto* src=obs_source_create("original_instrument_input","Living subject",nullptr,nullptr);
 obs_source_inc_showing(src);obs_set_output_source(0,src);
 auto baseline=capture(src);
 auto* cfg=obs_data_create();obs_data_set_string(cfg,"model_path",argv[5]);
 obs_data_set_int(cfg,"matte_view",4);obs_data_set_int(cfg,"cutout_device",2);
 auto* cutout=obs_source_create("lll.sight.u2net_filter","Matte producer",cfg,nullptr);obs_data_release(cfg);
 if(!cutout)return 5;
 obs_source_filter_add(src,cutout);
 cfg=obs_data_create();obs_data_set_int(cfg,"preset",-1);
 obs_data_set_bool(cfg,"sight_use_tracking",true);obs_data_set_string(cfg,"shader_file",argv[6]);
 obs_data_set_int(cfg,"param_sight_clip",1);obs_data_set_double(cfg,"param_sight_matte_seed",1);
 obs_data_set_double(cfg,"param_effect_mix",1);obs_data_set_double(cfg,"param_audio_seed",0);
 auto* filter=obs_source_create("hypershader_filter","Living consumer",cfg,nullptr);obs_data_release(cfg);
 if(!filter)return 6;
 obs_source_filter_add(src,filter);
 auto cs=[&](const char*k){calldata_t a{};bool ok=proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_matte_gpu_stats_v1",&a);int64_t n=ok?calldata_int(&a,k):-1;calldata_free(&a);return n;};
 Frame current;
 auto wait=[&](auto predicate,int attempts=250){for(int i=0;i<attempts;++i){std::this_thread::sleep_for(40ms);current=capture(src);if(predicate())return true;}return false;};
 bool ready=wait([&]{return delta(current,baseline)>1000&&(cs("borrowed_draws")>0||cs("private_uploads")>0);});
 auto borrowed=cs("borrowed_draws"),uploaded=cs("private_uploads");
 obs_source_set_enabled(cutout,false);
 bool lost=wait([&]{return current==baseline;},70);
 obs_source_set_enabled(cutout,true);
 bool restored=wait([&]{return delta(current,baseline)>1000&&(cs("borrowed_draws")>borrowed||cs("private_uploads")>uploaded);});
 printf("LIVING_SIGHT_NATIVE ready=%d lost=%d restored=%d borrowed=%lld uploads=%lld PASS=%d\n",ready,lost,restored,(long long)borrowed,(long long)uploaded,ready&&lost&&restored);
 obs_set_output_source(0,nullptr);obs_source_filter_remove(src,filter);obs_source_filter_remove(src,cutout);
 obs_source_release(filter);obs_source_release(cutout);obs_source_dec_showing(src);obs_source_release(src);drain_ui();obs_wait_for_destroy_queue();obs_shutdown();
 return !(ready&&lost&&restored);
}
