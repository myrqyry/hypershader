// Loads the actual hypershader OBS module: native source playback, absent
// tracking passthrough, and camera-output feedback under isolated libobs.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <thread>
#include <chrono>
#include <vector>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <atomic>
#include <string>
#include "interop/sight_depth_v1.h"
#include "interop/sight_flow_v1.h"
#include "interop/sight_depth_gpu_v1.h"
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
struct Fixture{gs_texture_t* tex=nullptr,*alternate=nullptr;bool changed=false;uint64_t revision=1;};
static Fixture* motion_fixture=nullptr;
static std::atomic<bool> content_provider_valid{true},content_alternate{false};
struct RevisionProvider {
 uint32_t size,abi;void* context;int (*read)(void*,uint64_t*,uint64_t*);
};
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
void* create(obs_data_t*,obs_source_t* source){
 auto* f=new Fixture;motion_fixture=f;auto pixels=pattern(0);
 if(std::getenv("SIGHT_TEST_CONTENT_PROVENANCE")){
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
        int noise=int(((x*73856093u)^(y*19349663u))%65)-32;
        for(unsigned c=0;c<3;++c){auto j=4*(y*W+x)+c;pixels[j]=uint8_t(std::clamp(int(pixels[j])+noise,0,255));}
    }
    proc_handler_add(obs_source_get_proc_handler(source),"void renderloom_revision_provider_v1(in ptr provider)",
        [](void* context,calldata_t* a){
            auto* p=static_cast<RevisionProvider*>(calldata_ptr(a,"provider"));
            if(p&&p->size==sizeof(*p)&&p->abi==1){
                p->context=context;
                p->read=[](void* context,uint64_t* g,uint64_t* r)->int{
                    if(!content_provider_valid)return 0;
                    *g=1;*r=static_cast<Fixture*>(context)->revision;return 1;
                };
            }
        },f);
 }
 const uint8_t* ptr=pixels.data();
 obs_enter_graphics();f->tex=gs_texture_create(W,H,GS_RGBA,1,&ptr,GS_DYNAMIC);
 if(std::getenv("SIGHT_TEST_CONTENT_PROVENANCE")){
    auto translated=pixels;
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x)
        std::copy_n(pixels.data()+4*(y*W+(x+W-5)%W),4,translated.data()+4*(y*W+x));
    const uint8_t* alt=translated.data();
    f->alternate=gs_texture_create(W,H,GS_RGBA,1,&alt,0);
 }
 obs_leave_graphics();
 return f;
}
void destroy(void* data){
 auto* f=(Fixture*)data;
 if(motion_fixture==f)motion_fixture=nullptr;
 obs_enter_graphics();if(f->tex)gs_texture_destroy(f->tex);if(f->alternate)gs_texture_destroy(f->alternate);obs_leave_graphics();
 delete f;
}
void video_tick(void* data,float){
 auto* f=static_cast<Fixture*>(data);if(!f->alternate)return;
 bool requested=content_alternate.load();if(requested==f->changed)return;
 obs_enter_graphics();f->changed=requested;++f->revision;obs_leave_graphics();
}
void video_render(void* data,gs_effect_t*){auto* f=(Fixture*)data;if(auto* tex=f->changed?f->alternate:f->tex)obs_source_draw(tex,0,0,W,H,false);}
obs_source_info fixture_info {
 .id="original_instrument_input",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_VIDEO,
 .get_name=name,.create=create,.destroy=destroy,.get_width=width,.get_height=height,
 .video_tick=video_tick,.video_render=video_render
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
 if(argc!=7)return 2;
 // These fixtures have incompatible capture contracts: the certified
 // source is tick-latched, while the motion test directly uploads pixels.
 // Reject ambiguous combinations before initializing OBS or models.
 if(std::getenv("SIGHT_TEST_CONTENT_PROVENANCE")&&std::getenv("SIGHT_TEST_REFLECTION_MOTION")){
  std::fputs("SIGHT_TEST_CONTENT_PROVENANCE and SIGHT_TEST_REFLECTION_MOTION are mutually exclusive; run separately.\n",stderr);
  return 2;
 }
 if(!obs_startup("en-US",nullptr,nullptr))return 3;
 obs_set_ui_task_handler(queue_ui);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;
 v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 4;
 obs_register_source(&fixture_info);
 obs_module_t *sight=nullptr,*hyper=nullptr;
 if(obs_open_module(&sight,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(sight)||
    obs_open_module(&hyper,argv[3],argv[4])!=MODULE_SUCCESS||!obs_init_module(hyper))return 5;
 auto* src=obs_source_create("original_instrument_input","camera",nullptr,nullptr);
 if(!src)return 6;
 obs_source_inc_showing(src);obs_set_output_source(0,src);
 auto baseline=capture(src);
 auto* settings=obs_data_create();
 obs_data_set_string(settings,"model_path",argv[5]);
 obs_data_set_int(settings,"view_mode",2);
 obs_data_set_int(settings,"inference_edge",252);
 obs_data_set_int(settings,"inference_cadence",4);
 if(std::getenv("SIGHT_TEST_CONTENT_PROVENANCE")){
    obs_data_set_bool(settings,"exact_static_depth",true);
    obs_data_set_int(settings,"temporal_blend",0);
 }
 auto* depth=obs_source_create("lll.sight.depth_filter","Depth analysis",settings,nullptr);
 obs_data_release(settings);
 if(!depth)return 7;
 obs_source_filter_add(src,depth);
 settings=obs_data_create();
 obs_data_set_int(settings,"preset",-1);
 obs_data_set_string(settings,"shader_file",argv[6]);
 obs_data_set_bool(settings,"sight_use_tracking",true);
 obs_data_set_double(settings,"param_effect_mix",1);
 obs_data_set_double(settings,"param_key_strength",1.0);
 obs_data_set_double(settings,"param_ambient",.35);
 obs_data_set_double(settings,"param_fill_strength",0);
 obs_data_set_int(settings,"param_light_mode",0);
 obs_data_set_double(settings,"param_light_x",1);
 const bool spatial=std::string(argv[6]).find("filter.spatial_studio.effect")!=std::string::npos;
 if(spatial){
    obs_data_set_double(settings,"param_depth_relight",0);
    obs_data_set_double(settings,"param_depth_parallax",0);
    obs_data_set_double(settings,"param_camera_x",1.4);
    obs_data_set_double(settings,"param_camera_yaw",25);
    obs_data_set_double(settings,"param_panel_height",2.4);
 }
 auto* relight=obs_source_create("hypershader_filter","Relight",settings,nullptr);
 obs_data_release(settings);
 if(!relight)return 8;
 obs_source_filter_add(src,relight);
 Frame current;
 auto wait=[&](auto predicate,int attempts=160){
    for(int i=0;i<attempts;i++){std::this_thread::sleep_for(40ms);current=capture(src);if(predicate())return true;}
    return false;
 };
 auto fresh=[&](){
    sight_depth_v1 snap{};snap.abi_version=SIGHT_DEPTH_ABI_V1;snap.struct_size=sizeof(snap);
    calldata_t args;calldata_init(&args);
    calldata_set_int(&args,"max_age_ms",1500);calldata_set_int(&args,"known_sequence",0);
    calldata_set_ptr(&args,"snapshot",&snap);
    bool available=false;
    proc_handler_call(obs_source_get_proc_handler(depth),"sight_depth_read_v1",&args);
    calldata_get_bool(&args,"available",&available);calldata_free(&args);
    return available&&snap.sequence&&snap.width&&snap.height;
 };
 if(std::string(argv[6]).find("filter.sight_temporal_reflections.effect")!=std::string::npos){
    auto update=[&](const char* key,double value){
        auto* cfg=obs_source_get_settings(relight);obs_data_set_double(cfg,key,value);
        obs_source_update(relight,cfg);obs_data_release(cfg);
    };
    auto graph_draws=[&](){
        calldata_t args{};bool ok=proc_handler_call(obs_source_get_proc_handler(relight),"hypershader_graph_bake_stats_v1",&args);
        int64_t n=ok?calldata_int(&args,"live_draws"):-1;calldata_free(&args);return n;
    };
    update("param_reflection_reach",160);
    update("param_reflection_strength",1);
    bool reflected=wait([&]{return fresh()&&graph_draws()>4&&delta(current,baseline)>10;});
    auto* props=obs_source_properties(relight);
    bool ui=props&&obs_properties_get(props,"param_temporal_strength")&&obs_properties_get(props,"param_clear_history")&&obs_properties_get(props,"param_reflection_strength")&&obs_properties_get(props,"param_reflection_quality");
    if(props)obs_properties_destroy(props);
    update("param_reflection_strength",0);
    bool off=wait([&]{return current==baseline;});
    update("param_reflection_strength",1);
    bool reenabled=wait([&]{return fresh()&&delta(current,baseline)>10;});
    obs_source_set_enabled(depth,false);
    bool lost=wait([&]{return current==baseline;});
    obs_source_set_enabled(depth,true);
    bool restored=wait([&]{return fresh()&&delta(current,baseline)>10;});
    update("param_effect_mix",0);
    bool dry=wait([&]{return current==baseline;});
    bool provenance_ok=true;
    if(std::getenv("SIGHT_TEST_GRAPH_PROVENANCE")){
        auto query=[&](calldata_t& args){
            return proc_handler_call(obs_source_get_proc_handler(relight),"hypershader_graph_provenance_v1",&args)&&calldata_bool(&args,"available");
        };
        auto prefer=[&](bool shared){
            auto* cfg=obs_source_get_settings(relight);obs_data_set_bool(cfg,"sight_prefer_gpu_maps",shared);
            obs_source_update(relight,cfg);obs_data_release(cfg);
        };
        update("param_effect_mix",1);
        prefer(true);
        sight_gpu_map_provider_v2 provider{};
        provider.abi_version=SIGHT_GPU_MAP_ABI_V2;provider.struct_size=sizeof(provider);
        calldata_t discover{};calldata_set_ptr(&discover,"provider",&provider);
        bool found=proc_handler_call(obs_source_get_proc_handler(depth),SIGHT_DEPTH_GPU_PROC_V2,&discover)&&provider.acquire&&provider.release;
        calldata_free(&discover);
        bool gpu=false,timed=false,retained=false,cpu=false,missing=false;
        for(int attempt=0;found&&attempt<80&&!(gpu&&timed&&retained);++attempt){
            std::this_thread::sleep_for(30ms);current=capture(src);
            obs_enter_graphics();
            sight_gpu_map_view_v2 view{};view.abi_version=SIGHT_GPU_MAP_ABI_V2;view.struct_size=sizeof(view);
            if(provider.acquire(provider.context,1500,&view)==1){
                calldata_t meta{};calldata_set_int(&meta,"sequence",view.sequence);
                bool known=proc_handler_call(obs_source_get_proc_handler(depth),"sight_depth_gpu_timing_v1",&meta)&&calldata_bool(&meta,"available");
                auto tick=calldata_int(&meta,"video_frame");calldata_free(&meta);
                current=capture(src);
                calldata_t first{};bool got=query(first);
                auto seq=calldata_int(&first,"depth_sequence"),frame=calldata_int(&first,"render_video_frame");
                gpu |= got&&calldata_bool(&first,"depth_borrowed")&&uint64_t(seq)==view.sequence&&frame>0;
                timed |= got&&known&&tick>0&&calldata_int(&first,"depth_video_frame")==tick;
                calldata_free(&first);
                current=capture(src);
                calldata_t second{};bool got2=query(second);
                retained |= got&&got2&&seq>0&&calldata_int(&second,"previous_depth_sequence")==seq&&
                    calldata_int(&second,"previous_render_video_frame")==frame;
                calldata_free(&second);
                calldata_t wrong{};calldata_set_int(&wrong,"sequence",view.sequence+1);
                timed &= proc_handler_call(obs_source_get_proc_handler(depth),"sight_depth_gpu_timing_v1",&wrong)&&!calldata_bool(&wrong,"available");
                calldata_free(&wrong);
                provider.release(provider.context,view.token);
                calldata_t released{};calldata_set_int(&released,"sequence",view.sequence);
                timed &= proc_handler_call(obs_source_get_proc_handler(depth),"sight_depth_gpu_timing_v1",&released)&&!calldata_bool(&released,"available");
                calldata_free(&released);
            }
            obs_leave_graphics();
        }
        prefer(false);
        cpu=wait([&]{obs_enter_graphics();calldata_t args{};bool ok=query(args)&&!calldata_bool(&args,"depth_borrowed")&&calldata_int(&args,"depth_sequence")>0&&calldata_int(&args,"depth_video_frame")>0;calldata_free(&args);obs_leave_graphics();return ok;});
        obs_source_set_enabled(depth,false);
        missing=wait([&]{obs_enter_graphics();calldata_t args{};bool ok=query(args)&&calldata_int(&args,"depth_sequence")==0&&calldata_int(&args,"depth_video_frame")==0;calldata_free(&args);obs_leave_graphics();return ok;});
        obs_source_set_enabled(depth,true);prefer(true);
        provenance_ok=gpu&&timed&&retained&&cpu&&missing;
        printf("SIGHT_GRAPH_PROVENANCE gpu=%d timed=%d retained=%d cpu=%d missing=%d PASS=%d\n",gpu,timed,retained,cpu,missing,provenance_ok);
    }
    bool content_ok=true;
    if(std::getenv("SIGHT_TEST_CONTENT_PROVENANCE")){
        auto query=[&](auto predicate){
            obs_enter_graphics();calldata_t a{};
            bool ok=proc_handler_call(obs_source_get_proc_handler(relight),"hypershader_graph_content_v1",&a)&&
                calldata_bool(&a,"available")&&predicate(a);
            calldata_free(&a);obs_leave_graphics();return ok;
        };
        auto prefer=[&](bool shared){
            auto* cfg=obs_source_get_settings(relight);obs_data_set_bool(cfg,"sight_prefer_gpu_maps",shared);
            obs_source_update(relight,cfg);obs_data_release(cfg);
        };
        update("param_effect_mix",1);prefer(true);
        bool gpu=wait([&]{return query([](auto& a){return calldata_int(&a,"input_revision")==1&&
            calldata_int(&a,"depth_revision")==1&&calldata_bool(&a,"depth_borrowed")&&calldata_bool(&a,"depth_matches_input");});},60);
        prefer(false);
        bool cpu=wait([&]{return query([](auto& a){return calldata_int(&a,"input_revision")==1&&
            calldata_int(&a,"depth_revision")==1&&!calldata_bool(&a,"depth_borrowed")&&calldata_bool(&a,"depth_matches_input");});},60);
        auto* opts=obs_data_create();obs_data_set_int(opts,"flow_view",0);obs_data_set_int(opts,"flow_interval",100);
        auto* flow=obs_source_create_private("lll.sight.spatial_motion_filter","Certified motion",opts);
        obs_data_release(opts);
        bool chain=false,changed=false,preview=false,withdrawn=false,recovered=false;
        if(flow){
            obs_source_filter_add(src,flow);obs_source_filter_set_order(src,relight,OBS_ORDER_MOVE_BOTTOM);
            chain=wait([&]{return query([](auto& a){return calldata_int(&a,"input_revision")==1&&
                calldata_int(&a,"previous_input_revision")==1&&calldata_int(&a,"depth_revision")==1&&
                calldata_int(&a,"flow_revision")==1&&calldata_int(&a,"flow_previous_revision")==1&&
                calldata_bool(&a,"depth_matches_input")&&calldata_bool(&a,"motion_matches_inputs");});},100);
            bool saw_conflict=false,conflict_consistent=true;
            content_alternate=true;
            changed=wait([&]{return query([&](auto& a){
                const auto input=calldata_int(&a,"input_revision"),depth=calldata_int(&a,"depth_revision"),
                    motion=calldata_int(&a,"flow_revision");
                bool contradiction=input>0&&((depth>0&&depth!=input)||(motion>0&&motion!=input));
                if(contradiction){
                    saw_conflict=true;
                    conflict_consistent &= calldata_bool(&a,"content_conflict")&&!calldata_bool(&a,"motion_matches_inputs");
                }
                return input==2&&
                calldata_int(&a,"previous_input_revision")==2&&calldata_int(&a,"depth_revision")==2&&
                calldata_int(&a,"flow_revision")==2&&calldata_int(&a,"flow_previous_revision")==2&&
                calldata_bool(&a,"depth_matches_input")&&calldata_bool(&a,"motion_matches_inputs")&&!calldata_bool(&a,"content_conflict");});},100);
            changed &= saw_conflict&&conflict_consistent;
            printf("SIGHT_GRAPH_CONTENT_CONFLICT observed=%d consistent=%d\n",saw_conflict,conflict_consistent);
            auto* mode=obs_source_get_settings(flow);obs_data_set_int(mode,"flow_view",1);obs_source_update(flow,mode);
            preview=wait([&]{return query([](auto& a){return calldata_int(&a,"input_revision")==0&&
                !calldata_bool(&a,"depth_matches_input")&&!calldata_bool(&a,"motion_matches_inputs")&&!calldata_bool(&a,"content_conflict");});},60);
            obs_data_set_int(mode,"flow_view",0);obs_source_update(flow,mode);obs_data_release(mode);
            preview &= wait([&]{return query([](auto& a){return calldata_int(&a,"input_revision")==2&&
                calldata_bool(&a,"depth_matches_input")&&calldata_bool(&a,"motion_matches_inputs");});},100);
            content_provider_valid=false;
            withdrawn=wait([&]{return query([](auto& a){return calldata_int(&a,"input_revision")==0&&
                !calldata_bool(&a,"depth_matches_input")&&!calldata_bool(&a,"motion_matches_inputs")&&!calldata_bool(&a,"content_conflict");});},60);
            content_provider_valid=true;
            recovered=wait([&]{return query([](auto& a){return calldata_bool(&a,"depth_matches_input")&&
                calldata_bool(&a,"motion_matches_inputs");});},100);
            obs_source_filter_remove(src,flow);obs_source_release(flow);
        }
        content_ok=gpu&&cpu&&chain&&changed&&preview&&withdrawn&&recovered;
        printf("SIGHT_GRAPH_CONTENT gpu=%d cpu=%d chain=%d changed=%d preview=%d withdrawn=%d recovered=%d PASS=%d\n",gpu,cpu,chain,changed,preview,withdrawn,recovered,content_ok);
    }
    bool motion_ok=true;
    if(std::getenv("SIGHT_TEST_REFLECTION_MOTION")){
        auto* opts=obs_data_create();
        obs_data_set_int(opts,"flow_view",0);
        obs_data_set_int(opts,"flow_interval",100);
        obs_data_set_int(opts,"flow_edge",320);
        auto* flow=obs_source_create("lll.sight.spatial_motion_filter","Real motion analysis",opts,nullptr);
        obs_data_release(opts);
        motion_ok=false;
        if(flow&&motion_fixture){
            obs_source_filter_add(src,flow);
            obs_source_filter_set_order(src,relight,OBS_ORDER_MOVE_BOTTOM);
            update("param_effect_mix",1);
            update("param_temporal_strength",.9);
            auto* cfg=obs_source_get_settings(relight);
            obs_data_set_int(cfg,"param_debug_view",2);
            obs_source_update(relight,cfg);obs_data_release(cfg);
            auto base=pattern(0);
            // Deterministic texture for DIS on both the receiver and donor.
            for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
                int noise=int(((x*73856093u)^(y*19349663u))%31)-15;
                for(unsigned c=0;c<3;++c){
                    auto j=4*(y*W+x)+c;
                    base[j]=uint8_t(std::clamp(int(base[j])+noise,0,255));
                }
            }
            uint64_t last=0;unsigned moving=0,contributing=0,peak=0;
            const bool timing=std::getenv("SIGHT_TEST_CAPTURE_TIMING")!=nullptr;
            uint64_t last_depth=0,last_flow=0,depth_frame=0,flow_frame=0;
            long long depth_ms=0,flow_ms=0,previous_ms=0,previous_frame=0;
            unsigned timing_pairs=0,exact_ticks=0,depth_updates=0,flow_updates=0;
            unsigned graph_pairs=0,graph_same_tick=0,graph_flow_verified=0,graph_render_pairs=0;
            bool graph_valid=true;

            bool timing_valid=true;
            std::vector<long long> skew,depth_lag,flow_lag;
            auto sample_timing=[&](){
                sight_depth_v1 ds{};ds.abi_version=SIGHT_DEPTH_ABI_V1;ds.struct_size=sizeof(ds);
                calldata_t da{};calldata_set_ptr(&da,"snapshot",&ds);
                calldata_set_int(&da,"max_age_ms",1500);calldata_set_int(&da,"known_sequence",last_depth);
                bool dp=proc_handler_call(obs_source_get_proc_handler(depth),"sight_depth_timed_v1",&da)&&calldata_bool(&da,"available");
                if(dp){
                    auto ms=calldata_int(&da,"capture_ms"),tick=calldata_int(&da,"video_frame");
                    timing_valid &= ms>0&&tick>0&&(!last_depth||ds.sequence>=last_depth);
                    if(ds.sequence==last_depth)timing_valid &= ms==depth_ms&&uint64_t(tick)==depth_frame;
                    else {timing_valid &= ms>=depth_ms&&uint64_t(tick)>=depth_frame;depth_updates++;}
                    last_depth=ds.sequence;depth_ms=ms;depth_frame=tick;
                }
                calldata_free(&da);
                sight_flow_v1 fs{};fs.abi_version=SIGHT_FLOW_ABI_V1;fs.struct_size=sizeof(fs);
                calldata_t fa{};calldata_set_ptr(&fa,"snapshot",&fs);calldata_set_int(&fa,"max_age_ms",500);
                bool fp=proc_handler_call(obs_source_get_proc_handler(flow),"sight_flow_timed_v1",&fa)&&calldata_bool(&fa,"available");
                if(fp){
                    auto ms=calldata_int(&fa,"capture_ms"),tick=calldata_int(&fa,"video_frame");
                    auto prev=calldata_int(&fa,"previous_capture_ms"),pt=calldata_int(&fa,"previous_video_frame");
                    timing_valid &= ms>=prev&&prev>0&&tick>=pt&&pt>0&&
                        std::abs(double(ms-prev)-fs.interval_seconds*1000.0)<2.0&&(!last_flow||fs.sequence>=last_flow);
                    if(fs.sequence==last_flow)timing_valid &= ms==flow_ms&&uint64_t(tick)==flow_frame&&prev==previous_ms&&pt==previous_frame;
                    else {timing_valid &= ms>=flow_ms&&uint64_t(tick)>=flow_frame;flow_updates++;}
                    last_flow=fs.sequence;flow_ms=ms;flow_frame=tick;previous_ms=prev;previous_frame=pt;
                }
                calldata_free(&fa);
                if(dp&&fp){
                    auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
                    timing_valid &= now>=depth_ms&&now>=flow_ms;
                    timing_pairs++;exact_ticks+=depth_frame==flow_frame;
                    skew.push_back(std::llabs(depth_ms-flow_ms));depth_lag.push_back(now-depth_ms);flow_lag.push_back(now-flow_ms);
                }
            };

            for(unsigned k=0;k<32;++k){
                Frame f=base;unsigned shift=(k%12)*2;
                for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
                    auto j=4*(y*W+x),i=4*(y*W+(x+W-shift)%W);
                    for(unsigned c=0;c<3;++c)f[j+c]=uint8_t(std::clamp(int(base[i+c])+int(k%2)*8,0,255));
                }
                obs_enter_graphics();gs_texture_set_image(motion_fixture->tex,f.data(),W*4,false);obs_leave_graphics();
                for(int j=0;j<12;++j){
                    std::this_thread::sleep_for(15ms);current=capture(src);
                    sight_flow_v1 snap{};snap.abi_version=SIGHT_FLOW_ABI_V1;snap.struct_size=sizeof(snap);
                    calldata_t args{};calldata_set_ptr(&args,"snapshot",&snap);calldata_set_int(&args,"max_age_ms",500);
                    bool ok=proc_handler_call(obs_source_get_proc_handler(flow),"sight_flow_read_v1",&args)&&calldata_bool(&args,"available");
                    calldata_free(&args);
                    if(ok&&snap.sequence!=last){
                        last=snap.sequence;unsigned n=0;
                        for(auto c:snap.cells)if(c.confidence>.65f&&std::abs(c.dx*W)>1)n++;
                        if(n>20)moving++;
                    }
                    if(timing)sample_timing();
                    if(std::getenv("SIGHT_TEST_GRAPH_PROVENANCE")){
                        obs_enter_graphics();
                        calldata_t graph{};
                        bool got=proc_handler_call(obs_source_get_proc_handler(relight),"hypershader_graph_provenance_v1",&graph)&&calldata_bool(&graph,"available");
                        if(got){
                            auto dt=calldata_int(&graph,"depth_video_frame"),ft=calldata_int(&graph,"flow_video_frame"),
                                pt=calldata_int(&graph,"flow_previous_video_frame"),rt=calldata_int(&graph,"render_video_frame");
                            auto previous=calldata_int(&graph,"previous_render_video_frame");
                            graph_valid &= rt>0&&previous<=rt;
                            if(dt>0&&ft>0){
                                graph_pairs++;graph_same_tick+=dt==ft;
                                graph_valid &= pt>0&&pt<=ft&&dt<=rt&&ft<=rt;
                                graph_render_pairs+=pt==previous&&ft==rt;
                            }
                            sight_flow_v1 exact{};exact.abi_version=SIGHT_FLOW_ABI_V1;exact.struct_size=sizeof(exact);
                            calldata_t fargs{};calldata_set_ptr(&fargs,"snapshot",&exact);calldata_set_int(&fargs,"max_age_ms",500);
                            bool got_flow=proc_handler_call(obs_source_get_proc_handler(flow),"sight_flow_timed_v1",&fargs)&&calldata_bool(&fargs,"available");
                            if(got_flow&&exact.sequence&&exact.sequence==uint64_t(calldata_int(&graph,"flow_sequence"))){
                                graph_flow_verified++;
                                graph_valid &= ft==calldata_int(&fargs,"video_frame")&&pt==calldata_int(&fargs,"previous_video_frame");
                            }
                            calldata_free(&fargs);
                        }
                        calldata_free(&graph);obs_leave_graphics();
                    }

                    unsigned lit_pixels=0;
                    for(size_t i=0;i+3<current.size();i+=4)
                        if(current[i]>1&&current[i]==current[i+1]&&current[i]==current[i+2])lit_pixels++;
                    if(lit_pixels){contributing++;peak=std::max(peak,lit_pixels);}
                }
            }
            obs_source_set_enabled(flow,false);
            bool no_history=wait([&]{return current.size()==baseline.size()&&std::all_of(current.begin(),current.end(),[&,i=size_t{0}](uint8_t v) mutable {return (i++%4==3)||v==0;});},50);
            motion_ok=moving>0&&contributing>0&&no_history;
            if(std::getenv("SIGHT_TEST_GRAPH_PROVENANCE")){
                bool qualified=graph_valid&&graph_pairs>0&&graph_flow_verified>0;
                printf("SIGHT_GRAPH_TIMING pairs=%u same_tick=%u matching_flow=%u exact_render_ticks=%u PASS=%d\n",graph_pairs,graph_same_tick,graph_flow_verified,graph_render_pairs,qualified);
                motion_ok &= qualified;
            }
            if(timing){
                auto median=[](auto values){if(values.empty())return -1LL;std::sort(values.begin(),values.end());return values[values.size()/2];};
                bool qualified=timing_valid&&timing_pairs>0&&depth_updates>1&&flow_updates>1;
                sight_flow_v1 disabled{};disabled.abi_version=SIGHT_FLOW_ABI_V1;disabled.struct_size=sizeof(disabled);
                calldata_t args{};calldata_set_ptr(&args,"snapshot",&disabled);calldata_set_int(&args,"max_age_ms",500);
                qualified &= proc_handler_call(obs_source_get_proc_handler(flow),"sight_flow_timed_v1",&args)&&!calldata_bool(&args,"available");
                calldata_free(&args);
                printf("SIGHT_CAPTURE_TIMING pairs=%u same_tick=%u depth_updates=%u flow_updates=%u median_skew_ms=%lld depth_age_ms=%lld flow_age_ms=%lld PASS=%d\n",timing_pairs,exact_ticks,depth_updates,flow_updates,median(skew),median(depth_lag),median(flow_lag),qualified);
                motion_ok &= qualified;
            }

            printf("SIGHT_REFLECTION_REAL_MOTION moving=%u contributing_frames=%u peak_pixels=%u disabled=%d PASS=%d\n",moving,contributing,peak,no_history,motion_ok);
            obs_source_filter_remove(src,flow);
        }
        if(flow)obs_source_release(flow);
    }
    bool pass=reflected&&ui&&off&&reenabled&&lost&&restored&&dry&&motion_ok&&provenance_ok&&content_ok;
    printf("SIGHT_TEMPORAL_REFLECTION_REAL reflected=%d ui=%d off=%d reenabled=%d lost=%d restored=%d dry=%d graph_draws=%lld PASS=%d\n",
        reflected,ui,off,reenabled,lost,restored,dry,(long long)graph_draws(),pass);
    obs_set_output_source(0,nullptr);obs_source_dec_showing(src);drain_ui();
    obs_source_filter_remove(src,relight);obs_source_release(relight);drain_ui();
    obs_source_filter_remove(src,depth);obs_source_release(depth);obs_source_release(src);
    drain_ui();obs_wait_for_destroy_queue();drain_ui();obs_shutdown();
    return pass?0:1;
 }
 if(spatial){
    auto change=[&](const char*key,double value){
        auto* cfg=obs_source_get_settings(relight);
        obs_data_set_double(cfg,key,value);obs_source_update(relight,cfg);obs_data_release(cfg);
    };
    auto borrowed=[&](){
        calldata_t args{};bool ok=proc_handler_call(obs_source_get_proc_handler(relight),"hypershader_depth_gpu_stats_v1",&args);
        int64_t n=ok?calldata_int(&args,"borrowed_draws"):-1;calldata_free(&args);return n;
    };
    bool ready=wait([&](){return fresh()&&borrowed()>5&&delta(current,baseline)>1000;},250);
    auto neutral=current;
    change("param_depth_relight",1);
    bool lit=ready&&wait([&](){return fresh()&&delta(current,neutral)>500;});
    change("param_depth_relight",0);
    bool reset=wait([&](){return delta(current,neutral)<2;});
    change("param_depth_parallax",1);
    bool warped=reset&&wait([&](){return fresh()&&delta(current,neutral)>50;});
    obs_source_set_enabled(depth,false);
    bool lost=wait([&](){return current==neutral;});
    obs_source_set_enabled(depth,true);
    bool recovered=wait([&](){return fresh()&&delta(current,neutral)>50;},250);
    change("param_effect_mix",0);
    bool dry=wait([&](){return current==baseline;});
    bool pass=ready&&lit&&reset&&warped&&lost&&recovered&&dry;
    printf("SPATIAL_REAL_SIGHT ready=%d lighting=%d reset=%d parallax=%d lost=%d recovered=%d dry=%d borrowed=%lld PASS=%d\n",
      ready,lit,reset,warped,lost,recovered,dry,(long long)borrowed(),pass);
    fflush(stdout);
    obs_set_output_source(0,nullptr);obs_source_dec_showing(src);drain_ui();
    obs_source_filter_remove(src,relight);obs_source_release(relight);drain_ui();
    obs_source_filter_remove(src,depth);obs_source_release(depth);obs_source_release(src);
    drain_ui();obs_wait_for_destroy_queue();drain_ui();obs_shutdown();
    return pass?0:1;
 }
 bool lit=wait([&](){return fresh()&&delta(current,baseline)>1000;},250);
 const bool expect_lease=std::getenv("SIGHT_TEST_DEPTH_LEASE")!=nullptr;
 auto stat=[](obs_source_t* source,const char* proc,const char* key){
    calldata_t args{};bool ok=proc_handler_call(obs_source_get_proc_handler(source),proc,&args);
    int64_t n=ok?calldata_int(&args,key):-1;calldata_free(&args);return n;
 };
 auto consumer_stat=[&](const char* key){return stat(relight,"hypershader_depth_gpu_stats_v1",key);};
 auto producer_stat=[&](const char* key){return stat(depth,"sight_depth_gpu_stats_v1",key);};
 bool lease_ok=true;
 if(expect_lease){
    bool acquired=wait([&](){return consumer_stat("borrowed_draws")>0&&producer_stat("uploads")>0;},50);
    auto draws=consumer_stat("borrowed_draws");
    auto uploaded=producer_stat("uploads");
    auto private_uploads=consumer_stat("private_uploads");
    bool continued=wait([&](){return consumer_stat("borrowed_draws")>draws+5;},80);
    obs_enter_graphics();
    const auto active=producer_stat("active");
    lease_ok=acquired&&continued&&private_uploads==0&&consumer_stat("private_uploads")==0&&producer_stat("leases")>=consumer_stat("borrowed_draws")&&active==0;
    obs_leave_graphics();
    printf("SIGHT_DEPTH_LEASE acquired=%d continued=%d private_uploads=%lld producer_uploads=%lld leases=%lld active=%lld pass=%d\n",
        acquired,continued,(long long)private_uploads,(long long)uploaded,(long long)producer_stat("leases"),(long long)active,lease_ok);
 }

 if(std::getenv("SIGHT_TEST_DEPTH_LEGACY")){
    bool legacy=wait([&](){return consumer_stat("private_uploads")>0;},100)&&consumer_stat("borrowed_draws")==0;
    printf("SIGHT_DEPTH_LEGACY private_uploads=%lld borrowed=%lld pass=%d\n",
        (long long)consumer_stat("private_uploads"),(long long)consumer_stat("borrowed_draws"),legacy);
    lease_ok &= legacy;
 }
 if(expect_lease){
    // Inspect the actual R8 texture against the caller-owned CPU snapshot
    // of the same inference sequence. Sampling and release stay in graphics.
    if(std::getenv("SIGHT_TEST_SHARED_READERS"))
        lease_ok &= verify_shared_leases(depth,SIGHT_DEPTH_GPU_PROC_V2,1500,producer_stat,
            [&]{capture(src);},[&]{return consumer_stat("borrowed_draws");});
    if(std::getenv("SIGHT_TEST_EFFECT_CHAIN")){
        auto* cfg=obs_source_get_settings(relight);
        obs_data_set_bool(cfg,"sight_preserve_coordinates",true);
        obs_source_update(relight,cfg);
        auto* second=obs_source_create_private("hypershader_filter","Second Relight",cfg);
        obs_data_release(cfg);
        bool both=false,blocked=false,resumed_chain=false,clean=false;
        if(second){
            obs_source_filter_add(src,second);
            auto cs2=[&](const char*k){return stat(second,"hypershader_depth_gpu_stats_v1",k);};
            auto start1=consumer_stat("borrowed_draws"),start2=cs2("borrowed_draws");
            both=wait([&]{return consumer_stat("borrowed_draws")>start1+5&&cs2("borrowed_draws")>start2+5&&delta(current,baseline)>1000;},100)
                &&consumer_stat("private_uploads")==0&&cs2("private_uploads")==0;
            cfg=obs_source_get_settings(relight);
            obs_data_set_bool(cfg,"sight_preserve_coordinates",false);
            obs_source_update(relight,cfg);
            std::this_thread::sleep_for(100ms);capture(src);
            auto stopped=cs2("borrowed_draws");start1=consumer_stat("borrowed_draws");
            blocked=wait([&]{return consumer_stat("borrowed_draws")>start1+8;},100)&&cs2("borrowed_draws")==stopped;
            obs_data_set_bool(cfg,"sight_preserve_coordinates",true);
            obs_source_update(relight,cfg);obs_data_release(cfg);
            resumed_chain=wait([&]{return cs2("borrowed_draws")>stopped+5;},100);
            obs_enter_graphics();clean=producer_stat("active")==0;obs_leave_graphics();
            obs_source_filter_remove(src,second);obs_source_release(second);
        }
        printf("DEPTH_EFFECT_CHAIN both=%d revoked=%d restored=%d released=%d\n",both,blocked,resumed_chain,clean);
        lease_ok &= both&&blocked&&resumed_chain&&clean;
    }
    sight_depth_gpu_provider_v1 p{};
    p.abi_version=SIGHT_DEPTH_GPU_ABI_V1;p.struct_size=sizeof(p);
    calldata_t discover{};calldata_set_ptr(&discover,"provider",&p);
    bool discovered=proc_handler_call(obs_source_get_proc_handler(depth),SIGHT_DEPTH_GPU_PROC_V1,&discover)&&p.acquire&&p.release;
    calldata_free(&discover);
    bool parity=false,reused=false,nested=false,invalid_age=false,bad_abi=false;
    for(int j=0;discovered&&j<100&&!(parity&&reused&&nested&&invalid_age&&bad_abi);++j){
        obs_enter_graphics();
        sight_depth_gpu_view_v1 view{};view.abi_version=SIGHT_DEPTH_GPU_ABI_V1;view.struct_size=sizeof(view);
        auto invalid=view;invalid.abi_version=0;
        bad_abi |= !p.acquire(p.context,1500,&invalid);
        invalid_age |= !p.acquire(p.context,0,&view);
        if(p.acquire(p.context,1500,&view)){
            auto other=view;
            nested |= !p.acquire(p.context,1500,&other);
            sight_depth_v1 cpu{};cpu.abi_version=SIGHT_DEPTH_ABI_V1;cpu.struct_size=sizeof(cpu);
            calldata_t args{};calldata_set_ptr(&args,"snapshot",&cpu);
            calldata_set_int(&args,"max_age_ms",1500);calldata_set_int(&args,"known_sequence",0);
            bool ok=proc_handler_call(obs_source_get_proc_handler(depth),"sight_depth_read_v1",&args)&&calldata_bool(&args,"available");
            calldata_free(&args);
            if(ok&&cpu.sequence==view.sequence&&cpu.width==view.width&&cpu.height==view.height){
                auto *stage=gs_stagesurface_create(view.width,view.height,GS_R8);
                if(stage){
                    gs_stage_texture(stage,static_cast<gs_texture_t*>(view.texture));
                    uint8_t *data=nullptr;uint32_t pitch=0;
                    if(gs_stagesurface_map(stage,&data,&pitch)){
                        bool equal=data&&pitch>=view.width;
                        for(unsigned y=0;equal&&y<view.height;++y)
                            equal &= !memcmp(data+y*pitch,cpu.pixels+y*view.width,view.width);
                        parity |= equal;gs_stagesurface_unmap(stage);
                    }
                    gs_stagesurface_destroy(stage);
                }
            }
            auto seq=view.sequence;auto tex=view.texture;auto uploads=producer_stat("uploads");
            p.release(p.context);
            if(p.acquire(p.context,1500,&view)){
                if(view.sequence==seq)reused |= view.texture==tex&&producer_stat("uploads")==uploads;
                p.release(p.context);
            }
        }
        obs_leave_graphics();
        if(!(parity&&reused&&nested&&invalid_age&&bad_abi)){std::this_thread::sleep_for(20ms);current=capture(src);}
    }
    printf("SIGHT_DEPTH_TEXTURE_PARITY discovered=%d pixels=%d same_sequence=%d nested_refused=%d invalid_age=%d abi=%d\n",
        discovered,parity,reused,nested,invalid_age,bad_abi);
    lease_ok &= discovered&&parity&&reused&&nested&&invalid_age&&bad_abi;
    // Demand disappears while producer keeps running. Its shared resource
    // must be reclaimed, not repeatedly uploaded without a consumer.
    obs_source_set_enabled(relight,false);
    obs_enter_graphics();const auto before_idle=producer_stat("uploads");obs_leave_graphics();
    bool reclaimed=wait([&](){return producer_stat("bytes")==0&&fresh();},100);
    // A draw-time request for an unprepared resource must not allocate or
    // upload. The producer's next tick may service this one demand.
    const auto idle_uploads=producer_stat("uploads")-before_idle;
    bool no_upload=idle_uploads<=1;
    const auto before_request=producer_stat("uploads");
    obs_enter_graphics();
    sight_depth_gpu_view_v1 cold{};cold.abi_version=SIGHT_DEPTH_GPU_ABI_V1;cold.struct_size=sizeof(cold);
    bool cold_result=discovered&&p.acquire(p.context,1500,&cold)==1;
    if(cold_result)p.release(p.context);
    bool render_no_upload=discovered&&!cold_result&&producer_stat("uploads")==before_request;
    obs_leave_graphics();
    printf("SIGHT_DEPTH_RENDER_COLD no_upload=%d result=%d pending_idle_uploads=%lld\n",
        render_no_upload,cold_result,(long long)idle_uploads);
    lease_ok &= render_no_upload;
    obs_source_set_enabled(relight,true);
    auto prior_draws=consumer_stat("borrowed_draws");
    bool resumed=wait([&](){return consumer_stat("borrowed_draws")>prior_draws&&producer_stat("bytes")>0&&delta(current,baseline)>1000;},100);
    printf("SIGHT_DEPTH_DEMAND reclaimed=%d idle_uploads_zero=%d resumed=%d\n",reclaimed,no_upload,resumed);
    lease_ok &= reclaimed&&no_upload&&resumed;
    // Unknown intermediate filter cannot inherit coordinate certification.
    auto* off=obs_data_create();obs_data_set_string(off,"mode_id","off");
    auto* barrier=obs_source_create_private("lll.sight.preprocessors_filter","Unknown transform",off);
    obs_data_release(off);
    bool barrier_lost=false,barrier_restored=false;
    if(barrier){
        obs_source_filter_add(src,barrier);
        obs_source_filter_set_order(src,barrier,OBS_ORDER_MOVE_UP);
        const bool placed=obs_filter_get_target(relight)==barrier;
        std::this_thread::sleep_for(100ms);
        const auto before=consumer_stat("borrowed_draws");
        barrier_lost=placed&&wait([&](){return current.size()==baseline.size()&&delta(current,baseline)<2;},100)
            &&consumer_stat("borrowed_draws")==before;
        obs_source_filter_remove(src,barrier);obs_source_release(barrier);
        barrier_restored=wait([&](){return consumer_stat("borrowed_draws")>before&&delta(current,baseline)>1000;},100);
    }
    printf("SIGHT_DEPTH_TOPOLOGY lost=%d restored=%d\n",barrier_lost,barrier_restored);
    lease_ok &= barrier_lost&&barrier_restored;
    // Move the same producer to a same-size source. Before any new capture,
    // it must refuse a lease belonging to the previous source.
    auto* other_source=obs_source_create("original_instrument_input","Second camera",nullptr,nullptr);
    bool reparent_invalid=false,reparent_restored=false;
    if(other_source){
        obs_source_filter_remove(src,depth);obs_source_filter_add(other_source,depth);
        obs_enter_graphics();
        sight_depth_gpu_view_v1 check{};check.abi_version=SIGHT_DEPTH_GPU_ABI_V1;check.struct_size=sizeof(check);
        bool accepted=discovered&&p.acquire(p.context,1500,&check)==1;
        if(accepted)p.release(p.context);
        reparent_invalid=discovered&&!accepted;
        obs_leave_graphics();
        capture(other_source);
        obs_source_filter_remove(other_source,depth);obs_source_filter_add(src,depth);
        obs_source_filter_set_order(src,depth,OBS_ORDER_MOVE_UP);
        const auto before=consumer_stat("borrowed_draws");
        reparent_restored=wait([&](){return consumer_stat("borrowed_draws")>before&&delta(current,baseline)>1000;},150);
        obs_source_release(other_source);
    }
    printf("SIGHT_DEPTH_REPARENT invalid=%d restored=%d\n",reparent_invalid,reparent_restored);
    lease_ok &= reparent_invalid&&reparent_restored;
 }
 auto right=current;
 auto update=[&](const char* key,double value){
    auto* cfg=obs_data_create();obs_data_set_double(cfg,key,value);obs_source_update(relight,cfg);obs_data_release(cfg);
 };
 update("param_light_x",0.0);
 bool moved=lit&&wait([&](){return fresh()&&delta(right,current)>500;});
 auto* props=obs_source_properties(relight);
 auto visible=[&](obs_properties_t* p,const char* key,bool expected){
    auto* prop=p?obs_properties_get(p,key):nullptr;
    return prop&&obs_property_visible(prop)==expected;
 };
 bool ui=props&&obs_properties_get(props,"param_light_mode")&&obs_properties_get(props,"param_key_color")&&
    obs_properties_get(props,"param_debug_view")&&visible(props,"param_shadow_radius",false)&&visible(props,"param_ao_radius",true)&&obs_properties_get(props,"param_bounce_strength")&&visible(props,"param_ao_bias",true);
 if(props)obs_properties_destroy(props);
 auto unoccluded=current;
 update("param_shadow_radius",96);
 update("param_shadow_strength",1);
 bool shadow=wait([&](){return fresh()&&delta(current,unoccluded)>30;});
 update("param_shadow_strength",0);
 bool shadow_off=wait([&](){return fresh()&&delta(current,unoccluded)<20;});
 update("param_ao_radius",60);
 update("param_ao_strength",1);
 bool ao=wait([&](){return fresh()&&delta(current,unoccluded)>30;});
 update("param_ao_strength",0);
 bool ao_off=wait([&](){return fresh()&&delta(current,unoccluded)<20;});
 update("param_bounce_strength",1);
 bool bounce=wait([&](){return fresh()&&delta(current,unoccluded)>10;});
 update("param_bounce_strength",0);
 bool bounce_off=wait([&](){return fresh()&&delta(current,unoccluded)<20;});
 props=obs_source_properties(relight);
 bool reflection_ui=props&&obs_properties_get(props,"param_reflection_strength")&&
     visible(props,"param_reflection_quality",false)&&visible(props,"param_reflection_reach",false)&&visible(props,"param_reflection_roughness",false)&&visible(props,"param_reflection_thickness",false);
 if(props)obs_properties_destroy(props);
 // Select a relief and sample radius that can resolve the fixture's
 // shallow inferred slopes. Capture the matched disabled baseline first.
 update("param_relief",1.25);
 update("param_normal_radius",6);
 update("param_edge_tolerance",.20);
 for(int j=0;j<8;++j){std::this_thread::sleep_for(35ms);current=capture(src);}
 auto reflection_baseline=current;
 update("param_reflection_reach",160);
 update("param_reflection_strength",1);
 props=obs_source_properties(relight);
 reflection_ui=reflection_ui&&visible(props,"param_reflection_quality",true)&&visible(props,"param_reflection_reach",true)&&
     visible(props,"param_reflection_roughness",true)&&visible(props,"param_reflection_thickness",true);
 if(props)obs_properties_destroy(props);
 bool reflection=wait([&](){return fresh()&&delta(current,reflection_baseline)>10;});
 update("param_reflection_strength",0);
 bool reflection_off=wait([&](){return fresh()&&delta(current,reflection_baseline)<20;});
 update("param_relief",.55);
 update("param_normal_radius",12);
 update("param_edge_tolerance",.10);
 printf("SIGHT_RELIGHT_REAL_REFLECT reflection=%d off=%d ui=%d\n",reflection,reflection_off,reflection_ui);
 update("param_ao_strength",1);
 update("param_shadow_strength",1);
 props=obs_source_properties(relight);
 ui=ui&&visible(props,"param_shadow_radius",true)&&visible(props,"param_ao_radius",true);
 if(props)obs_properties_destroy(props);
 printf("SIGHT_RELIGHT_REAL_BOUNCE bounce=%d bounce_off=%d ao_off=%d\n",bounce,bounce_off,ao_off);
 printf("SIGHT_RELIGHT_REAL_OCCLUSION shadow=%d shadow_off=%d ao=%d ui=%d\n",shadow,shadow_off,ao,ui);
 obs_source_set_enabled(depth,false);
 bool lost=wait([&](){return current.size()==baseline.size()&&delta(current,baseline)<2;});
 obs_source_set_enabled(depth,true);
 bool restored=wait([&](){return fresh()&&delta(current,baseline)>1000;});
 update("param_effect_mix",0);
 bool dry=wait([&](){return current.size()==baseline.size()&&delta(current,baseline)<2;});
 if(std::getenv("SIGHT_TEST_MATCHED_CHAIN")){
    update("param_effect_mix",1);
    auto* cfg=obs_source_get_settings(relight);
    obs_data_set_bool(cfg,"sight_preserve_coordinates",true);
    obs_source_update(relight,cfg);
    auto* second=obs_source_create_private("hypershader_filter","Matched second Relight",cfg);
    obs_data_release(cfg);
    bool cpu=false,gpu=false,blocked=false;
    if(second){
        obs_source_filter_add(src,second);
        auto cs2=[&](const char*k){return stat(second,"hypershader_depth_gpu_stats_v1",k);};
        bool ready=wait([&]{return cs2("borrowed_draws")>5;});
        auto change=[&](bool shared){
            for(auto* f:{relight,second}){
                auto* settings=obs_source_get_settings(f);
                obs_data_set_bool(settings,"sight_prefer_gpu_maps",shared);
                obs_source_update(f,settings);obs_data_release(settings);
            }
        };
        change(false);
        auto b1=consumer_stat("borrowed_draws"),b2=cs2("borrowed_draws");
        cpu=ready&&wait([&]{return consumer_stat("private_uploads")>1&&cs2("private_uploads")>1;},100);
        cpu &= consumer_stat("borrowed_draws")==b1&&cs2("borrowed_draws")==b2;
        cfg=obs_source_get_settings(relight);
        obs_data_set_bool(cfg,"sight_preserve_coordinates",false);obs_source_update(relight,cfg);
        std::this_thread::sleep_for(100ms);capture(src);
        auto stopped=cs2("private_uploads"),first=consumer_stat("private_uploads");
        blocked=wait([&]{return consumer_stat("private_uploads")>first+4;},100)&&cs2("private_uploads")==stopped;
        obs_data_set_bool(cfg,"sight_preserve_coordinates",true);obs_source_update(relight,cfg);obs_data_release(cfg);
        change(true);
        gpu=wait([&]{return consumer_stat("borrowed_draws")>b1+5&&cs2("borrowed_draws")>b2+5;},100);
        obs_source_filter_remove(src,second);obs_source_release(second);
    }
    printf("DEPTH_MATCHED_SWITCH cpu=%d blocked=%d gpu=%d\n",cpu,blocked,gpu);
    lease_ok &= cpu&&blocked&&gpu;
 }
 bool pass=lit&&moved&&ui&&lost&&restored&&dry&&shadow&&shadow_off&&ao&&ao_off&&bounce&&bounce_off&&reflection&&reflection_off&&reflection_ui&&lease_ok;
 printf("SIGHT_RELIGHT_REAL_MODEL lit=%d moved=%d ui=%d lost=%d restored=%d dry=%d PASS=%d\n",lit,moved,ui,lost,restored,dry,pass);
 fflush(stdout);
 obs_set_output_source(0,nullptr);obs_source_dec_showing(src);drain_ui();
 obs_source_filter_remove(src,relight);obs_source_release(relight);drain_ui();
 obs_source_filter_remove(src,depth);obs_source_release(depth);obs_source_release(src);
 drain_ui();obs_wait_for_destroy_queue();drain_ui();obs_shutdown();
 return pass?0:1;
}
