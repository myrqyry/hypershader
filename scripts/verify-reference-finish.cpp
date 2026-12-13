// Verify reference finishing through the real filter and named live-source inputs.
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
struct Fixture{gs_texture_t* texture=nullptr;};
static const char* fixtureName(void*){return "Audit video";}
static unsigned width(void*){return W;}static unsigned height(void*){return H;}
static void* create(obs_data_t*settings,obs_source_t*){
 auto*f=new Fixture;
 Frame frame(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
 auto i=(y*W+x)*4;frame[i]=uint8_t(x*255/(W-1));frame[i+1]=uint8_t(y*255/(H-1));frame[i+2]=((x/13+y/11)%2)*200+20;frame[i+3]=255;}
 if(obs_data_get_bool(settings,"alpha_fixture")){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){auto i=(y*W+x)*4;frame[i]=frame[i+1]=frame[i+2]=0;frame[i+3]=x<W/3?0:x<2*W/3?128:255;}
 }
 const int role=obs_data_get_int(settings,"fixture_role");
 if(role)for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  auto i=(y*W+x)*4;
  int level=x<W/4?20:x>=3*W/4?225:100;
  if(role==3){frame[i]=frame[i+1]=frame[i+2]=x<W/2?255:0;frame[i+3]=255;continue;}
  frame[i]=uint8_t(std::min(255,level+(role==1?30:0)));
  frame[i+1]=uint8_t(std::min(255,level+(role==1?10:0)));
  frame[i+2]=uint8_t(std::min(255,level+(role==1?5:0)));
  if(role==1&&y<24&&x>=W/4&&x<3*W/4){
   const int detail=x<W/2?40:0;
   for(int c=0;c<3;c++)frame[i+c]=uint8_t(100+detail);
  }
  frame[i+3]=y>=H-8?128:255;
  if(frame[i+3]<255)for(int c=0;c<3;c++)frame[i+c]/=2;
 }
 const uint8_t*p=frame.data();obs_enter_graphics();f->texture=gs_texture_create(W,H,GS_RGBA,1,&p,0);obs_leave_graphics();return f;
}
static void destroy(void*p){auto*f=static_cast<Fixture*>(p);obs_enter_graphics();gs_texture_destroy(f->texture);obs_leave_graphics();delete f;}
static void render(void*p,gs_effect_t*){obs_source_draw(static_cast<Fixture*>(p)->texture,0,0,W,H,false);}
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

static bool near(int a,int b){return abs(a-b)<=3;}

int main(int argc,char**argv){
 if(argc!=4||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_source_info fixture{};fixture.id="hs_finish_input";fixture.type=OBS_SOURCE_TYPE_INPUT;fixture.output_flags=OBS_SOURCE_VIDEO;
 fixture.get_name=fixtureName;fixture.create=create;fixture.destroy=destroy;fixture.get_width=width;fixture.get_height=height;fixture.video_render=render;
 obs_register_source(&fixture);
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto make=[&](const char*name,int role){auto*d=obs_data_create();obs_data_set_int(d,"fixture_role",role);
   auto*s=obs_source_create("hs_finish_input",name,d,nullptr);obs_data_release(d);if(s)obs_source_inc_showing(s);return s;};
 auto*base=make("Finish enhanced",1),*original=make("Finish original",2),*mask=make("Finish mask",3);
 if(!base||!original||!mask)return 5;
 auto enhanced=capture(base),reference=capture(original);
 auto*cfg=obs_data_create();obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
 auto*fx=obs_source_create("hypershader_filter","Reference finish",cfg,nullptr);obs_data_release(cfg);
 if(!fx)return 6;
 obs_source_filter_add(base,fx);obs_set_output_source(0,base);
 const char*path="shaders/root/filter.reference_finish.effect";
 auto*priv=obs_source_get_private_settings(fx);
 obs_data_set_string(priv,"hypershader_builder_compile_path",path);
 obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
 auto update=[&](auto edit){auto*d=obs_source_get_settings(fx);edit(d);obs_source_update(fx,d);obs_data_release(d);};
 update([&](obs_data_t*d){obs_data_set_string(d,"shader_file",path);});
 auto wait=[&](int count=30){Frame out;for(int i=0;i<count;i++){drainUI();out=capture(base);std::this_thread::sleep_for(20ms);}return out;};
 auto missing=wait(50);
 priv=obs_source_get_private_settings(fx);std::string state=obs_data_get_string(priv,"hypershader_builder_compile_state");obs_data_release(priv);
 auto*props=obs_source_properties(fx);
 bool slots=true;for(int i=0;i<2;i++){auto*p=obs_properties_get(props,("channel"+std::to_string(i)+"_group").c_str());
  slots&=p&&obs_property_visible(p)&&std::string(obs_property_description(p))==(i==0?"Aligned Original":"Selection Mask");}
 obs_properties_destroy(props);
 update([&](obs_data_t*d){obs_data_set_int(d,"channel0_type",2);obs_data_set_string(d,"channel0_source",obs_source_get_name(original));
  obs_data_set_int(d,"channel1_type",2);obs_data_set_string(d,"channel1_source",obs_source_get_name(mask));});
 auto neutral=wait(50);
 auto set=[&](const char*key,double value){update([&](obs_data_t*d){obs_data_set_double(d,key,value);});return wait();};
 auto dry=set("param_enhancement_mix",0.);
 auto mix=set("param_enhancement_mix",1.);
 auto color=set("param_color_hold",1.);
 set("param_color_hold",0.);
 auto lighting=set("param_lighting_hold",1.);
 set("param_lighting_hold",0.);
 auto texture=set("param_texture_hold",1.);
 auto narrow=set("param_separation_radius",1.);
 auto wide=set("param_separation_radius",16.);
 set("param_separation_radius",4.);set("param_texture_hold",0.);
 auto guard=set("param_artifact_guard",1.);
 set("param_artifact_guard",0.);
 auto highlights=set("param_highlight_hold",1.);
 set("param_highlight_hold",0.);
 auto shadows=set("param_shadow_hold",1.);
 set("param_shadow_hold",0.);
 auto mode=[&](int n){update([&](obs_data_t*d){obs_data_set_int(d,"param_region_mode",n);});return wait();};
 auto inside=mode(1),outside=mode(2);
 update([&](obs_data_t*d){obs_data_set_int(d,"channel1_type",0);});auto no_mask=wait();
 mode(0);
 auto preview=[&](int n){update([&](obs_data_t*d){obs_data_set_int(d,"param_view_mode",n);});return wait();};
 auto original_view=preview(1),difference=preview(2),wipe=preview(3);
 preview(0);
 update([&](obs_data_t*d){obs_data_set_int(d,"channel0_type",1);obs_data_set_string(d,"channel0_file",argv[3]);});
 auto mismatch=wait(50);
 update([&](obs_data_t*d){obs_data_set_int(d,"channel0_type",0);});auto no_ref=wait();
 auto at=[](const Frame&f,unsigned x,unsigned c=0){return f.size()==W*H*4?int(f[(H/2*W+x)*4+c]):-999;};
 bool alpha=true;for(const auto*f:{&dry,&color,&lighting,&guard,&inside,&outside,&no_mask})
  for(size_t i=0;alpha&&i<enhanced.size();i+=4){if(f->size()!=enhanced.size()){alpha=false;break;}
    alpha&=(*f)[i+3]==enhanced[i+3];if(enhanced[i+3]<250)alpha&=std::equal(f->begin()+i,f->begin()+i+4,enhanced.begin()+i);}
 bool dry_ok=at(dry,70)==at(reference,70)&&at(dry,70,1)==at(reference,70,1);
 bool color_ok=near(at(color,70),at(color,70,1))&&near(at(color,70,1),at(color,70,2))&&at(color,70)>at(reference,70);
 bool light_ok=near(int(.2126*at(lighting,70)+.7152*at(lighting,70,1)+.0722*at(lighting,70,2)),at(reference,70));
 bool guard_ok=at(guard,70)<at(enhanced,70)-10&&at(guard,70)>at(reference,70);
 bool tone_ok=at(highlights,145)<at(enhanced,145)-10&&at(shadows,10)<at(enhanced,10)-10&&at(highlights,70)==at(enhanced,70)&&at(shadows,70)==at(enhanced,70);
 bool mask_ok=at(inside,50)==at(enhanced,50)&&at(inside,100)==at(reference,100)&&at(outside,50)==at(reference,50)&&at(outside,100)==at(enhanced,100)&&at(no_mask,50)==at(reference,50)&&at(no_mask,100)==at(reference,100);
 for(const auto& pair:std::vector<std::pair<const char*,const Frame*>>{{"base",&enhanced},{"missing",&missing},{"neutral",&neutral},{"dry",&dry},{"mask",&inside},{"no_ref",&no_ref}}){
  std::cout<<"REFERENCE_PIXELS "<<pair.first;
  for(unsigned y:{H/2,H-4}){auto i=(y*W+70)*4;if(pair.second->size()==W*H*4)for(int c=0;c<4;++c)std::cout<<" "<<int((*pair.second)[i+c]);}
  std::cout<<"\n";
 }
 auto detail=[](const Frame&f){return f.size()==W*H*4?int(f[(12*W+W/2-2)*4]):-999;};
 bool texture_ok=detail(enhanced)>detail(texture)+5&&detail(narrow)>detail(wide)+5&&at(texture,70)==at(enhanced,70);
 bool compare_ok=at(original_view,70)==at(reference,70)&&near(at(difference,70),120)&&
    at(wipe,50)==at(reference,50)&&at(wipe,100)==at(enhanced,100);
 bool mismatch_ok=mismatch==enhanced;
 bool ok=state=="succeeded"&&slots&&missing==enhanced&&neutral==enhanced&&mix==enhanced&&no_ref==enhanced&&dry_ok&&color_ok&&light_ok&&guard_ok&&tone_ok&&mask_ok&&alpha&&texture_ok&&compare_ok&&mismatch_ok;
 std::cout<<"REFERENCE_FINISH compile="<<state<<" slots="<<slots<<" missing="<<(missing==enhanced)<<" neutral="<<(neutral==enhanced)
 <<" dry="<<dry_ok<<" color="<<color_ok<<" lighting="<<light_ok<<" guard="<<guard_ok<<" tones="<<tone_ok<<" mask="<<mask_ok<<" alpha="<<alpha<<" texture="<<texture_ok<<" compare="<<compare_ok<<" mismatch="<<mismatch_ok<<" pass="<<ok<<std::endl;
 std::cout<<"REFERENCE_EXTRA texture="<<texture_ok<<" radius="<<detail(narrow)<<"/"<<detail(wide)<<" compare="<<compare_ok<<" mismatch="<<mismatch_ok<<std::endl;
 obs_set_output_source(0,nullptr);obs_source_filter_remove(base,fx);obs_source_release(fx);
 for(auto*s:{base,original,mask}){obs_source_dec_showing(s);obs_source_release(s);}
 drainUI();obs_wait_for_destroy_queue();obs_shutdown();return ok?0:1;
}
