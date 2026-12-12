// Real native OBS pixel-art filter test: property controls, block reduction,
// resizing and exact bypass.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/platform.h>
#include <vector>
#include <cstdio>
#include <string>
#include <thread>
#include <chrono>
#include <iostream>
#include <cstring>
#include <cstdlib>
#include <atomic>
using namespace std::chrono_literals;
unsigned W=240,H=136;
using Frame=std::vector<uint8_t>;
struct TestSource {gs_texture_t* texture=nullptr;std::atomic<uint32_t> width{0},height{0};};
TestSource* active=nullptr;
Frame make_frame(int shift) {
 Frame f(W*H*4,255);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  auto i=4*(y*W+x);
  f[i]=uint8_t((x*3+y*5+shift)%256);
  f[i+1]=uint8_t((x*2+y+shift)%256);
  f[i+2]=uint8_t((x+y*3+shift)%256);
 }
 return f;
}
const char* source_name(void*){return "Bright moving video fixture";}
uint32_t source_width(void* data){return static_cast<TestSource*>(data)->width.load();}
uint32_t source_height(void* data){return static_cast<TestSource*>(data)->height.load();}
void* source_create(obs_data_t*,obs_source_t*){
 auto* s=new TestSource;
 auto frame=make_frame(10);
 const uint8_t* pixels=frame.data();
 obs_enter_graphics();
 s->texture=gs_texture_create(W,H,GS_RGBA,1,&pixels,GS_DYNAMIC);
 s->width=W;s->height=H;
 obs_leave_graphics(); active=s;return s;
}
void source_destroy(void* data){
 auto* s=(TestSource*)data;
 obs_enter_graphics();
 if(s->texture)gs_texture_destroy(s->texture);
 obs_leave_graphics();active=nullptr;delete s;
}
void source_render(void* data,gs_effect_t*){
 auto* s=(TestSource*)data;
 if(s->texture)obs_source_draw(s->texture,0,0,s->width.load(),s->height.load(),false);
}
obs_source_info source_info{
 .id="hyper_pixel_art_test_source",
 .type=OBS_SOURCE_TYPE_INPUT,
 .output_flags=OBS_SOURCE_VIDEO,
 .get_name=source_name,
 .create=source_create,
 .destroy=source_destroy,
 .get_width=source_width,
 .get_height=source_height,
 .video_render=source_render,
};
Frame render(obs_source_t* source) {
 Frame frame;
 obs_enter_graphics();
 auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 if(target&&stage&&gs_texrender_begin(target,W,H)){
  gs_projection_push();gs_matrix_push();gs_matrix_identity();
  gs_ortho(0,float(W),0,float(H),-100,100);
  obs_source_video_render(source);
  gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
  if(auto* texture=gs_texrender_get_texture(target)){
   gs_stage_texture(stage,texture);
   uint8_t* data=nullptr;uint32_t pitch=0;
   if(gs_stagesurface_map(stage,&data,&pitch)){
    frame.resize(W*H*4);
    for(unsigned y=0;y<H;y++)std::memcpy(frame.data()+y*W*4,data+y*pitch,W*4);
    gs_stagesurface_unmap(stage);
   }
  }
 }
 if(stage)gs_stagesurface_destroy(stage);
 if(target)gs_texrender_destroy(target);
 obs_leave_graphics();
 return frame;
}
size_t diff(const Frame& a,const Frame& b) {
 if(a.size()!=b.size())return size_t(-1);
 size_t total=0;
 for(size_t i=0;i<a.size();i+=4)
  for(int k=0;k<3;k++)total+=(abs(int(a[i+k])-int(b[i+k]))>2);
 return total;
}

int main(int argc,char** argv) {
 if(argc!=4)return 2;
 if(std::getenv("HS_PIXEL_ODD_SIZE")){W=237;H=133;}
 if(!obs_startup("en-US",nullptr,nullptr))return 1;
 obs_video_info info{};
 info.graphics_module="libobs-opengl";
 info.fps_num=30;info.fps_den=1;
 info.base_width=W;info.base_height=H;
 info.output_width=W;info.output_height=H;
 info.output_format=VIDEO_FORMAT_RGBA;info.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&info)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 1;}
 obs_register_source(&source_info);
 obs_module_t* module=nullptr;
 int open=obs_open_module(&module,argv[1],argv[2]);
 if(open!=MODULE_SUCCESS||!obs_init_module(module)){obs_shutdown();return 1;}
 auto* source=obs_source_create("hyper_pixel_art_test_source","Bright moving video",nullptr,nullptr);
 auto* data=obs_data_create();
 obs_data_set_string(data,"shader_file",argv[3]);
 obs_data_set_double(data,"param_pixel_size",8.0);
 obs_data_set_double(data,"param_outline_strength",0.65);
 obs_data_set_double(data,"param_contrast_strength",0.8);
 obs_data_set_double(data,"param_effect_mix",1.0);
 auto* effect=obs_source_create("hypershader_filter","Detail Pixel Art",data,nullptr);
 obs_data_release(data);
 if(!source||!effect){obs_shutdown();return 1;}
 obs_source_filter_add(source,effect);obs_source_inc_showing(source);
 auto input=make_frame(21);
 obs_enter_graphics();gs_texture_set_image(active->texture,input.data(),W*4,false);obs_leave_graphics();
 Frame on;
 bool controls=false;
 for(int i=0;i<60;i++){
  on=render(source);
  auto* props=obs_source_properties(effect);
  controls=props&&obs_properties_get(props,"param_pixel_size")&&obs_properties_get(props,"param_outline_strength")&&obs_properties_get(props,"param_contrast_strength")&&obs_properties_get(props,"param_palette_levels")&&obs_properties_get(props,"param_effect_mix");
  if(props)obs_properties_destroy(props);
  if(controls&&diff(on,input)>1000)break;
  std::this_thread::sleep_for(65ms);
 }
 auto update=[&](const char* key,double n){
  auto* settings=obs_source_get_settings(effect);obs_data_set_double(settings,key,n);
  obs_source_update(effect,settings);obs_data_release(settings);
  Frame result;for(int i=0;i<8;i++){std::this_thread::sleep_for(40ms);result=render(source);}return result;
 };
 auto small=update("param_pixel_size",4.0);
 auto large=update("param_pixel_size",16.0);
 auto palette=update("param_palette_levels",4.0);
 auto off=update("param_effect_mix",0.0);
 bool sizes=on.size()==input.size()&&small.size()==input.size()&&off.size()==input.size();
 unsigned block_errors=0;
 if(sizes)for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  auto i=4*(y*W+x),j=4*((y/8*8)*W+x/8*8);
  for(int c=0;c<3;c++)block_errors+=std::abs(int(on[i+c])-int(on[j+c]))>2;
 }
 auto changed=diff(on,input),resized=diff(on,small),bypass=diff(off,input);
 std::cout<<"PIXEL_FILTER controls="<<controls<<" sizes="<<sizes<<" block_errors="<<block_errors<<" changed="<<changed<<" resized="<<resized<<" bypass="<<bypass<<"\n";
 bool ok=controls&&sizes&&!block_errors&&changed>1000&&resized>1000&&bypass==0&&
         large.size()==input.size()&&palette.size()==input.size();
 auto budget_ok=[&](){
 if(const char* copies=std::getenv("HS_PIXEL_EXPECT_COPIES")){
  calldata_t call;calldata_init(&call);
  bool got=proc_handler_call(obs_source_get_proc_handler(effect),"hypershader_graph_budget_v1",&call);
  auto bytes=calldata_int(&call,"reserved_bytes");calldata_free(&call);
  auto expected=3LL*W*H*4+4+std::atoi(copies)*4LL*(W*H+((W+3)/4)*((H+3)/4));
  bool match=got&&bytes==expected;
  std::cout<<"PIXEL_RESERVATION bytes="<<bytes<<" expected="<<expected<<" PASS="<<match<<"\n";
  return match;
 }
 return true;
 };
 ok &= budget_ok();
 if(const char* dump=std::getenv("HS_PIXEL_DUMP")){
  FILE* file=std::fopen(dump,"wb");
  if(!file)ok=false;
  else{
   for(const auto* frame:{&on,&small,&large,&palette,&off})
    ok &= std::fwrite(frame->data(),1,frame->size(),file)==frame->size();
   ok &= std::fclose(file)==0;
  }
 }
 // Resize the actual source texture while the same filter remains attached.
 // Repeat the original extent after two odd sizes to catch stale allocations.
 if(std::getenv("HS_PIXEL_LIVE_RESIZE")){
  const unsigned originalW=W,originalH=H;
  FILE* out=nullptr;
  if(const char* path=std::getenv("HS_PIXEL_RESIZE_DUMP")){
   out=std::fopen(path,"wb");ok &= out!=nullptr;
  }
  for(const auto& extent:{std::pair<unsigned,unsigned>{233,131},{257,149},{originalW,originalH}}){
   W=extent.first;H=extent.second;
   auto fresh=make_frame(21);
   const uint8_t* pixels=fresh.data();
   obs_enter_graphics();
   auto* tex=gs_texture_create(W,H,GS_RGBA,1,&pixels,GS_DYNAMIC);
   if(tex){
    gs_texture_destroy(active->texture);active->texture=tex;
    active->width=W;active->height=H;
   }
   obs_leave_graphics();
   if(!tex){ok=false;break;}
   auto wet=update("param_effect_mix",1.0);
   auto repeat=render(source);
   auto dry=update("param_effect_mix",0.0);
   bool pass=wet.size()==fresh.size()&&wet==repeat&&dry==fresh&&diff(wet,fresh)>1000;
   pass &= budget_ok();
   if(out)for(const auto* frame:{&wet,&repeat,&dry})
     pass &= std::fwrite(frame->data(),1,frame->size(),out)==frame->size();
   std::cout<<"PIXEL_LIVE_RESIZE "<<W<<"x"<<H<<" stable="<<(wet==repeat)<<" exact_dry="<<(dry==fresh)<<" PASS="<<pass<<"\n";
   ok &= pass;
  }
  if(out)ok &= std::fclose(out)==0;
 }
 obs_source_dec_showing(source);obs_source_filter_remove(source,effect);obs_source_release(effect);obs_source_release(source);obs_shutdown();
 return ok?0:1;
}
