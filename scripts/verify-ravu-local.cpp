#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <util/bmem.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>
namespace fs=std::filesystem;
constexpr unsigned W=128,H=96;
using Frame=std::vector<uint8_t>;
struct Fixture{gs_texture_t* texture;};
static void* create(obs_data_t*d,obs_source_t*){
 Frame pixels(W*H*4);
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
  auto i=(y*W+x)*4;int a=obs_data_get_bool(d,"alpha")?128:255;
  bool flat=obs_data_get_bool(d,"flat");
  pixels[i]=flat?80:((x/5+y/7)%2?220:30)*a/255;
  pixels[i+1]=flat?120:((x/5+y/7)%2?175:40)*a/255;
  pixels[i+2]=flat?160:((x/5+y/7)%2?70:200)*a/255;pixels[i+3]=a;
 }
 const uint8_t*p=pixels.data();obs_enter_graphics();auto*t=gs_texture_create(W,H,GS_RGBA,1,&p,0);obs_leave_graphics();
 return t?new Fixture{t}:nullptr;
}
static void destroy(void*p){auto*f=static_cast<Fixture*>(p);obs_enter_graphics();gs_texture_destroy(f->texture);obs_leave_graphics();delete f;}
static void render(void*p,gs_effect_t*){obs_source_draw(static_cast<Fixture*>(p)->texture,0,0,W,H,false);}
static Frame capture(obs_source_t*s,unsigned w,unsigned h){
 Frame out;obs_enter_graphics();auto*rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(w,h,GS_RGBA);
 if(rt&&stage&&gs_texrender_begin(rt,w,h)){
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,w,0,h,-100,100);vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(rt);
  if(auto*tex=gs_texrender_get_texture(rt)){gs_stage_texture(stage,tex);uint8_t*p=nullptr;uint32_t pitch=0;
   if(gs_stagesurface_map(stage,&p,&pitch)){out.resize(w*h*4);for(unsigned y=0;y<h;++y)memcpy(out.data()+y*w*4,p+y*pitch,w*4);gs_stagesurface_unmap(stage);}}
 }
 if(stage)gs_stagesurface_destroy(stage);if(rt)gs_texrender_destroy(rt);obs_leave_graphics();return out;
}
static bool bilinear(const Frame&src,const Frame&out,unsigned w,unsigned h){
 if(src.size()!=W*H*4||out.size()!=w*h*4)return false;
 int worst=0;
 for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
  double px=(x+.5)*W/w-.5,py=(y+.5)*H/h-.5;
  int ix=int(floor(px)),iy=int(floor(py));double fx=px-ix,fy=py-iy;
  for(int c=0;c<4;++c){
   double v=0;
   for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx)
    v+=src[(std::clamp(iy+dy,0,int(H)-1)*W+std::clamp(ix+dx,0,int(W)-1))*4+c]*(dx?fx:1-fx)*(dy?fy:1-fy);
   worst=std::max(worst,int(std::abs(v-out[(y*w+x)*4+c])+.5));
  }
 }
 printf("RAVU_DRY max=%d\n",worst);return worst<=2;
}
int main(int argc,char**argv){
 if((argc!=3&&argc!=4)||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;v.base_width=v.output_width=W*2;v.base_height=v.output_height=H*2;v.output_format=VIDEO_FORMAT_RGBA;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 char*config=obs_module_get_config_path(mod,"ravu-zoom-rgb");fs::path dest(config);bfree(config);
 fs::create_directories(dest.parent_path());
 // Missing assets must be a usable bilinear scaler, not a broken source.
 auto*missing=obs_source_create("hypershader_ravu_local","Missing local assets",nullptr,nullptr);
 if(!missing){puts("RAVU missing source registration");return 5;}
 if(argc==4)fs::copy(argv[3],dest,fs::copy_options::recursive);
 obs_source_info si{};si.id="hs_ravu_fixture";si.type=OBS_SOURCE_TYPE_INPUT;si.output_flags=OBS_SOURCE_VIDEO;
 si.get_name=[](void*){return "RAVU fixture";};si.create=create;si.destroy=destroy;si.video_render=render;si.get_width=[](void*){return W;};si.get_height=[](void*){return H;};obs_register_source(&si);
 auto*base=obs_source_create(si.id,"RAVU source",nullptr,nullptr);obs_source_inc_showing(base);
 auto src=capture(base,W,H);

 auto set=[&](obs_source_t*f,double scale,double mix){
  auto*d=obs_source_get_settings(f);obs_data_set_double(d,"scale",scale);obs_data_set_double(d,"mix",mix);obs_source_update(f,d);obs_data_release(d);
 };
 auto pump=[&](obs_source_t*s,unsigned w,unsigned h){Frame f;for(int i=0;i<6;++i){f=capture(s,w,h);std::this_thread::sleep_for(std::chrono::milliseconds(35));}return f;};
 obs_source_filter_add(base,missing);obs_set_output_source(0,base);
 bool fallback=bilinear(src,pump(base,W*3/2,H*3/2),W*3/2,H*3/2);
 fallback&=obs_source_get_width(base)==W*3/2&&obs_source_get_height(base)==H*3/2;
 set(missing,1.25,0);
 fallback&=bilinear(src,pump(base,W*5/4,H*5/4),W*5/4,H*5/4)&&obs_source_get_width(base)==W*5/4&&obs_source_get_height(base)==H*5/4;
 obs_source_filter_remove(base,missing);obs_source_release(missing);
 if(argc==3){
  obs_set_output_source(0,nullptr);obs_source_dec_showing(base);obs_source_release(base);obs_wait_for_destroy_queue();obs_shutdown();
  printf("RAVU_NO_ASSETS fallback=%d\n",fallback);return !fallback;
 }
 auto*filter=obs_source_create("hypershader_ravu_local","Local RAVU",nullptr,nullptr);
 if(!filter)return 6;
 obs_source_filter_add(base,filter);auto wet=pump(base,W*3/2,H*3/2);
 bool dims=obs_source_get_width(base)==W*3/2&&obs_source_get_height(base)==H*3/2;
 set(filter,1.5,0);auto dry=pump(base,W*3/2,H*3/2);bool bypass=bilinear(src,dry,W*3/2,H*3/2);
 bool changed=wet.size()==dry.size()&&!wet.empty()&&wet!=dry;
 set(filter,2,1);auto twice=pump(base,W*2,H*2);dims&=obs_source_get_width(base)==W*2&&obs_source_get_height(base)==H*2&&twice.size()==W*H*16;
 obs_source_filter_remove(base,filter);
 auto*d=obs_data_create();obs_data_set_bool(d,"alpha",true);auto*alpha=obs_source_create(si.id,"Alpha",d,nullptr);obs_data_release(d);obs_source_inc_showing(alpha);
 obs_source_filter_add(alpha,filter);obs_set_output_source(0,alpha);
 auto wetAlpha=pump(alpha,W*2,H*2);set(filter,2,0);auto dryAlpha=pump(alpha,W*2,H*2);
 bool preserve=!dryAlpha.empty()&&wetAlpha==dryAlpha;
 obs_source_filter_remove(alpha,filter);
 d=obs_data_create();obs_data_set_bool(d,"flat",true);auto*flat=obs_source_create(si.id,"Flat",d,nullptr);obs_data_release(d);obs_source_inc_showing(flat);
 obs_source_filter_add(flat,filter);obs_set_output_source(0,flat);set(filter,1.5,1);auto flatOut=pump(flat,W*3/2,H*3/2);
 bool constant=flatOut.size()==W*H*9;
 for(size_t i=0;i<flatOut.size();i+=4)constant&=std::abs(int(flatOut[i])-80)<=2&&std::abs(int(flatOut[i+1])-120)<=2&&std::abs(int(flatOut[i+2])-160)<=2&&flatOut[i+3]==255;
 // Retain bounded evidence for optional independent reference comparison.
 std::ofstream("input.rgba",std::ios::binary).write(reinterpret_cast<const char*>(src.data()),src.size());
 std::ofstream("output.rgba",std::ios::binary).write(reinterpret_cast<const char*>(wet.data()),wet.size());
 obs_source_filter_remove(flat,filter);obs_set_output_source(0,nullptr);
 for(auto*s:{base,alpha,flat}){obs_source_dec_showing(s);obs_source_release(s);}
 obs_source_release(filter);obs_wait_for_destroy_queue();obs_shutdown();
 printf("RAVU_NATIVE dims=%d fallback=%d dry=%d changed=%d alpha=%d constant=%d\n",dims,fallback,bypass,changed,preserve,constant);
 return !(dims&&fallback&&bypass&&changed&&preserve&&constant);
}
