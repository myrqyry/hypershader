// Real OBS OpenGL GPU test of detail pixel art, alpha and bypass.
#include <obs.h>
#include <graphics/graphics.h>
#include <util/platform.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>
constexpr unsigned W=190,H=126;
using Frame=std::vector<uint8_t>;

Frame fixture() {
 Frame f(W*H*4,0);
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
  auto i=4*(y*W+x);
  f[i]=uint8_t((x*3+y*5)%256); f[i+1]=uint8_t((x*2+y)%256);
  f[i+2]=uint8_t((x+y*3)%256); f[i+3]=x<16?0:(x<24?128:255);
 }
 return f;
}
void setf(gs_effect_t* e,const char* key,float value){
 auto* p=gs_effect_get_param_by_name(e,key); if(p)gs_effect_set_float(p,value);
}
void sizeparam(gs_effect_t* e,const char* key,unsigned w,unsigned h){
 auto* p=gs_effect_get_param_by_name(e,key); if(!p)return;
 vec3 v{};vec3_set(&v,float(w),float(h),float(w)/h);gs_effect_set_vec3(p,&v);
}
void texparam(gs_effect_t* e,const char* key,gs_texture_t* t){
 auto* p=gs_effect_get_param_by_name(e,key);if(p)gs_effect_set_texture(p,t);
}
bool pass(gs_effect_t* e,gs_texrender_t* target,gs_texture_t* input,const char* name,unsigned w,unsigned h,gs_texture_t* outlines,gs_texture_t* reduced,float cell,float mix,float outline,float contrast,float palette){
 if(!gs_texrender_begin(target,w,h))return false;
 gs_projection_push();gs_matrix_push();gs_matrix_identity();
 gs_ortho(0,float(w),0,float(h),-100,100);
 gs_enable_blending(false);
 gs_set_cull_mode(GS_NEITHER);
 texparam(e,"image",input);
 texparam(e,"hs_pass_outline",outlines?outlines:input);
 texparam(e,"hs_pass_reduce",reduced?reduced:input);
 sizeparam(e,"hs_resolution",w,h);sizeparam(e,"hs_graph_output_resolution",W,H);
 sizeparam(e,"hs_pass_outline_resolution",W,H);sizeparam(e,"hs_pass_reduce_resolution",(W+3)/4,(H+3)/4);
 setf(e,"pixel_size",cell);setf(e,"outline_strength",outline);setf(e,"contrast_strength",contrast);
 setf(e,"palette_levels",palette);setf(e,"effect_mix",mix);
 bool drew=false;
 while(gs_effect_loop(e,name)){gs_draw_sprite(input,0,w,h);drew=true;}
 gs_matrix_pop();gs_projection_pop();gs_texrender_end(target);return drew;
}
Frame draw(gs_effect_t* e,gs_texture_t* tex,float cell,float mix,float outline=0.65f,float contrast=0.8f,float palette=0){
 auto* a=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* b=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* out=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
 auto* stage=gs_stagesurface_create(W,H,GS_RGBA);
 Frame f;
 if(a&&b&&out&&stage&&pass(e,a,tex,"Pass_outline",W,H,nullptr,nullptr,cell,mix,outline,contrast,palette)&&
    pass(e,b,tex,"Pass_reduce",(W+3)/4,(H+3)/4,gs_texrender_get_texture(a),nullptr,cell,mix,outline,contrast,palette)&&
    pass(e,out,tex,"Draw",W,H,gs_texrender_get_texture(a),gs_texrender_get_texture(b),cell,mix,outline,contrast,palette)){
  gs_stage_texture(stage,gs_texrender_get_texture(out));uint8_t* ptr=nullptr;uint32_t pitch=0;
  if(gs_stagesurface_map(stage,&ptr,&pitch)){
   f.resize(W*H*4);for(unsigned y=0;y<H;y++)std::memcpy(f.data()+y*W*4,ptr+y*pitch,W*4);
   gs_stagesurface_unmap(stage);
  }
 }
 if(stage)gs_stagesurface_destroy(stage);if(out)gs_texrender_destroy(out);
 if(b)gs_texrender_destroy(b);if(a)gs_texrender_destroy(a);
 return f;
}
int main(int argc,char** argv){
 if(argc!=2||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=W;v.base_height=H;v.output_width=W;v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 1;}
 bool ok=false;obs_enter_graphics();char* err=nullptr;
 auto* e=gs_effect_create_from_file(argv[1],&err);
 if(err){std::cerr<<err<<"\n";bfree(err);}
 if(e){
  auto original=fixture();const uint8_t* data=original.data();
  auto* tex=gs_texture_create(W,H,GS_RGBA,1,&data,0);
  if(tex){
   auto on=draw(e,tex,8,1),off=draw(e,tex,8,0),small=draw(e,tex,4,1);
   auto flat=draw(e,tex,8,1,0),mean=draw(e,tex,8,1,0.65f,0),palette=draw(e,tex,8,1,0.65f,0.8f,4);
   bool sizes=on.size()==original.size()&&off.size()==original.size()&&small.size()==original.size()&&flat.size()==original.size()&&mean.size()==original.size()&&palette.size()==original.size();
   unsigned outline_changed=0,contrast_changed=0,palette_errors=0;
   unsigned alpha_errors=0,bypass_errors=0,block_errors=0,changed=0,size_changed=0;
   if(sizes)for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
    auto i=4*(y*W+x),base=4*((y/8*8)*W+x/8*8);
    alpha_errors+=on[i+3]!=original[i+3];
    for(int c=0;c<4;c++)bypass_errors+=std::abs(int(off[i+c])-int(original[i+c]))>1;
    if(x>=16)for(int c=0;c<3;c++){
     block_errors+=std::abs(int(on[i+c])-int(on[base+c]))>1;
     changed+=std::abs(int(on[i+c])-int(original[i+c]))>4;
     size_changed+=std::abs(int(on[i+c])-int(small[i+c]))>4;
     outline_changed+=std::abs(int(on[i+c])-int(flat[i+c]))>4;
     contrast_changed+=std::abs(int(on[i+c])-int(mean[i+c]))>4;
     palette_errors+=palette[i+c]%85>1 && palette[i+c]%85<84;
    }
   }
   std::cout<<"PIXEL_GPU sizes="<<sizes<<" alpha_errors="<<alpha_errors<<" bypass_errors="<<bypass_errors<<" block_errors="<<block_errors<<" changed="<<changed<<" size_changed="<<size_changed<<"\n";
   std::cout<<"PIXEL_CONTROLS outline_changed="<<outline_changed<<" contrast_changed="<<contrast_changed<<" palette_errors="<<palette_errors<<"\n";
   ok=sizes&&outline_changed>100&&contrast_changed>100&&!palette_errors&&!alpha_errors&&!bypass_errors&&!block_errors&&changed>1000&&size_changed>1000;
   gs_texture_destroy(tex);
  }gs_effect_destroy(e);
 }
 obs_leave_graphics();obs_shutdown();return ok?0:1;
}
