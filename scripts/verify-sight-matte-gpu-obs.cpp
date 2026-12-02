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
// Real producer model + native filter chain. Model content is intentionally
// external; this fixture is a synthetic test image, not a depth estimator.

#include "verify-sight-shared-leases.hpp"
int main(int argc,char**argv){
 if(argc!=7||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;
 v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_register_source(&fixture_info);
 obs_module_t *sight=nullptr,*hyper=nullptr;
 if(obs_open_module(&sight,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(sight)||
    obs_open_module(&hyper,argv[3],argv[4])!=MODULE_SUCCESS||!obs_init_module(hyper))return 4;
 auto* src=obs_source_create("original_instrument_input","Matte source",nullptr,nullptr);
 obs_source_inc_showing(src);obs_set_output_source(0,src);
 auto baseline=capture(src);
 auto* cfg=obs_data_create();obs_data_set_string(cfg,"model_path",argv[5]);
 obs_data_set_int(cfg,"matte_view",4);obs_data_set_int(cfg,"cutout_device",2);
 auto* cutout=obs_source_create("lll.sight.u2net_filter","Matte producer",cfg,nullptr);obs_data_release(cfg);
 if(!cutout)return 5;
 obs_source_filter_add(src,cutout);
 cfg=obs_data_create();obs_data_set_int(cfg,"preset",-1);
 obs_data_set_bool(cfg,"sight_use_tracking",true);obs_data_set_string(cfg,"shader_file",argv[6]);
 auto* filter=obs_source_create("hypershader_filter","Matte consumer",cfg,nullptr);obs_data_release(cfg);
 if(!filter)return 6;
 obs_source_filter_add(src,filter);
 auto stat=[](obs_source_t* s,const char* proc,const char* key){
    calldata_t a{};bool ok=proc_handler_call(obs_source_get_proc_handler(s),proc,&a);
    int64_t n=ok?calldata_int(&a,key):-1;calldata_free(&a);return n;
 };
 auto cs=[&](const char*k){return stat(filter,"hypershader_matte_gpu_stats_v1",k);};
 auto ps=[&](const char*k){return stat(cutout,"sight_matte_gpu_stats_v1",k);};
 Frame current;
 auto wait=[&](auto predicate,int attempts=250){
    for(int i=0;i<attempts;++i){std::this_thread::sleep_for(40ms);current=capture(src);if(predicate())return true;}return false;
 };
 const bool legacy=std::getenv("SIGHT_TEST_MATTE_LEGACY")!=nullptr;
 bool ready=wait([&]{return delta(current,baseline)>1000&&(legacy?cs("private_uploads")>0:cs("borrowed_draws")>0);});
 bool good=ready;
 if(std::getenv("SIGHT_TEST_RENDER_BENCH")){
    // Same local model, shader and composed scene in both modes. The
    // elapsed measurement includes graphics ownership and synchronous
    // readback; it is NOT a GPU timer or production streaming FPS.
    auto* scene=obs_scene_create_private("Matte benchmark scene");
    auto* item=scene?obs_scene_add(scene,src):nullptr;
    auto* scene_source=scene?obs_scene_get_source(scene):nullptr;
    std::vector<double> times;
    if(item&&scene_source&&ready){
        for(int i=0;i<20;++i){capture(scene_source);std::this_thread::sleep_for(10ms);}
        for(int i=0;i<100;++i){
            auto begin=std::chrono::steady_clock::now();
            auto frame=capture(scene_source);
            auto end=std::chrono::steady_clock::now();
            good &= frame.size()==baseline.size()&&delta(frame,baseline)>1000;
            times.push_back(std::chrono::duration<double,std::milli>(end-begin).count());
            std::this_thread::sleep_for(10ms);
        }
        std::sort(times.begin(),times.end());
        printf("MATTE_SCENE_TIMING legacy=%d n=%zu median_ms=%.4f p95_ms=%.4f private_uploads=%lld borrowed_draws=%lld valid=%d\n",
            legacy,times.size(),times[times.size()/2],times[94],(long long)cs("private_uploads"),(long long)cs("borrowed_draws"),good);
    }else good=false;
    if(scene)obs_scene_release(scene);
 }

 if(legacy){good &= cs("borrowed_draws")==0;}
 else{
    auto before=cs("borrowed_draws");good &= wait([&]{return cs("borrowed_draws")>before+5;})&&cs("private_uploads")==0;
    if(std::getenv("SIGHT_TEST_SHARED_READERS"))
        good &= verify_shared_leases(cutout,SIGHT_MATTE_GPU_PROC_V2,750,ps,
            [&]{capture(src);},[&]{return cs("borrowed_draws");});
    if(std::getenv("SIGHT_TEST_EFFECT_CHAIN")){
        // Two actual renderers, not merely diagnostic token readers.
        auto* settings=obs_source_get_settings(filter);
        obs_data_set_bool(settings,"sight_preserve_coordinates",true);
        obs_source_update(filter,settings);
        auto* second=obs_source_create_private("hypershader_filter","Second matte shader",settings);
        obs_data_release(settings);
        bool both=false,blocked=false,resumed_chain=false,clean=false;
        if(second){
            obs_source_filter_add(src,second);
            auto cs2=[&](const char*k){return stat(second,"hypershader_matte_gpu_stats_v1",k);};
            auto start1=cs("borrowed_draws"),start2=cs2("borrowed_draws");
            both=wait([&]{return cs("borrowed_draws")>start1+5&&cs2("borrowed_draws")>start2+5&&delta(current,baseline)>1000;},100)
                 &&cs("private_uploads")==0&&cs2("private_uploads")==0;
            settings=obs_source_get_settings(filter);
            obs_data_set_bool(settings,"sight_preserve_coordinates",false);
            obs_source_update(filter,settings);
            std::this_thread::sleep_for(100ms);capture(src);
            auto stopped=cs2("borrowed_draws");start1=cs("borrowed_draws");
            blocked=wait([&]{return cs("borrowed_draws")>start1+8;},100)&&cs2("borrowed_draws")==stopped;
            obs_data_set_bool(settings,"sight_preserve_coordinates",true);
            obs_source_update(filter,settings);obs_data_release(settings);
            resumed_chain=wait([&]{return cs2("borrowed_draws")>stopped+5;},100);
            obs_enter_graphics();clean=ps("active")==0;obs_leave_graphics();
            obs_source_filter_remove(src,second);obs_source_release(second);
        }
        printf("MATTE_EFFECT_CHAIN both=%d revoked=%d restored=%d released=%d\n",both,blocked,resumed_chain,clean);
        good &= both&&blocked&&resumed_chain&&clean;
    }
    sight_matte_gpu_provider_v1 p{};p.abi_version=SIGHT_MATTE_GPU_ABI_V1;p.struct_size=sizeof(p);
    calldata_t a{};calldata_set_ptr(&a,"provider",&p);
    bool found=proc_handler_call(obs_source_get_proc_handler(cutout),SIGHT_MATTE_GPU_PROC_V1,&a)&&p.acquire&&p.release;calldata_free(&a);
    bool parity=false,reused=false,nested=false;
    for(int i=0;found&&i<100&&!(parity&&reused&&nested);++i){
        obs_enter_graphics();
        sight_matte_gpu_view_v1 view{};view.abi_version=SIGHT_MATTE_GPU_ABI_V1;view.struct_size=sizeof(view);
        if(p.acquire(p.context,750,&view)){
            auto other=view;nested |= !p.acquire(p.context,750,&other);
            sight_matte_v1 cpu{};cpu.abi_version=SIGHT_MATTE_ABI_V1;cpu.struct_size=sizeof(cpu);
            calldata_t call{};calldata_set_ptr(&call,"snapshot",&cpu);calldata_set_int(&call,"max_age_ms",750);calldata_set_int(&call,"known_sequence",0);
            bool ok=proc_handler_call(obs_source_get_proc_handler(cutout),"sight_matte_read_v1",&call)&&calldata_bool(&call,"available");calldata_free(&call);
            if(ok&&cpu.sequence==view.sequence&&cpu.width==view.width&&cpu.height==view.height){
                auto* stage=gs_stagesurface_create(view.width,view.height,GS_R8);
                if(stage){gs_stage_texture(stage,(gs_texture_t*)view.texture);uint8_t* data=nullptr;uint32_t pitch=0;
                    if(gs_stagesurface_map(stage,&data,&pitch)){bool equal=data&&pitch>=view.width;
                        for(unsigned y=0;equal&&y<view.height;++y)equal &= !memcmp(data+y*pitch,cpu.pixels+y*view.width,view.width);
                        parity |= equal;gs_stagesurface_unmap(stage);}
                    gs_stagesurface_destroy(stage);}
            }
            auto seq=view.sequence;auto tex=view.texture;auto uploads=ps("uploads");p.release(p.context);
            if(p.acquire(p.context,750,&view)){reused |= view.sequence==seq&&view.texture==tex&&ps("uploads")==uploads;p.release(p.context);}
        }
        obs_leave_graphics();std::this_thread::sleep_for(20ms);
    }
    obs_source_set_enabled(filter,false);
    bool reclaimed=wait([&]{return ps("bytes")==0;},100);
    obs_enter_graphics();auto uploads=ps("uploads");
    sight_matte_gpu_view_v1 cold{};cold.abi_version=SIGHT_MATTE_GPU_ABI_V1;cold.struct_size=sizeof(cold);
    bool accepted=found&&p.acquire(p.context,750,&cold);if(accepted)p.release(p.context);
    bool cold_ok=found&&!accepted&&ps("uploads")==uploads;
    obs_leave_graphics();
    obs_source_set_enabled(filter,true);before=cs("borrowed_draws");
    bool resumed=wait([&]{return cs("borrowed_draws")>before&&delta(current,baseline)>1000;});
    printf("MATTE_GPU parity=%d reuse=%d nested=%d reclaimed=%d cold=%d resumed=%d private=%lld\n",parity,reused,nested,reclaimed,cold_ok,resumed,(long long)cs("private_uploads"));
    good &= found&&parity&&reused&&nested&&reclaimed&&cold_ok&&resumed;
    auto* off=obs_data_create();obs_data_set_string(off,"mode_id","off");
    auto* barrier=obs_source_create_private("lll.sight.preprocessors_filter","Unknown transform",off);obs_data_release(off);
    bool blocked=false,unblocked=false;
    if(barrier){
        obs_source_filter_add(src,barrier);
        obs_source_filter_set_order(src,barrier,OBS_ORDER_MOVE_UP);
        bool placed=obs_filter_get_target(filter)==barrier;
        std::this_thread::sleep_for(100ms);before=cs("borrowed_draws");
        blocked=placed&&wait([&]{return current==baseline;},100)&&cs("borrowed_draws")==before;
        obs_source_filter_remove(src,barrier);obs_source_release(barrier);
        unblocked=wait([&]{return cs("borrowed_draws")>before&&delta(current,baseline)>1000;});
    }
    auto* other=obs_source_create("original_instrument_input","Other camera",nullptr,nullptr);
    bool invalidated=false,reparent_restored=false;
    if(other){
        obs_source_filter_remove(src,cutout);obs_source_filter_add(other,cutout);
        obs_enter_graphics();
        sight_matte_gpu_view_v1 check{};check.abi_version=SIGHT_MATTE_GPU_ABI_V1;check.struct_size=sizeof(check);
        bool leased=found&&p.acquire(p.context,750,&check);
        if(leased)p.release(p.context);
        invalidated=found&&!leased;obs_leave_graphics();
        capture(other);
        obs_source_filter_remove(other,cutout);obs_source_filter_add(src,cutout);
        obs_source_filter_set_order(src,cutout,OBS_ORDER_MOVE_UP);
        before=cs("borrowed_draws");
        reparent_restored=wait([&]{return cs("borrowed_draws")>before&&delta(current,baseline)>1000;});
        obs_source_release(other);
    }
    printf("MATTE_GPU_TOPOLOGY blocked=%d unblocked=%d reparent_invalid=%d restored=%d\n",
        blocked,unblocked,invalidated,reparent_restored);
    good &= blocked&&unblocked&&invalidated&&reparent_restored;

 }
 obs_source_set_enabled(cutout,false);
 bool lost=wait([&]{return current==baseline;},100);
 obs_source_set_enabled(cutout,true);
 bool restored=wait([&]{return delta(current,baseline)>1000;});
 if(std::getenv("SIGHT_TEST_MATCHED_CHAIN")){
    auto* cfg=obs_source_get_settings(filter);
    obs_data_set_bool(cfg,"sight_preserve_coordinates",true);
    obs_source_update(filter,cfg);
    auto* second=obs_source_create_private("hypershader_filter","Matched second matte",cfg);
    obs_data_release(cfg);
    bool pass=ready&&second;
    if(second){
        obs_source_filter_add(src,second);
        auto cs2=[&](const char*k){return stat(second,"hypershader_matte_gpu_stats_v1",k);};
        pass &= wait([&]{return cs2("borrowed_draws")>5;});
        auto change=[&](bool shared){
            for(auto* f:{filter,second}){
                auto* settings=obs_source_get_settings(f);
                obs_data_set_bool(settings,"sight_prefer_gpu_maps",shared);
                obs_source_update(f,settings);obs_data_release(settings);
            }
        };
        change(false);
        auto b1=cs("borrowed_draws"),b2=cs2("borrowed_draws");
        bool cpu=wait([&]{return cs("private_uploads")>1&&cs2("private_uploads")>1;},100);
        cpu &= cs("borrowed_draws")==b1&&cs2("borrowed_draws")==b2;
        change(true);
        bool gpu=wait([&]{return cs("borrowed_draws")>b1+5&&cs2("borrowed_draws")>b2+5;},100);
        printf("MATCHED_CHAIN_SWITCH cpu=%d gpu=%d\n",cpu,gpu);
        // Same two effects and model, alternate paths in this process.
        // The scene is kept identical, and each phase is warmed up.
        auto* scene=obs_scene_create_private("Matched two-effect scene");
        auto* item=scene?obs_scene_add(scene,src):nullptr;
        auto* scene_source=scene?obs_scene_get_source(scene):nullptr;
        bool benchmark=cpu&&gpu&&item&&scene_source;
        Frame reference;
        for(int repeat=0;benchmark&&repeat<3;++repeat){
            for(bool shared:{false,true}){
                auto p1=cs("private_uploads"),p2=cs2("private_uploads");
                auto d1=cs("borrowed_draws"),d2=cs2("borrowed_draws");
                change(shared);
                bool ready_mode=wait([&]{return shared?(cs("borrowed_draws")>d1+5&&cs2("borrowed_draws")>d2+5):
                    (cs("private_uploads")>p1&&cs2("private_uploads")>p2);},100);
                for(int j=0;j<20;++j){capture(scene_source);std::this_thread::sleep_for(35ms);}
                p1=cs("private_uploads");p2=cs2("private_uploads");
                d1=cs("borrowed_draws");d2=cs2("borrowed_draws");
                const auto u=ps("uploads");
                std::vector<double> timings;
                bool pixels=ready_mode;
                for(int j=0;j<60;++j){
                    auto begin=std::chrono::steady_clock::now();
                    auto frame=capture(scene_source);
                    timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
                    pixels &= frame.size()==baseline.size()&&delta(frame,baseline)>1000;
                    if(reference.empty())reference=frame;
                    // Actual normalized alpha output should not materially
                    // differ on the fixed fixture after warmup.
                    pixels &= frame.size()==reference.size()&&delta(frame,reference)<W*H/100;
                    std::this_thread::sleep_for(35ms);
                }
                std::sort(timings.begin(),timings.end());
                auto private1=cs("private_uploads")-p1,private2=cs2("private_uploads")-p2;
                auto borrowed1=cs("borrowed_draws")-d1,borrowed2=cs2("borrowed_draws")-d2;
                bool path=shared?(private1==0&&private2==0&&borrowed1>=30&&borrowed2>=30):
                    (private1>0&&private2>0&&borrowed1==0&&borrowed2==0);
                printf("MATCHED_SCENE repeat=%d shared=%d median_ms=%.4f p95_ms=%.4f private1=%lld private2=%lld producer=%lld borrowed1=%lld borrowed2=%lld valid=%d\n",
                    repeat+1,shared,timings[30],timings[56],(long long)private1,(long long)private2,(long long)(ps("uploads")-u),(long long)borrowed1,(long long)borrowed2,pixels&&path);
                benchmark &= pixels&&path;
            }
        }
        if(scene)obs_scene_release(scene);
        pass &= benchmark;

        pass &= cpu&&gpu;
        obs_source_filter_remove(src,second);obs_source_release(second);
    }
    good &= pass;
 }

 if(std::getenv("SIGHT_TEST_EFFECT_CHAIN")){
    auto* cfg=obs_source_get_settings(filter);
    obs_data_set_bool(cfg,"sight_preserve_coordinates",true);obs_source_update(filter,cfg);
    std::string different=std::string(argv[4])+"/shaders/tests/sight_matte_pipeline_probe.effect";
    obs_data_set_string(cfg,"shader_file",different.c_str());
    obs_source_update(filter,cfg);obs_data_release(cfg);
    bool revoked=false;
    for(int j=0;j<50&&!revoked;++j){
        std::this_thread::sleep_for(40ms);capture(src);
        calldata_t args{};bool called=proc_handler_call(obs_source_get_proc_handler(filter),"hypershader_coordinate_assertion_v1",&args);
        revoked=called&&!calldata_bool(&args,"preserves_coordinates");calldata_free(&args);
    }
    printf("MATTE_CHAIN_SHADER_CHANGE revoked=%d\n",revoked);
    good &= revoked;
 }
 printf("MATTE_GPU ready=%d lost=%d restored=%d legacy=%d PASS=%d\n",ready,lost,restored,legacy,good&&lost&&restored);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(src);
 obs_source_filter_remove(src,filter);obs_source_release(filter);drain_ui();
 obs_source_filter_remove(src,cutout);obs_source_release(cutout);obs_source_release(src);
 drain_ui();obs_wait_for_destroy_queue();drain_ui();obs_shutdown();
 return !(good&&lost&&restored);
}
