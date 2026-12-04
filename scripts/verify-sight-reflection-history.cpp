// Controlled actual libobs resolve technique, with synthetic flow and hit metadata.
#include <obs.h>
#include <graphics/graphics.h>
#include <vector>
#include <cstdio>
#include <cmath>
#include <cstring>
constexpr unsigned W=64,H=48;
using F=std::vector<float>;
using Bytes=std::vector<uint8_t>;
static gs_texture_t* tex(const F& f,unsigned w=W,unsigned h=H){
 const uint8_t* p=reinterpret_cast<const uint8_t*>(f.data());
 return gs_texture_create(w,h,GS_RGBA32F,1,&p,GS_DYNAMIC);
}
int main(int argc,char**argv){
 if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 3;}
 obs_enter_graphics();gs_set_cull_mode(GS_NEITHER);
 char*err=nullptr;auto* e=gs_effect_create_from_file(argv[1],&err);
 if(err){fprintf(stderr,"%s\n",err);bfree(err);}
 if(!e){obs_leave_graphics();obs_shutdown();return 4;}
 F image(W*H*4),hit(W*H*4),oldhit(W*H*4),oldcolor(W*H*4),flow(32*18*4);
 auto index=[](unsigned x,unsigned y){return 4*(y*W+x);};
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
  auto i=index(x,y);
  image[i]=.5f;image[i+1]=.4f;image[i+2]=.3f;image[i+3]=1;
  hit[i]=(40.5f)/W;hit[i+1]=(y+.5f)/H;hit[i+2]=.4f;hit[i+3]=1;
  oldhit[i]=(36.5f)/W;oldhit[i+1]=(y+.5f)/H;oldhit[i+2]=.4f;oldhit[i+3]=1;
  oldcolor[i]=x<20?.56f:.5f;oldcolor[i+1]=.4f;oldcolor[i+2]=.3f;oldcolor[i+3]=1;
 }
 for(unsigned i=0;i<32*18;++i){flow[4*i]=-4.f/W;flow[4*i+2]=1;}
 auto* src=tex(image);auto* cur=tex(hit);auto* prev=tex(oldhit);auto* hist=tex(oldcolor);auto* motion=tex(flow,32,18);
 auto* dst=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 auto draw=[&](int frame=1,float step=1,float present=1,float strength=1,float coverage=1,bool clear=false,float temporal=.8f,float content_conflict=0.f){
  Bytes result;
  if(!src||!cur||!prev||!hist||!motion||!dst||!stage)return result;
  gs_texrender_reset(dst);if(!gs_texrender_begin(dst,W,H))return result;
  gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,float(W),0,float(H),-100,100);
  gs_blend_state_push();gs_enable_blending(false);
  auto p=[&](const char*n){return gs_effect_get_param_by_name(e,n);};
  auto t=[&](const char*n,gs_texture_t*v){if(auto*q=p(n))gs_effect_set_texture(q,v);};
  auto f=[&](const char*n,float v){if(auto*q=p(n))gs_effect_set_float(q,v);};
  t("image",src);t("hs_pass_hits",cur);t("hs_pass_hits_previous",prev);t("hs_pass_resolve_previous",hist);t("hs_sight_flow",motion);
  struct vec3 size;vec3_set(&size,W,H,float(W)/H);if(auto*q=p("hs_resolution"))gs_effect_set_vec3(q,&size);
  if(auto*q=p("hs_graph_frame"))gs_effect_set_int(q,frame);
  if(auto*q=p("debug_view"))gs_effect_set_int(q,0);
  if(auto*q=p("reflection_quality"))gs_effect_set_int(q,0);
  if(auto*q=p("clear_history"))gs_effect_set_bool(q,clear);
  f("hs_sight_content_conflict",content_conflict);f("hs_sight_flow_linked_step",step);f("hs_sight_flow_present",present);f("hs_sight_flow_coverage",coverage);
  f("reflection_strength",strength);f("temporal_strength",temporal);f("hs_sight_depth_present",1);f("effect_mix",1);
  while(gs_effect_loop(e,"Pass_resolve"))gs_draw_sprite(src,0,W,H);
  gs_blend_state_pop();gs_matrix_pop();gs_projection_pop();gs_texrender_end(dst);
  gs_stage_texture(stage,gs_texrender_get_texture(dst));
  uint8_t* data=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&data,&pitch)){if(pitch>=W*4){result.resize(W*H*4);for(unsigned y=0;y<H;++y)memcpy(result.data()+y*W*4,data+y*pitch,W*4);}gs_stagesurface_unmap(stage);}
  return result;
 };
 auto upload=[](gs_texture_t* t,const F& f,unsigned width=W){gs_texture_set_image(t,reinterpret_cast<const uint8_t*>(f.data()),width*16,false);};
 auto red=[&](const Bytes& f,unsigned x=22){return f.size()==W*H*4?int(f[index(x,24)]):-999;};
 auto fresh=draw(0),valid=draw();
 bool attached=red(valid)>red(fresh)+5&&red(valid,28)==red(fresh,28);
 bool certified_conflict=draw(1,1,1,1,1,false,.8f,1)==fresh;
 bool conflict_recovery=draw()==valid;
 printf("SIGHT_REFLECTION_CONTENT conflict=%d recovered=%d\n",certified_conflict,conflict_recovery);
 bool reset=draw(1,0)==fresh&&draw(1,1,0)==fresh&&draw(1,1,1,1,.1f)==fresh&&draw(1,1,1,1,1,true)==fresh&&draw(1,1,1,1,1,false,0)==fresh;
 F modified=oldhit;for(size_t i=0;i<modified.size();i+=4)modified[i+2]=.8f;upload(prev,modified);
 bool depth=draw()==fresh;
 modified=oldhit;for(size_t i=0;i<modified.size();i+=4)modified[i]=.1f;upload(prev,modified);
 bool donor=draw()==fresh;upload(prev,oldhit);
 F low=flow;for(size_t i=0;i<low.size();i+=4)low[i+2]=.1f;upload(motion,low,32);
 bool weak=draw()==fresh;upload(motion,flow,32);
 F changed=oldcolor;for(size_t i=0;i<changed.size();i+=4)changed[i]=.95f;upload(hist,changed);
 bool color=draw()==fresh;upload(hist,oldcolor);
 // A moderately different history colour is clamped, not trusted in full.
 F clamped=oldcolor;for(size_t i=0;i<clamped.size();i+=4)clamped[i]=.62f;upload(hist,clamped);
 bool bounded=std::abs(red(draw())-red(valid))<=1;upload(hist,oldcolor);
 // Receiver motion and donor motion need not be the same.
 F independent=flow;
 for(unsigned y=0;y<18;++y)for(unsigned x=16;x<32;++x)independent[4*(y*32+x)]=-8.f/W;
 upload(motion,independent,32);
 bool donor_motion_reject=draw()==fresh;
 modified=oldhit;for(size_t i=0;i<modified.size();i+=4)modified[i]=32.5f/W;upload(prev,modified);
 bool donor_motion_accept=draw()==valid;
 upload(prev,oldhit);upload(motion,flow,32);
 bool separate_motion=donor_motion_reject&&donor_motion_accept;
 printf("SIGHT_REFLECTION_HISTORY_BOUNDS clamp=%d separate_motion=%d\n",bounded,separate_motion);

 F out=flow;for(size_t i=0;i<out.size();i+=4)out[i]=-1.f;upload(motion,out,32);
 bool outside=draw()==fresh;upload(motion,flow,32);
 modified=oldhit;for(size_t i=0;i<modified.size();i+=4)modified[i+3]=0;upload(prev,modified);
 bool no_old_hit=draw()==fresh;upload(prev,oldhit);
 F transparent=image;for(size_t i=0;i<transparent.size();i+=4)transparent[i+3]=0;upload(src,transparent);
 auto no_donor=draw();bool transparent_donor=no_donor.size()==W*H*4&&no_donor[index(22,24)+3]==0&&red(no_donor)==0;
 upload(src,image);
 printf("SIGHT_REFLECTION_HISTORY_EXTRA outside=%d no_old_hit=%d transparent=%d\n",outside,no_old_hit,transparent_donor);
 modified=hit;for(size_t i=0;i<modified.size();i+=4)modified[i+3]=0;upload(cur,modified);
 auto miss=draw();bool missing=miss.size()==W*H*4&&miss[index(22,24)+3]==0&&red(miss)==0;
 printf("SIGHT_REFLECTION_HISTORY attached=%d resets=%d depth=%d donor=%d weak=%d color=%d missing=%d fresh=%d valid=%d\n",attached,reset,depth,donor,weak,color,missing,red(fresh),red(valid));
 gs_stagesurface_destroy(stage);gs_texrender_destroy(dst);
 for(auto* t:{src,cur,prev,hist,motion})if(t)gs_texture_destroy(t);
 gs_effect_destroy(e);obs_leave_graphics();obs_shutdown();
 return !(certified_conflict&&conflict_recovery&&attached&&reset&&depth&&donor&&weak&&color&&missing&&outside&&no_old_hit&&transparent_donor&&bounded&&separate_motion);
}
