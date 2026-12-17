// Actual libobs effect draws against deterministic, controlled Sight textures.
// Native model/transport qualification is separate from this pixel oracle.
#include <obs.h>
#include <graphics/graphics.h>
#include <graphics/vec3.h>
#include <graphics/vec4.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
constexpr unsigned W=96,H=64;
using Frame=std::vector<uint8_t>;
static gs_texture_t* texture(const Frame& f){const uint8_t*p=f.data();return gs_texture_create(W,H,GS_RGBA,1,&p,GS_DYNAMIC);}
static bool same(const Frame&a,const Frame&b){if(a.size()!=W*H*4||a.size()!=b.size())return false;for(size_t i=0;i<a.size();i++)if(std::abs(int(a[i])-int(b[i]))>1)return false;return true;}
static bool alpha(const Frame&a,const Frame&b){if(a.size()!=W*H*4||a.size()!=b.size())return false;for(size_t i=3;i<a.size();i+=4)if(a[i]!=b[i])return false;return true;}
static int at(const Frame&f,unsigned x,unsigned y,unsigned c){return f.size()==W*H*4?f[4*(y*W+x)+c]:-999;}
static bool pixel(const Frame&a,const Frame&b,unsigned x,unsigned y){for(unsigned c=0;c<4;c++)if(std::abs(at(a,x,y,c)-at(b,x,y,c))>1)return false;return a.size()==W*H*4&&b.size()==a.size();}
int main(int argc,char**argv){
 if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_enter_graphics();gs_set_cull_mode(GS_NEITHER);
 Frame src(W*H*4),depth(src.size()),matte(src.size()),previous(src.size()),history(src.size()),flat(src.size());
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
  auto i=4*(y*W+x);unsigned a=y<8?128:255;
  src[i]=uint8_t((20+x*2)*a/255);src[i+1]=uint8_t((30+y*3)*a/255);src[i+2]=uint8_t(((x/6+y/5)%2?190:30)*a/255);src[i+3]=a;
  depth[i]=x<W/2?64:224;depth[i+3]=255;flat[i]=64;flat[i+3]=255;
  matte[i]=(x>=48&&x<88&&y>=10&&y<56)?255:0;matte[i+3]=255;
  previous[i]=depth[i];previous[i+3]=255;
  history[i]=y<8?60:220;history[i+1]=20;history[i+2]=40;history[i+3]=src[i+3];
 }
 auto* input=texture(src);auto* map=texture(depth);auto* mask=texture(matte);auto* prior=texture(previous);auto* old=texture(history);
 float vec[4*8*8]{};for(int i=0;i<64;i++){vec[4*i]=-6.f/W;vec[4*i+2]=1;}
 const uint8_t* bytes=reinterpret_cast<const uint8_t*>(vec);auto*flow=gs_texture_create(8,8,GS_RGBA32F,1,&bytes,GS_DYNAMIC);
 float stamp[4]={32,2,0,1},prevStamp[4]={32,1,0,1};
 const uint8_t* stampBytes=reinterpret_cast<const uint8_t*>(stamp);
 const uint8_t* prevBytes=reinterpret_cast<const uint8_t*>(prevStamp);
 auto* stampTex=gs_texture_create(1,1,GS_RGBA32F,1,&stampBytes,GS_DYNAMIC);
 auto* prevStampTex=gs_texture_create(1,1,GS_RGBA32F,1,&prevBytes,GS_DYNAMIC);
 auto setStamp=[&](float count,float advance){
  stamp[1]=count;stamp[2]=advance;
  gs_texture_set_image(stampTex,reinterpret_cast<const uint8_t*>(stamp),16,false);
 };
 auto* target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 bool all=input&&map&&mask&&prior&&old&&flow&&target&&stage&&stampTex&&prevStampTex;
 const char* names[]={"depth_dolly","parallax_orbit","spatial_puppet","chromatic_geometry","depth_fracture","depth_stipple","spatial_dissolve","tracking_ink","surface_memory","geometry_trails","point_cloud","subject_choreography","perspective_morph","temporal_sculpture"};
 for(int k=0;k<int(sizeof(names)/sizeof(names[0]));k++){
  std::string path=std::string(argv[1])+"/filter.tessera_"+names[k]+".effect";
  char*err=nullptr;auto*e=gs_effect_create_from_file(path.c_str(),&err);if(err){fprintf(stderr,"%s\n",err);bfree(err);}
  if(!e){printf("TESSERA %s missing_or_compile_failure\n",names[k]);all=false;continue;}
  auto draw=[&](const char*tech="Draw",float present=1,float m=1,float fPresent=1,float mix=1,float amount=1,float step=1,int frame=2,bool clear=false,float time=.6f,float conflict=0,float coverage=1){
   Frame result;gs_texrender_reset(target);if(!gs_texrender_begin(target,W,H))return result;
   gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,float(W),0,float(H),-100,100);gs_blend_state_push();
   struct vec4 clearColor{};gs_clear(GS_CLEAR_COLOR,&clearColor,0,0);
   // Match OBS Draw's straight-to-associated output, leaving graph
   // storage techniques unblended so encoded data stays exact.
   bool output=std::strcmp(tech,"Draw")==0;
   gs_enable_blending(output);
   if(output)gs_blend_function_separate(GS_BLEND_SRCALPHA,GS_BLEND_INVSRCALPHA,GS_BLEND_ONE,GS_BLEND_INVSRCALPHA);
   auto p=[&](const char*n){return gs_effect_get_param_by_name(e,n);};
   auto f=[&](const char*n,float v){if(auto*a=p(n))gs_effect_set_float(a,v);};
   auto t=[&](const char*n,gs_texture_t*v){if(auto*a=p(n))gs_effect_set_texture(a,v);};
   t("image",input);t("hs_sight_depth",map);t("hs_segmentation",mask);t("hs_sight_flow",flow);
   t("hs_pass_older_previous",prior);t("hs_pass_older",old);t("hs_pass_sample_previous",old);t("hs_pass_sample",old);t("hs_pass_stamp_previous",prevStampTex);t("hs_pass_stamp",stampTex);t("hs_buffer_a_previous",prior);t("hs_buffer_a",map);t("hs_buffer_b_previous",old);t("hs_buffer_b",old);
   f("hs_sight_depth_present",present);f("hs_sight_matte_present",m);f("hs_sight_flow_present",fPresent);
   f("hs_sight_flow_step",step);f("hs_sight_flow_coverage",coverage);f("hs_sight_content_conflict",conflict);f("hs_sight_flow_interval",.033f);
   f("effect_mix",mix);f("amount",amount);f("hs_time",time);f("edge_tolerance",.08f);
   f("camera_x",amount);f("camera_y",0);f("point_radius",.4f);f("progress",amount);f("start_x",-1);f("end_x",1);f("start_y",0);f("end_y",0);f("spacing",.2f);f("layer_offset",1);f("layer_opacity",.8f);f("seed",3);f("depth_pivot",0);f("direction",0);f("cell_size",12);f("angle",25);f("radius",.6f);
   f("pivot_x",.7f);f("pivot_y",.5f);f("ink_density",.8f);f("offset_x",12);f("offset_y",4);f("scale",1.1f);f("retention",.5f);f("hs_delta_time",.1f);
   if(auto*a=p("smooth_path"))gs_effect_set_bool(a,false);
   if(auto*a=p("clear_history"))gs_effect_set_bool(a,clear);
   if(auto*a=p("hs_graph_frame"))gs_effect_set_int(a,frame);
   struct vec3 size;vec3_set(&size,W,H,float(W)/H);if(auto*a=p("hs_resolution"))gs_effect_set_vec3(a,&size);
   while(gs_effect_loop(e,tech))gs_draw_sprite(input,0,W,H);
   gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);
   gs_stage_texture(stage,gs_texrender_get_texture(target));uint8_t*ptr=nullptr;uint32_t pitch=0;
   if(gs_stagesurface_map(stage,&ptr,&pitch)){if(pitch>=W*4){result.resize(src.size());for(unsigned y=0;y<H;y++)memcpy(result.data()+y*W*4,ptr+y*pitch,W*4);}gs_stagesurface_unmap(stage);}return result;
  };
  const bool temporal=k>=7&&k<=9;
  auto a=draw();bool live=a.size()==src.size()&&!same(a,src);
  bool absent=same(draw("Draw",0),src),dry=same(draw("Draw",1,1,1,0),src);
  bool safe=k==6||k>=10?(a.size()==src.size()&&at(a,0,0,3)<=at(src,0,0,3)):alpha(a,src);
  bool specialized=true;
  if(k==0||k==1||k==4){specialized=!same(draw("Draw",1,1,1,1,-1),a)&&pixel(a,src,47,32);}
  if(k==2){specialized=same(draw("Draw",1,0),src)&&pixel(a,src,20,32)&&!pixel(a,src,70,32);}
  if(k==3){specialized=at(a,75,32,2)>at(a,20,32,2)&&at(a,75,32,0)>at(a,20,32,0);}
  if(k==5){specialized=!same(draw("Draw",1,1,1,1,.2f),a);}
  if(k==6){auto gone=draw("Draw",1,1,1,1,0);specialized=same(gone,src)&&at(a,70,32,3)<at(src,70,32,3);}
  if(k==10){
   auto centered=draw("Draw",1,1,1,1,0);
   auto reverse=draw("Draw",1,1,1,1,-1);
   specialized=centered.size()==src.size()&&!same(centered,a)&&!same(reverse,a)&&
      at(centered,17,17,3)>100&&at(centered,0,0,3)<10;
   // At x37.5 the two displaced adjacent grid points overlap. The
   // nearer (right) point must win; removing it reveals the far point.
   auto overlap=draw("Draw",1,1,1,1,-1.25f);
   Frame hidden=src;
   for(unsigned y=0;y<H;y++)for(unsigned x=W/2;x<W;x++)
    for(unsigned c=0;c<4;c++)hidden[4*(y*W+x)+c]=0;
   gs_texture_set_image(input,hidden.data(),W*4,false);
   auto revealed=draw("Draw",1,1,1,1,-1.25f);
   gs_texture_set_image(input,src.data(),W*4,false);
   bool occlusion=at(overlap,37,29,3)>200&&at(revealed,37,29,3)>200&&
    at(overlap,37,29,0)>at(revealed,37,29,0)+18;
   printf("TESSERA_OCCLUSION near=%d far=%d near_alpha=%d far_alpha=%d pass=%d\n",
     at(overlap,37,29,0),at(revealed,37,29,0),at(overlap,37,29,3),at(revealed,37,29,3),occlusion);
   specialized&=occlusion;

  }
  if(k==11){
   auto noMask=draw("Draw",1,0);
   // Whole matte moves, leaving a transparent background instead of inventing a clean plate.
   specialized=same(noMask,src)&&at(a,20,32,3)<2&&at(a,71,32,3)>200;
  }
  if(k==12){
   auto start=draw("Draw",1,1,1,1,0),middle=draw("Draw",1,1,1,1,.5f);
   specialized=start.size()==src.size()&&!same(start,a)&&!same(start,middle)&&!same(middle,a);
  }
  if(k==13){
   auto fresh=draw("Pass_sample",1,1,1,1,1,1,0);
   auto retained=draw("Pass_sample",1,1,1,1,1,1,2);
   auto invalid=draw("Pass_sample",0,1,1,1,1,1,2);
   specialized=fresh.size()==src.size()&&retained.size()==src.size()&&invalid.size()==src.size()&&
     at(fresh,70,32,3)>0&&at(invalid,70,32,3)==0&&at(retained,70,32,0)==at(history,70,32,0);
   auto heldClock=draw("Pass_stamp",1,1,1,1,1,1,2,false,.55f);
   auto nextClock=draw("Pass_stamp",1,1,1,1,1,1,2,false,.8f);
   auto resetClock=draw("Pass_stamp",0);
   bool clock=at(heldClock,0,0,2)==0&&at(nextClock,0,0,2)==255&&at(resetClock,0,0,3)==0;
   auto heldOlder=draw("Pass_older");
   setStamp(2,1);
   auto newCapture=draw("Pass_sample");
   auto shiftedOlder=draw("Pass_older");
   setStamp(1,1);
   auto emptyOlder=draw("Pass_older");
   setStamp(2,0);
   bool rotate=pixel(heldOlder,previous,70,32)&&pixel(shiftedOlder,history,70,32)&&
      at(newCapture,70,32,0)==at(src,70,32,0)&&at(newCapture,70,32,3)>200&&
      at(emptyOlder,70,32,3)==0;
   printf("TESSERA_SCULPTURE_CLOCK clock=%d rotate=%d held=%d shifted=%d fresh=%d empty=%d\n",
    clock,rotate,at(heldOlder,70,32,0),at(shiftedOlder,70,32,0),at(newCapture,70,32,0),at(emptyOlder,70,32,3));
   specialized&=clock&&rotate;

  }
  if(temporal){
   auto h=draw("BufferB"),still=draw("BufferB",1,1,1,1,1,0);
   auto invalid=draw("Draw",1,1,0);
   // Previous depth mismatch must suppress carried history. New history may be seeded.
   gs_texture_set_image(prior,flat.data(),W*4,false);
   auto mismatch=draw("BufferB");auto first=draw("BufferB",1,1,1,1,1,1,0);
   gs_texture_set_image(prior,previous.data(),W*4,false);
   auto clear=draw("BufferB",1,1,1,1,1,1,2,true);
   specialized=same(invalid,src)&&h.size()==src.size()&&first.size()==src.size()&&
    pixel(mismatch,first,72,32)&&(k==7?at(clear,72,32,0)==0:pixel(clear,first,72,32))&&!pixel(h,first,72,32)&&
    still.size()==h.size()&&same(draw("Draw",1,1,1,1,1,1,2,true),src);
   // Contradictory certified content or insufficient coverage must not retain history.
   auto contradicted=draw("Draw",1,1,1,1,1,1,2,false,.6f,1);
   auto sparse=draw("Draw",1,1,1,1,1,1,2,false,.6f,0,.1f);
   specialized &= same(contradicted,src)&&same(sparse,src);
   // A localized previous mark distinguishes a repeated render from one new flow step.
   Frame stripe=history;
   for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
    auto i=4*(y*W+x);stripe[i]=x>=60&&x<64?240:0;stripe[i+1]=stripe[i+2]=0;
   }
   gs_texture_set_image(old,stripe.data(),W*4,false);
   auto moved=draw("BufferB"),repeated=draw("BufferB",1,1,1,1,1,0);
   specialized &= at(moved,68,32,0)>at(repeated,68,32,0)+20&&at(repeated,62,32,0)>at(moved,62,32,0)+20;
   // A foreground edge moved 6 px right. The old sample coordinate
   // is now background, but is foreground in the matching old depth map.
   Frame movedDepth=depth,oldDepth=previous,blockedDepth=depth;
   for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
    auto idx=4*(y*W+x);
    movedDepth[idx]=x>=66?224:64;
    oldDepth[idx]=(x>=60&&x!=65&&x!=66)?224:64;
    blockedDepth[idx]=(x>=66&&x!=66)?224:64;
   }
   gs_texture_set_image(map,movedDepth.data(),W*4,false);
   Frame prevEdge=previous;
   for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++)prevEdge[4*(y*W+x)]=x>=60?224:64;
   gs_texture_set_image(prior,prevEdge.data(),W*4,false);
   auto following=draw("BufferB");
   gs_texture_set_image(prior,oldDepth.data(),W*4,false);
   gs_texture_set_image(map,blockedDepth.data(),W*4,false);
   auto blocked=draw("BufferB");
   bool disocclusion=at(following,68,32,0)>at(blocked,68,32,0)+20;
   std::printf("TESSERA_DISOCCLUSION %s history=%d blocked=%d PASS=%d\n",names[k],
      at(following,68,32,0),at(blocked,68,32,0),disocclusion);
   specialized&=disocclusion;
   gs_texture_set_image(prior,previous.data(),W*4,false);
   gs_texture_set_image(map,depth.data(),W*4,false);
   gs_texture_set_image(old,history.data(),W*4,false);
  }
  bool pass=live&&absent&&dry&&safe&&specialized;
  printf("TESSERA %s live=%d absent=%d dry=%d alpha=%d specialized=%d PASS=%d\n",names[k],live,absent,dry,safe,specialized,pass);all&=pass;
  gs_effect_destroy(e);
 }
 gs_stagesurface_destroy(stage);gs_texrender_destroy(target);gs_texture_destroy(stampTex);gs_texture_destroy(prevStampTex);gs_texture_destroy(flow);gs_texture_destroy(old);gs_texture_destroy(prior);gs_texture_destroy(mask);gs_texture_destroy(map);gs_texture_destroy(input);obs_leave_graphics();obs_shutdown();return all?0:1;
}
