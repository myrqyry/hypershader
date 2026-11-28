#include <obs.h>
#include <util/bmem.h>
#include "interop/sight_surface_gpu.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"surface GPU line %d: %s\n",__LINE__,#x);ok=false;goto done;}}while(0)
int main(int argc,char **argv){
 if(argc!=2||!obs_startup("en-US",NULL,NULL))return 2;
 struct obs_video_info vi={0};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
 vi.base_width=vi.output_width=64;vi.base_height=vi.output_height=48;vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 3;
 obs_enter_graphics();
 struct hs_sight_surface cpu={0};struct hs_surface_gpu gpu={0};
 struct hs_surface_depth depth={0};sight_flow_v1 f={0};
 gs_texture_t *flow=gs_texture_create(SIGHT_FLOW_WIDTH,SIGHT_FLOW_HEIGHT,GS_RGBA32F,1,NULL,GS_DYNAMIC);
 gs_stagesurf_t *stage=gs_stagesurface_create(SIGHT_FLOW_WIDTH,SIGHT_FLOW_HEIGHT,GS_RGBA32F);
 bool ok=true;float max_error=0;unsigned steps=0;uint64_t seq=10;
 CHECK(flow&&stage);
 for(unsigned step=0;step<24;step++){
  uint64_t pred=step?seq:0;seq+=step==8?3:1;
  f.sequence=seq;f.source_width=step>=17?1280:640;f.source_height=360;
  if(step==8)pred=seq-1;
  for(unsigned i=0;i<SIGHT_FLOW_CELLS;i++){
   unsigned x=i%SIGHT_FLOW_WIDTH,y=i/SIGHT_FLOW_WIDTH;
   f.cells[i]=(sight_flow_cell_v1){step%3==0?-.03125f:.018f,step%2?.013f:-.009f,
      step==11?0.f:((x+y+step)%9==0?.12f:((x+y)%5==0?.5f:1.f)),0};
  }
  uint8_t pixels[SIGHT_FLOW_CELLS];
  for(unsigned i=0;i<SIGHT_FLOW_CELLS;i++)pixels[i]=(i%SIGHT_FLOW_WIDTH>=16+(step%3))?220:40;
  hs_surface_depth_set(&depth,pixels,SIGHT_FLOW_WIDTH,SIGHT_FLOW_HEIGHT,f.source_width,f.source_height,100+step/2);
  const struct hs_surface_depth *d=step==14?NULL:&depth;
  gs_texture_set_image(flow,(const uint8_t*)f.cells,SIGHT_FLOW_WIDTH*16,false);
  CHECK(hs_surface_update_depth(&cpu,&f,pred,d));
  CHECK(hs_surface_gpu_update(&gpu,argv[1],flow,&f,pred,d));
  gs_texture_t *out=hs_surface_gpu_texture(&gpu);CHECK(out);
  CHECK(hs_surface_gpu_update(&gpu,argv[1],flow,&f,pred,d)&&out==hs_surface_gpu_texture(&gpu));
  gs_stage_texture(stage,out);
  uint8_t *mapped=NULL;uint32_t pitch=0;
  CHECK(gs_stagesurface_map(stage,&mapped,&pitch));
  bool matched=true;
  for(unsigned y=0;y<SIGHT_FLOW_HEIGHT;y++)for(unsigned x=0;x<SIGHT_FLOW_WIDTH;x++){
   float actual[4];memcpy(actual,mapped+y*pitch+x*16,16);
   const sight_flow_cell_v1 *ref=&cpu.field[y*SIGHT_FLOW_WIDTH+x];
   const float expected[]={ref->dx,ref->dy,ref->confidence,0};
   for(unsigned k=0;k<4;k++){float err=fabsf(actual[k]-expected[k]);if(!isfinite(err)||err>2e-5f)matched=false;if(err>max_error)max_error=err;}
  }
  gs_stagesurface_unmap(stage);
  CHECK(matched);steps++;
 }
 hs_surface_gpu_reset(&gpu);CHECK(!hs_surface_gpu_texture(&gpu));
 CHECK(hs_surface_gpu_update(&gpu,argv[1],flow,&f,seq-1,NULL));
 done:
 hs_surface_gpu_free(&gpu);if(stage)gs_stagesurface_destroy(stage);if(flow)gs_texture_destroy(flow);
 obs_leave_graphics();obs_shutdown();
 printf("SURFACE_GPU_PARITY steps=%u max_error=%.8f PASS=%d\n",steps,max_error,ok);return !ok;
}
