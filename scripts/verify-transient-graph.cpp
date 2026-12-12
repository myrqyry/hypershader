#include <dlfcn.h>
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/platform.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <chrono>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <set>
#include <map>
#include <inttypes.h>
#include <atomic>
static uint32_t W=96,H=72;
static bool fixed_passes=false;
static thread_local bool measuring=false;
static std::set<gs_texrender_t*> surfaces;
extern "C" bool gs_texrender_begin(gs_texrender_t* target,uint32_t w,uint32_t h){
    using Fn=bool(*)(gs_texrender_t*,uint32_t,uint32_t);
    static auto real=reinterpret_cast<Fn>(dlsym(RTLD_NEXT,"gs_texrender_begin"));
    if(measuring&&((w==(W+1)/2&&h==(H+1)/2)||(fixed_passes&&w==48&&h==36)))surfaces.insert(target);
    return real(target,w,h);
}
using namespace std::chrono_literals;
static const char* fixture_name(void*) {return "Transient input fixture";}
struct Fixture {
    gs_texture_t* tex=nullptr;
    std::atomic<uint32_t> width{96},height{72};
};
static Fixture* fixture=nullptr;
static uint32_t fixture_width(void* p) {return static_cast<Fixture*>(p)->width.load();}
static uint32_t fixture_height(void* p) {return static_cast<Fixture*>(p)->height.load();}
static bool resize_fixture(uint32_t w,uint32_t h) {
    std::vector<uint8_t> pixels(size_t(w)*h*4,255);
    const uint8_t* data=pixels.data();
    obs_enter_graphics();
    auto* tex=gs_texture_create(w,h,GS_RGBA,1,&data,0);
    if(tex){
        if(fixture->tex)gs_texture_destroy(fixture->tex);
        fixture->tex=tex;
        fixture->width=w;fixture->height=h;
        W=w;H=h;
    }
    obs_leave_graphics();
    return tex!=nullptr;
}
static void* fixture_create(obs_data_t*,obs_source_t*) {
    fixture=new Fixture;
    if(!resize_fixture(W,H)){delete fixture;fixture=nullptr;return nullptr;}
    return fixture;
}
static void fixture_destroy(void* p) {
    auto* f=static_cast<Fixture*>(p);
    obs_enter_graphics();gs_texture_destroy(f->tex);obs_leave_graphics();
    delete f;fixture=nullptr;
}
static void fixture_render(void* p,gs_effect_t*) {
    auto* f=static_cast<Fixture*>(p);
    obs_source_draw(f->tex,0,0,f->width.load(),f->height.load(),false);
}
static obs_source_info fixture_info={
    .id="hs_transient_fixture",.type=OBS_SOURCE_TYPE_INPUT,.output_flags=OBS_SOURCE_VIDEO,
    .get_name=fixture_name,.create=fixture_create,.destroy=fixture_destroy,
    .get_width=fixture_width,.get_height=fixture_height,.video_render=fixture_render
};

struct Stats {int red=-1,green=-1;bool valid=false;uint64_t hash=0;std::vector<uint8_t> rgba;};
Stats render(obs_source_t* source) {
    Stats st;
    obs_enter_graphics();
    gs_set_cull_mode(GS_NEITHER);
    auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
    auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
    if(target&&stage&&gs_texrender_begin(target,W,H)) {
        gs_projection_push();gs_matrix_push();gs_matrix_identity();
        gs_ortho(0,float(W),0,float(H),-100,100);
        measuring=true;
        obs_source_video_render(source);
        measuring=false;
        gs_matrix_pop();gs_projection_pop();
        gs_texrender_end(target);
        auto* tex=gs_texrender_get_texture(target);
        if(tex) {
            gs_stage_texture(stage,tex);
            uint8_t* pixels=nullptr;uint32_t pitch=0;
            if(gs_stagesurface_map(stage,&pixels,&pitch)) {
                uint8_t* sample=pixels+(H/2)*pitch+(W/2)*4;
                st.red=int(sample[0]);st.green=int(sample[1]);
                st.rgba.reserve(W*H*4);
                st.hash=UINT64_C(14695981039346656037);
                for (uint32_t y=0;y<H;++y) {
                    for (uint32_t x=0;x<W*4;++x) {
                        st.rgba.push_back(pixels[y*pitch+x]);
                        st.hash ^= pixels[y*pitch+x];
                        st.hash *= UINT64_C(1099511628211);
                    }
                }
                st.valid=true;
                gs_stagesurface_unmap(stage);
            }
        }
    }
    if(stage)gs_stagesurface_destroy(stage);
    if(target)gs_texrender_destroy(target);
    obs_leave_graphics();
    return st;
}


int main(int argc,char**argv){
    if(argc!=5||!obs_startup("en-US",nullptr,nullptr))return 2;
    fixed_passes=std::getenv("HS_TRANSIENT_FIXED")!=nullptr;
    obs_video_info vi={};
    vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
    vi.base_width=W;vi.base_height=H;vi.output_width=W;vi.output_height=H;
    vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
    obs_module_t* module=nullptr;
    if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 4;
    auto* settings=obs_data_create();
    obs_data_set_int(settings,"preset",-1);
    obs_data_set_int(settings,"source_width",W);obs_data_set_int(settings,"source_height",H);
    obs_data_set_bool(settings,"sight_use_tracking",true);
    obs_data_set_string(settings,"shader_file","shaders/root/transient.effect");
    const bool filterLane=true;
    auto* source=obs_source_create(filterLane?"hypershader_filter":"hypershader_source","Transient graph probe",settings,nullptr);
    obs_data_release(settings);
    if(!source)return 5;
    obs_source_t* visible=source;
    if(filterLane) {
        obs_register_source(&fixture_info);
        visible=obs_source_create("hs_transient_fixture","Transient input",nullptr,nullptr);
        if(!visible)return 6;
        obs_source_filter_add(visible,source);
    }
    obs_source_inc_showing(visible);
    int valid=0,first=-1,last=-1;
    bool stable=true;
    std::map<int,Stats> frames;
    for(int i=0;i<70;i++){
        auto st=render(visible);
        if(st.valid&&st.red>0&&abs(st.green-153)<=2){
            if(first<0)first=st.red;
            last=st.red;valid++;
            auto result=frames.emplace(st.red,st);
            stable &= result.second || result.first->second.rgba==st.rgba;
        }
        std::this_thread::sleep_for(20ms);
    }
    calldata_t call;
    calldata_init(&call);
    const bool reservation_ok=proc_handler_call(obs_source_get_proc_handler(source),"hypershader_graph_budget_v1",&call);
    const long long reservation=calldata_int(&call,"reserved_bytes");
    calldata_free(&call);
    const long long expected_bytes=std::strtoll(argv[4],nullptr,10);
    const bool budget_ok=reservation_ok&&reservation==expected_bytes;
    printf("TRANSIENT_GRAPH_BUDGET bytes=%lld expected=%lld PASS=%d\n",reservation,expected_bytes,budget_ok);
    bool pass=budget_ok&&stable&&valid>=25&&last>first+15&&surfaces.size()==static_cast<size_t>(atoi(argv[3]));
    for(const auto& [red,frame]:frames)
        printf("TRANSIENT_GRAPH_HASH red=%d hash=%016" PRIx64 "\n",red,frame.hash);
    if(const char* dump=std::getenv("HS_TRANSIENT_DUMP")) {
        FILE* file=std::fopen(dump,"wb");
        if(!file) pass=false;
        else {
            for(const auto& [red,frame]:frames) {
                pass &= std::fputc(red,file)!=EOF;
                pass &= std::fwrite(frame.rgba.data(),1,frame.rgba.size(),file)==frame.rgba.size();
            }
            pass &= std::fclose(file)==0;
        }
    }
    printf("TRANSIENT_GRAPH valid=%d first=%d last=%d physical_targets=%zu PASS=%d\n",
           valid,first,last,surfaces.size(),pass);
    if(atoi(argv[3])==4) {
        for(const char* path:{"shaders/root/bad-end.effect","shaders/root/bad-future.effect","shaders/root/bad-history.effect","shaders/root/bad-bake.effect","shaders/root/bad-persistent-end.effect"}) {
            auto* cfg=obs_source_get_settings(source);
            obs_data_set_string(cfg,"shader_file",path);
            obs_source_update(source,cfg);obs_data_release(cfg);
            int retained=0;
            for(int i=0;i<20;i++){
                auto st=render(visible);
                retained+=st.valid&&abs(st.red-204)<=2&&abs(st.green-153)<=2;
                std::this_thread::sleep_for(25ms);
            }
            bool ok=retained>=18;
            printf("TRANSIENT_GRAPH_REJECT %s retained=%d PASS=%d\n",path,retained,ok);
            pass&=ok;
        }
    }
    // A real source-size change on the same filter, with fresh target
    // allocations and history, including a return to the original extent.
    FILE* resize_dump=nullptr;
    if(const char* path=std::getenv("HS_TRANSIENT_RESIZE_DUMP")){
        resize_dump=std::fopen(path,"wb");
        pass &= resize_dump!=nullptr;
    }
    for(const auto& extent:{std::pair<uint32_t,uint32_t>{93,69},{121,83},{96,72}}){
        bool ok=resize_fixture(extent.first,extent.second);
        surfaces.clear();
        int reset=-1,previous=-1;
        for(int n=0;n<20&&ok;++n){
            auto st=render(visible);
            if(n==0)reset=st.red;
            ok=st.valid&&abs(st.green-153)<=2&&st.red>previous&&
                st.rgba.size()==size_t(W)*H*4;
            previous=st.red;
            if(resize_dump)ok &= std::fwrite(st.rgba.data(),1,st.rgba.size(),resize_dump)==st.rgba.size();
        }
        calldata_t budget;calldata_init(&budget);
        bool got=proc_handler_call(obs_source_get_proc_handler(source),"hypershader_graph_budget_v1",&budget);
        const long long actual=calldata_int(&budget,"reserved_bytes");
        calldata_free(&budget);
        const long long half=1LL*((W+1)/2)*((H+1)/2);
        const long long count=std::atoi(argv[3]);
        const long long expected=12LL*W*H+4+8*half+
            (count-2)*(fixed_passes?48LL*36*16:half*4);
        ok &= reset>0&&reset<=6&&previous>reset+15&&got&&actual==expected&&
            surfaces.size()==size_t(count);
        printf("TRANSIENT_GRAPH_RESIZE %ux%u reset=%d last=%d targets=%zu bytes=%lld expected=%lld PASS=%d\n",
               W,H,reset,previous,surfaces.size(),actual,expected,ok);
        pass &= ok;
    }
    if(resize_dump)pass &= std::fclose(resize_dump)==0;
    obs_source_dec_showing(visible);
    if(filterLane){obs_source_filter_remove(visible,source);obs_source_release(visible);}
    obs_source_remove(source);obs_source_release(source);
    obs_wait_for_destroy_queue();obs_shutdown();
    return pass?0:1;
}
