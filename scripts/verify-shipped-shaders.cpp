#include <regex>
#include <fstream>
#include <array>
#include <cmath>
#include <util/platform.h>
// Audit every shipped effect through the real loader and its advertised OBS lane.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <vector>
#include <algorithm>
#include <chrono>
#include <thread>
#include <mutex>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "shader/shader_display_name.h"
namespace fs=std::filesystem;
using namespace std::chrono_literals;
#ifndef HS_TEST_WIDTH
#define HS_TEST_WIDTH 160
#define HS_TEST_HEIGHT 96
#endif
constexpr unsigned W=HS_TEST_WIDTH,H=HS_TEST_HEIGHT;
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
static const char* pcmName(void*){return "Spatial PCM";}
static void* pcmCreate(obs_data_t*,obs_source_t*){return new int(1);}
static void pcmDestroy(void*p){delete static_cast<int*>(p);}
struct Fixture{gs_texture_t* texture=nullptr;};
static const char* fixtureName(void*){return "Audit video";}
static unsigned width(void*){return W;}static unsigned height(void*){return H;}
static void* create(obs_data_t*settings,obs_source_t*){
 auto*f=new Fixture;
 Frame frame(W*H*4);
 for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
 auto i=(y*W+x)*4;frame[i]=uint8_t(x*255/(W-1));frame[i+1]=uint8_t(y*255/(H-1));frame[i+2]=((x/13+y/11)%2)*200+20;frame[i+3]=255;}
 // Synthetic optical fixture, used only for shader-library stills.
 if(obs_data_get_bool(settings,"optical_preview_fixture")){
  const float lights[][6]={{.14f,.33f,3.6f,1.f,.77f,.43f},{.28f,.65f,5.f,.97f,.93f,.82f},
   {.42f,.24f,2.1f,.75f,.9f,1.f},{.54f,.48f,6.5f,1.f,.95f,.72f},
   {.70f,.70f,2.7f,1.f,.75f,.5f},{.82f,.34f,4.5f,.75f,.94f,1.f},
   {.91f,.62f,2.2f,1.f,.88f,.68f}};
  const float scale=float(H)/192.f;
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   const float u=float(x)/W,v=float(y)/H;
   const float shade=std::max(0.f,1.f-2.f*((u-.52f)*(u-.52f)+(v-.54f)*(v-.54f)));
   float rgb[3]={4.f+12.f*shade,7.f+9.f*shade,13.f+14.f*shade};
   for(const auto& l:lights){
    const float dx=float(x)-l[0]*W,dy=float(y)-l[1]*H;
    const float distance=std::sqrt(dx*dx+dy*dy);
    const float core=std::clamp((l[2]*scale-distance)/std::max(scale,.5f)+.5f,0.f,1.f);
    for(int c=0;c<3;c++)rgb[c]+=core*250.f*l[c+3];
   }
   const auto i=4*(y*W+x);
   for(int c=0;c<3;c++)frame[i+c]=uint8_t(std::clamp(rgb[c],0.f,255.f));
   frame[i+3]=255;
  }
 }
 if(obs_data_get_bool(settings,"alpha_fixture")){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){auto i=(y*W+x)*4;frame[i]=frame[i+1]=frame[i+2]=0;frame[i+3]=x<W/3?0:x<2*W/3?128:255;}
 }
 if(obs_data_get_bool(settings,"lookdev_edge_fixture")){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   auto i=(y*W+x)*4;
   const unsigned value=x<W/2?12:250;
   frame[i]=frame[i+1]=frame[i+2]=value;frame[i+3]=255;
  }
 }
 if(obs_data_get_bool(settings,"cel_soft_edges")){
  const uint8_t profile[]={24,24,45,103,187,228,228,187,103,45};
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   const auto i=(y*W+x)*4;
   frame[i]=frame[i+1]=frame[i+2]=profile[x%10];frame[i+3]=255;
  }
 }
 if(obs_data_get_bool(settings,"solid_fixture")){for(size_t i=0;i<frame.size();i+=4){frame[i]=230;frame[i+1]=20;frame[i+2]=90;frame[i+3]=255;}}
 if(obs_data_get_bool(settings,"pattern_fixture")){
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
   size_t i=(y*W+x)*4; unsigned zone=x*4/W; unsigned a=y<H/2?255:128;
   for(unsigned c=0;c<3;c++)frame[i+c]=zone==3?127:zone==c?255:0;
   if(zone==0&&y<H/8)frame[i]=224;
   if(zone==0&&y>=H/8&&y<H/4)frame[i]=128;
   frame[i+3]=a;
  }
 }
 int spatialColor=obs_data_get_int(settings,"spatial_color");
 if(spatialColor>=1&&spatialColor<=3){
  const int colors[3][3]={{230,20,90},{20,220,70},{50,70,240}};
  for(size_t i=0;i<frame.size();i+=4){for(int c=0;c<3;c++)frame[i+c]=colors[spatialColor-1][c];frame[i+3]=255;}
 }
 if(obs_data_get_bool(settings,"premul_fixture")){for(size_t i=0;i<frame.size();i+=4){frame[i]=115;frame[i+1]=10;frame[i+2]=45;frame[i+3]=128;}}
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
#include "anime4k-reference-weights.h"
// Independent scalar convolution, clamped texel boundaries and GLSL column ordering.
static bool animeReference(const Frame& src,const Frame& actual,const AnimeLayer* layers){
 if(src.size()!=W*H*4||actual.size()!=src.size())return false;
 std::vector<double> prev(src.size()),next(src.size());
 for(size_t i=0;i<src.size();++i)prev[i]=src[i]/255.;
 for(int layer=0;layer<4;++layer){
  const auto& l=layers[layer];
  for(int y=0;y<int(H);++y)for(int x=0;x<int(W);++x){
   size_t dst=(y*W+x)*4;
   for(int c=0;c<4;++c){
    double v=l.bias[c];
    for(int j=0;j<l.count;++j){
     const auto&t=l.terms[j];size_t i=(std::clamp(y+t.y,0,int(H)-1)*W+std::clamp(x+t.x,0,int(W)-1))*4;
     for(int k=0;k<4;++k){
      double z=prev[i+k];if(layer)z=std::max(t.sign?-z:z,0.);
      v+=t.weights[k*4+c]*z;
     }
    }
    next[dst+c]=v;
   }
  }
  prev.swap(next);
 }
 double sum=0;int worst=0;size_t changed=0;
 for(size_t i=0;i<src.size();++i){
  int target=i%4==3?src[i]:int(std::lround(std::clamp(src[i]/255.+prev[i],0.,1.)*255));
  int delta=std::abs(target-int(actual[i]));sum+=delta;worst=std::max(worst,delta);changed+=src[i]!=actual[i];
 }
 std::cout<<"ANIME4K_REFERENCE mae="<<sum/src.size()<<" max="<<worst<<" changed="<<changed<<std::endl;
 return worst<=2&&sum/src.size()<.3&&changed>0;
}
// Explicit shipped contract, independent of the metadata scanner. Updating the
// catalog requires an intentional role/input/fallback expectation here.
struct Contract {const char* file; bool source,audio,sight; const char* slots; bool absentPass, absentTransparent;};
static const Contract contracts[] = {
 {"gen_bipolar_tracking_horizon.effect",1,1,0,"0000",0,0},
 {"gen_seven_channel_carrier.effect",1,1,0,"0000",0,0},
 {"filter.magnetic_tail_advection.effect",0,1,0,"0000",0,0},
 {"filter.tri_phase_carrier_demodulator.effect",0,1,0,"0000",0,0},
 {"audio_demo.effect",1,1,0,"0000",0,0},
 {"filter.afterimage_press.effect",0,1,0,"0000",0,0},
 {"filter.temporal_ghosts.effect",0,0,1,"0000",0,0},
 {"filter.baked_etched_glass.effect",0,0,0,"0000",0,0},
 {"filter.contact_filaments.effect",0,1,1,"0000",1,0},
 {"filter.crowd_glow.effect",0,0,0,"0000",1,0},
 {"filter.boiling_ink.effect",0,0,0,"0000",0,0},
 {"filter.channel_shuffle.effect",0,0,0,"0000",0,0},
 {"filter.reference_finish.effect",0,0,0,"1100",1,0},
 {"filter.anime4k_restore.effect",0,0,0,"0000",0,0},
 {"filter.anime4k_soft.effect",0,0,0,"0000",0,0},
 {"filter.type_video_fill.effect",0,0,0,"1000",1,0},
 {"source.taiko_resonance.effect",1,0,0,"0000",0,0},
 {"source.foundry_extrema.effect",1,0,0,"0000",0,0},
 {"source.numo_voxel.effect",1,0,0,"0000",0,0},
 {"source.numo_portal.effect",1,0,0,"0000",0,0},
 {"source.numo_braid.effect",1,0,0,"0000",0,0},
 {"filter.numo_relief.effect",0,0,0,"0000",0,0},
 {"filter.numo_bitplane.effect",0,0,0,"0000",0,0},
 {"filter.numo_horizon.effect",0,0,0,"0000",0,0},
 {"source.cel_polarity.effect",1,0,0,"0000",0,0},
 {"source.cel_cascade.effect",1,0,0,"0000",0,0},
 {"source.cel_tapestry.effect",1,0,0,"0000",0,0},
 {"filter.cel_residual.effect",0,0,0,"0000",0,0},
 {"filter.cel_ink.effect",0,0,0,"0000",0,0},
 {"filter.cel_tensor_flow.effect",0,0,0,"0000",0,0},
 {"source.latent_mosaic.effect",1,0,0,"0000",0,0},
 {"source.latent_manifold.effect",1,0,0,"0000",0,0},
 {"source.latent_lattice.effect",1,0,0,"0000",0,0},
 {"filter.latent_batchnorm.effect",0,0,0,"0000",0,0},
 {"filter.latent_skip_bridge.effect",0,0,0,"0000",0,0},
 {"filter.latent_critic.effect",0,0,0,"0000",0,0},
 {"source.stratos_orbital_limb.effect",1,0,0,"0000",0,0},
 {"source.stratos_interferometer.effect",1,0,0,"0000",0,0},
 {"source.stratos_baroclinic.effect",1,0,0,"0000",0,0},
 {"filter.stratos_crepuscular.effect",0,0,0,"0000",0,0},
 {"filter.stratos_phase_tensor.effect",0,0,0,"0000",0,0},
 {"filter.stratos_altimeter.effect",0,0,0,"0000",0,0},
 {"source.lookdev_splat_bokeh.effect",1,0,0,"0000",0,0},
 {"source.lookdev_cleave.effect",1,0,0,"0000",0,0},
 {"source.lookdev_boids.effect",1,0,0,"0000",0,0},
 {"filter.lookdev_splat_reprojection.effect",0,0,0,"0000",0,0},
 {"filter.lookdev_collider_inspect.effect",0,0,0,"0000",0,0},
 {"filter.lookdev_kinetic_bloom.effect",0,0,0,"0000",0,0},
 {"source.foundry_dyadic.effect",1,0,0,"0000",0,0},
 {"source.precision_mandelbrot.effect",1,0,0,"0000",0,0},
 {"source.foundry_masters.effect",1,0,0,"0000",0,0},
 {"filter.foundry_isocontour.effect",0,0,0,"0000",0,0},
 {"filter.foundry_harmonizer.effect",0,0,0,"0000",0,0},
 {"filter.foundry_lithograph.effect",0,0,0,"0000",0,0},
 {"source.taiko_caustics.effect",1,0,0,"0000",0,0},
 {"source.taiko_bus_lattice.effect",1,0,0,"0000",0,0},
 {"filter.taiko_rgb565.effect",0,0,0,"0000",0,0},
 {"filter.taiko_tensor_warp.effect",0,0,0,"0000",0,0},
 {"filter.taiko_touch_relief.effect",0,0,0,"0000",0,0},
 {"filter.layered_material_sphere.effect",0,0,0,"0000",0,0},
 {"source.aurelia_aurora.effect",1,0,0,"0000",0,0},
 {"source.aurelia_cloudscape.effect",1,0,0,"0000",0,0},
 {"source.aurelia_eclipse.effect",1,0,0,"0000",0,0},
 {"source.aurelia_horizon.effect",1,0,0,"0000",0,0},
 {"source.aurelia_nebula.effect",1,0,0,"0000",0,0},
 {"filter.tessera_chromatic_geometry.effect",0,0,1,"0000",1,0},
 {"filter.tessera_depth_dolly.effect",0,0,1,"0000",1,0},
 {"filter.tessera_depth_fracture.effect",0,0,1,"0000",1,0},
 {"filter.tessera_depth_stipple.effect",0,0,1,"0000",1,0},
 {"filter.tessera_geometry_trails.effect",0,0,1,"0000",1,0},
 {"filter.tessera_parallax_orbit.effect",0,0,1,"0000",1,0},
 {"filter.tessera_spatial_dissolve.effect",0,0,1,"0000",1,0},
 {"filter.tessera_spatial_puppet.effect",0,0,1,"0000",1,0},
 {"filter.tessera_surface_memory.effect",0,0,1,"0000",1,0},
 {"filter.tessera_tracking_ink.effect",0,0,1,"0000",1,0},
 {"filter.tessera_point_cloud.effect",0,0,1,"0000",1,0},
 {"filter.tessera_subject_choreography.effect",0,0,1,"0000",1,0},
 {"filter.tessera_perspective_morph.effect",0,0,1,"0000",1,0},
 {"filter.tessera_temporal_sculpture.effect",0,0,1,"0000",1,0},
 {"filter.hue_correct.effect",0,0,0,"0000",0,0},
 {"filter.hdr_scope.effect",0,0,0,"0000",0,0},
 {"filter.despill.effect",0,0,0,"0000",0,0},
 {"filter.corner_pin.effect",0,0,0,"0000",0,0},
 {"filter.spatial_studio.effect",0,1,1,"1111",0,0},
 {"filter.particle_fountain.effect",0,1,0,"1000",0,0},
 {"filter.matte_monitor.effect",0,0,0,"0000",0,0},
 {"filter.pattern_studio.effect",0,1,0,"1110",0,0},
 {"filter.pattern_studio_living.effect",0,1,0,"1110",0,0},
 {"filter.contour_glyphs.effect",0,0,0,"0000",0,0},
 {"filter.face_mesh_wireframe.effect",0,0,1,"0000",1,0},
 {"filter.face_paint.effect",0,0,1,"1000",1,0},
 {"filter.face_accessories.effect",0,0,1,"1000",1,0},
 {"filter.porcelain.effect",0,0,1,"0000",1,0},
 {"filter.complexion.effect",0,0,1,"0000",1,0},
 {"filter.rosewater.effect",0,0,1,"0000",1,0},
 {"filter.soft_focus.effect",0,0,0,"0000",0,0},
 {"filter.lip_glaze.effect",0,0,1,"0000",1,0},
 {"filter.lashline.effect",0,0,1,"0000",1,0},
 {"filter.bright_eyes.effect",0,0,1,"0000",1,0},
 {"filter.dewdrop.effect",0,0,1,"0000",1,0},
 {"filter.studio_light.effect",0,0,1,"0000",1,0},
 {"filter.face_sculpt.effect",0,0,1,"0000",1,0},
 {"filter.simulation_fluid.effect",0,1,0,"0000",0,0},
 {"filter.ink_currents.effect",0,0,0,"0000",0,0},
 {"filter.liquid_light.effect",0,1,0,"0000",0,0},
 {"filter.living_field.effect",0,1,1,"0000",0,0},
 {"filter.voronoi_assembly.effect",0,1,0,"1000",0,0},
 {"filter.pixel_art.effect",0,0,0,"0000",0,0},
 {"filter.palette_vote.effect",0,0,0,"0000",0,0},
 {"filter.diffusion_paint.effect",0,0,0,"0000",0,0},
 {"source.diffusion_ribbons.effect",1,0,0,"0000",0,0},
 {"source.diffusion_pigment.effect",1,0,0,"0000",0,0},
 {"filter.diffusion_contours.effect",0,0,0,"0000",0,0},
 {"filter.reactive_sprite.effect",0,1,0,"1110",1,0},
 {"filter.ripple_glass.effect",0,0,0,"0000",0,0},
 {"filter.sight_depth_glass.effect",0,1,1,"0000",1,0},
 {"filter.sight_flow_echo.effect",0,0,1,"0000",1,0},
 {"filter.sight_flow_sparks.effect",0,1,1,"0000",1,0},
 {"filter.sight_flow_warp.effect",0,0,1,"0000",1,0},
 {"filter.sight_hand_highlights.effect",0,0,1,"0000",1,0},
 {"filter.sight_hand_ripples.effect",0,0,1,"0000",1,0},
 {"filter.sight_motion_pulse.effect",0,1,1,"0000",1,0},
 {"filter.sight_presence_wash.effect",0,0,1,"0000",1,0},
 {"filter.sight_relight.effect",0,0,1,"0000",1,0},
 {"filter.sight_temporal_reflections.effect",0,0,1,"0000",1,0},
 {"filter.sight_baked_pbr.effect",0,0,1,"1000",1,0},
 {"filter.sight_semantic_materials.effect",0,0,1,"0000",1,0},
 {"filter.sight_semantic_prism.effect",0,0,1,"0000",1,0},
 {"filter.sight_subject_frame.effect",0,0,1,"0000",1,0},
 {"filter.sight_text_scramble.effect",0,0,1,"0000",1,0},
 {"filter.topographic_etch.effect",0,1,1,"0000",1,0},
 {"filter.vidicon_afterglow.effect",0,0,0,"0000",0,0},
 {"ink_reaction_buffers.effect",0,0,0,"0000",0,0},
 {"optical_halation.effect",0,0,0,"0000",0,0},
 {"pframe_drift.effect",0,0,0,"0000",0,0},
 {"playground.effect",0,0,0,"0000",0,0},
 {"shaderfilter_demo.effect",0,0,0,"0000",0,0},
 {"source.audio_spectrum_orbit.effect",1,1,0,"0000",0,0},
 {"source.artwork_atmosphere.effect",1,0,0,"0000",0,0},
 {"source.brass_register.effect",1,1,0,"0000",0,0},
 {"source.noise_atelier.effect",1,0,0,"1000",0,0},
 {"source.texture_channel_pack.effect",1,0,0,"1111",0,0},
 {"source.paper_tide.effect",1,1,0,"0000",0,0},
 {"source.phosphor_scope.effect",1,1,0,"1000",0,0},
 {"source.reactive_sprite.effect",1,1,0,"1111",0,1},
 {"source.spectral_garden.effect",1,1,0,"0000",0,0},
 {"source.spectral_strata.effect",1,1,0,"1000",0,1},
 {"source.astral_gimbal.effect",1,0,0,"0000",0,0},
 {"source.astral_heart.effect",1,0,0,"0000",0,0},
 {"source.astral_helix.effect",1,0,0,"0000",0,0},
 {"filter.astral_swarm.effect",0,0,0,"0000",0,0},
 {"filter.astral_glass.effect",0,0,0,"0000",0,0},
 {"filter.astral_orbit.effect",0,0,0,"0000",0,0},
 {"source.shapes_gravity_well.effect",1,0,0,"0000",0,0},
 {"source.shapes_truchet_weave.effect",1,0,0,"0000",0,0},
 {"source.shapes_pulsar_ridges.effect",1,0,0,"0000",0,0},
 {"filter.shapes_hatch_cells.effect",0,0,0,"0000",0,0},
 {"filter.shapes_lens_grid.effect",0,0,0,"0000",0,0},
 {"filter.shapes_flow_engraving.effect",0,0,0,"0000",0,0},
 {"source.cloudlab_section_z.effect",1,0,0,"0000",0,0},
 {"source.cloudlab_mesocyclone.effect",1,0,0,"0000",0,0},
 {"source.cloudlab_transmittance.effect",1,0,0,"0000",0,0},
 {"filter.cloudlab_sun_gate.effect",0,0,0,"0000",0,0},
 {"filter.cloudlab_shear_erosion.effect",0,0,0,"0000",0,0},
 {"filter.cloudlab_iso_scanner.effect",0,0,0,"0000",0,0},
 {"source.matstudy_capillary_pool.effect",1,0,0,"0000",0,0},
 {"source.matstudy_celadon_kintsugi.effect",1,0,0,"0000",0,0},
 {"source.matstudy_agate_geode.effect",1,0,0,"0000",0,0},
 {"filter.matstudy_chipped_enamel.effect",0,0,0,"0000",0,0},
 {"filter.matstudy_meniscus_refract.effect",0,0,0,"0000",0,0},
 {"filter.matstudy_woven_textile.effect",0,0,0,"0000",0,0},
 {"source.bx3d_gradient_codebook.effect",1,0,0,"0000",0,0},
 {"source.bx3d_breathing_earth.effect",1,0,0,"0000",0,0},
 {"source.bx3d_sprite_occluder.effect",1,0,0,"0000",0,0},
 {"filter.bx3d_mmc5_codec.effect",0,0,0,"0000",0,0},
 {"filter.bx3d_parallax_relief.effect",0,0,0,"0000",0,0},
 {"filter.bx3d_cinepak_tiles.effect",0,0,0,"0000",0,0},
 {"source.bxvid_gradient_atlas.effect",1,0,0,"0000",0,0},
 {"source.bxvid_cartridge_strata.effect",1,0,0,"0000",0,0},
 {"source.bxvid_earth_topograph.effect",1,0,0,"0000",0,0},
 {"filter.bxvid_gradient_codec.effect",0,0,0,"0000",0,0},
 {"filter.bxvid_exgrafix_lensing.effect",0,0,0,"0000",0,0},
 {"filter.bxvid_dpcm_stream.effect",0,0,0,"0000",0,0},
 {"source.xmas_trackside_loop.effect",1,0,0,"0000",0,0},
 {"source.xmas_bauble_diorama.effect",1,0,0,"0000",0,0},
 {"source.xmas_snowglobe_biomes.effect",1,0,0,"0000",0,0},
 {"filter.xmas_hearth_halation.effect",0,0,0,"0000",0,0},
 {"filter.xmas_diorama_tiltshift.effect",0,0,0,"0000",0,0},
 
 {"source.ig_frenet_corridor.effect",1,0,0,"0000",0,0},
 {"source.ig_moire_field.effect",1,0,0,"0000",0,0},
 {"filter.ig_horizon_reflect.effect",0,0,0,"0000",0,0},
 {"filter.ig_flux_refractor.effect",0,0,0,"0000",0,0},
 {"source.rp_horizon_strata.effect",1,0,0,"0000",0,0},
 {"source.rp_slit_singularity.effect",1,0,0,"0000",0,0},
 {"filter.rp_echo_stack.effect",0,0,0,"0000",0,0},
 {"filter.rp_horizon_compression.effect",0,0,0,"0000",0,0},
 {"source.av4_elastic_whip.effect",1,0,0,"0000",0,0},
 {"source.av4_sweech_lattice.effect",1,0,0,"0000",0,0},
 {"filter.av4_onion_shear.effect",0,0,0,"0000",0,0},
 {"filter.av4_rack_focus.effect",0,0,0,"0000",0,0},
 {"source.triptych_magma_cauldrons.effect",1,0,0,"0000",0,0},
 {"source.triptych_indigo_advection.effect",1,0,0,"0000",0,0},
 {"filter.triptych_thermal_wake.effect",0,0,0,"0000",0,0},
 {"filter.triptych_ink_bloom.effect",0,0,0,"0000",0,0},
 {"source.knot_coral_exclusion.effect",1,0,0,"0000",0,0},
 {"source.knot_dharmachakra_wheel.effect",1,0,0,"0000",0,0},
 {"filter.knot_contour_repulsion.effect",0,0,0,"0000",0,0},
 {"filter.knot_coral_relief.effect",0,0,0,"0000",0,0},
 {"filter.xmas_frost_melt.effect",0,0,0,"0000",0,0},
 {"source.so_dharmachakra_gear.effect",1,0,0,"0000",0,0},
 {"filter.so_editorial_repulsion.effect",0,0,0,"0000",0,0},
 {"filter.so_coral_relief.effect",0,0,0,"0000",0,0},
 {"template.effect",0,0,0,"0000",0,0},
 {"warp_tape.effect",0,0,0,"0000",0,0},
};
// Failed or partial readback must fail the assertion, not index an
// absent frame or vacuously accept an empty reference.
static bool patternOutsideAndAlphaUnchanged(const Frame& ref,const Frame& combined){
 if(ref.size()!=size_t(W)*H*4||combined.size()!=ref.size())return false;
 for(size_t i=0;i<ref.size();i+=4){
   if(i/4%W>=W/3)for(int c=0;c<4;c++)if(combined[i+c]!=ref[i+c])return false;
   if(combined[i+3]!=ref[i+3])return false;
 }
 return true;
}
static int testCaptureGuard(){
 Frame ref(size_t(W)*H*4,128), short_frame(ref.size()-1,128), changed=ref;
 bool ok=patternOutsideAndAlphaUnchanged(ref,ref)&&
   !patternOutsideAndAlphaUnchanged(ref,{})&&
   !patternOutsideAndAlphaUnchanged({}, {})&&
   !patternOutsideAndAlphaUnchanged(ref,short_frame);
 changed[0]=64;
 ok &= patternOutsideAndAlphaUnchanged(ref,changed);
 changed[3]=64;
 ok &= !patternOutsideAndAlphaUnchanged(ref,changed);
 changed=ref;changed[4*(W/3)]=64;
 ok &= !patternOutsideAndAlphaUnchanged(ref,changed);
 std::cout<<"PATTERN_STUDIO capture_guard="<<ok<<std::endl;
 return ok?0:1;
}
int main(int argc,char**argv){
 if(argc==2&&std::string(argv[1])=="--test-capture-guard")return testCaptureGuard();
 if((argc!=3&&argc!=4)||!obs_startup("en-US",nullptr,nullptr))return 2;
 obs_set_ui_task_handler(queueUI);
 obs_audio_info audio{};audio.samples_per_sec=48000;audio.speakers=SPEAKERS_STEREO;
 if(!obs_reset_audio(&audio))return 3;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=v.output_width=W;v.base_height=v.output_height=H;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 3;
 obs_source_info fixture{};fixture.id="hs_audit_input";fixture.type=OBS_SOURCE_TYPE_INPUT;fixture.output_flags=OBS_SOURCE_VIDEO;
 fixture.get_name=fixtureName;fixture.create=create;fixture.destroy=destroy;fixture.get_width=width;fixture.get_height=height;fixture.video_render=render;
 obs_register_source(&fixture);
 obs_source_info pcmFixture{};pcmFixture.id="hs_audit_pcm";pcmFixture.type=OBS_SOURCE_TYPE_INPUT;
 pcmFixture.output_flags=OBS_SOURCE_AUDIO;pcmFixture.get_name=pcmName;pcmFixture.create=pcmCreate;pcmFixture.destroy=pcmDestroy;
 obs_register_source(&pcmFixture);
 obs_module_t*mod=nullptr;if(obs_open_module(&mod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(mod))return 4;
 auto*base=obs_source_create("hs_audit_input","Audit base",nullptr,nullptr);obs_source_inc_showing(base);
 auto reference=capture(base);std::vector<fs::path> files;
 auto root=fs::path(argv[2])/"shaders/root";
 for(auto&e:fs::directory_iterator(root))if(e.is_regular_file()&&e.path().extension()==".effect")files.push_back(e.path());
 if(fs::is_directory(root/"beauty-studio"))
  for(auto&e:fs::directory_iterator(root/"beauty-studio"))if(e.is_regular_file()&&e.path().extension()==".effect")files.push_back(e.path());
 if(fs::is_directory(root/"face-art"))
  for(auto&e:fs::directory_iterator(root/"face-art"))if(e.is_regular_file()&&e.path().extension()==".effect")files.push_back(e.path());
 if(fs::is_directory(root/"aurelia"))
  for(auto&e:fs::directory_iterator(root/"aurelia"))if(e.is_regular_file()&&e.path().extension()==".effect")files.push_back(e.path());
 if(fs::is_directory(root/"tessera"))
  for(auto&e:fs::directory_iterator(root/"tessera"))if(e.is_regular_file()&&e.path().extension()==".effect")files.push_back(e.path());
 std::sort(files.begin(),files.end());
 const bool astralOnly=argc==4&&std::string(argv[3])=="--astral";
 const bool shapesOnly=argc==4&&std::string(argv[3])=="--shapes";
 const bool cloudlabOnly=argc==4&&std::string(argv[3])=="--cloudlab";
 const bool matstudyOnly=argc==4&&std::string(argv[3])=="--matstudy";
 const bool bx3dOnly=argc==4&&std::string(argv[3])=="--bx3d";
 const bool bxvidOnly=argc==4&&std::string(argv[3])=="--bxvid";
 const bool xmasOnly=argc==4&&std::string(argv[3])=="--xmas";
 const bool igOnly=argc==4&&std::string(argv[3])=="--ig";
 const bool rpOnly=argc==4&&std::string(argv[3])=="--rp";
 const bool av4Only=argc==4&&std::string(argv[3])=="--av4";
 const bool triptychOnly=argc==4&&std::string(argv[3])=="--triptych";
 const bool knotOnly=argc==4&&std::string(argv[3])=="--knot";
 const bool soOnly=argc==4&&std::string(argv[3])=="--so";
 const bool taikoOnly=argc==4&&std::string(argv[3])=="--taiko";
 const bool foundryOnly=argc==4&&std::string(argv[3])=="--foundry";
 const bool lookdevOnly=argc==4&&std::string(argv[3])=="--lookdev";
 const bool diffusionOnly=argc==4&&std::string(argv[3])=="--diffusion";
 const bool numoOnly=argc==4&&std::string(argv[3])=="--numo";
 const bool celOnly=argc==4&&std::string(argv[3])=="--cel";
 const bool latentOnly=argc==4&&std::string(argv[3])=="--latent";
 const bool stratosOnly=argc==4&&std::string(argv[3])=="--stratos";
 if(argc==4)files.erase(std::remove_if(files.begin(),files.end(),[&](const fs::path& p){
     return astralOnly?p.filename().string().find(".astral_")==std::string::npos:shapesOnly?p.filename().string().find(".shapes_")==std::string::npos:cloudlabOnly?p.filename().string().find(".cloudlab_")==std::string::npos:matstudyOnly?p.filename().string().find(".matstudy_")==std::string::npos:bx3dOnly?p.filename().string().find(".bx3d_")==std::string::npos:bxvidOnly?p.filename().string().find(".bxvid_")==std::string::npos:xmasOnly?p.filename().string().find(".xmas_")==std::string::npos:igOnly?p.filename().string().find(".ig_")==std::string::npos:rpOnly?p.filename().string().find(".rp_")==std::string::npos:av4Only?p.filename().string().find(".av4_")==std::string::npos:triptychOnly?p.filename().string().find(".triptych_")==std::string::npos:knotOnly?p.filename().string().find(".knot_")==std::string::npos:soOnly?p.filename().string().find(".so_")==std::string::npos:diffusionOnly?p.filename().string().find(".diffusion_")==std::string::npos:numoOnly?p.filename().string().find(".numo_")==std::string::npos:celOnly?p.filename().string().find(".cel_")==std::string::npos:latentOnly?p.filename().string().find(".latent_")==std::string::npos:taikoOnly?p.filename().string().find(".taiko_")==std::string::npos:foundryOnly?p.filename().string().find(".foundry_")==std::string::npos:lookdevOnly?p.filename().string().find(".lookdev_")==std::string::npos:stratosOnly?p.filename().string().find(".stratos_")==std::string::npos:p.filename()!=argv[3];
 }),files.end());
 bool all=argc==4?files.size()==((diffusionOnly||igOnly||rpOnly||av4Only||triptychOnly||knotOnly||soOnly)?4:(astralOnly||shapesOnly||cloudlabOnly||matstudyOnly||bx3dOnly||bxvidOnly||xmasOnly||taikoOnly||foundryOnly||lookdevOnly||stratosOnly||latentOnly||celOnly||numoOnly)?6:1):files.size()==sizeof(contracts)/sizeof(contracts[0]);
 for(auto&file:files){
 char label[512];auto rel="root/"+fs::relative(file,root).generic_string();
 if(!hs_shader_display_label_from_file(label,sizeof(label),rel.c_str(),file.c_str()))return 5;
 bool source=std::string(label).rfind("Source / ",0)==0;
 auto*settings=obs_data_create();
 obs_data_set_int(settings,"preset",-1);obs_data_set_int(settings,"preset_schema",2);
 obs_data_set_int(settings,"source_width",W);obs_data_set_int(settings,"source_height",H);
 auto*effect=obs_source_create(source?"hypershader_source":"hypershader_filter",file.filename().c_str(),settings,nullptr);
 obs_data_release(settings);if(!effect)return 6;
 if(source){obs_source_inc_showing(effect);obs_set_output_source(0,effect);}else{obs_source_filter_add(base,effect);obs_set_output_source(0,base);}
 auto path="shaders/"+rel;
 auto*priv=obs_source_get_private_settings(effect);obs_data_set_string(priv,"hypershader_builder_compile_path",path.c_str());
 obs_data_set_string(priv,"hypershader_builder_compile_state","pending");obs_data_release(priv);
 settings=obs_source_get_settings(effect);obs_data_set_string(settings,"shader_file",path.c_str());obs_source_update(effect,settings);obs_data_release(settings);
 std::string state,detail;Frame frame;
 for(int i=0;i<100;i++){drainUI();frame=capture(source?effect:base);std::this_thread::sleep_for(25ms);
 priv=obs_source_get_private_settings(effect);state=obs_data_get_string(priv,"hypershader_builder_compile_state");
 detail=obs_data_get_string(priv,"hypershader_builder_compile_error");obs_data_release(priv);
 if(state=="failed"|| (state=="succeeded"&&i>=20))break;}
 auto*props=obs_source_properties(effect);
 auto visible=[&](const char*key){auto*p=obs_properties_get(props,key);return p&&obs_property_visible(p);};
 size_t pixels=0,changed=0,opaque=0;unsigned min=255,max=0;
 for(size_t i=0;i+3<frame.size();i+=4){
  pixels+=frame[i]||frame[i+1]||frame[i+2];opaque+=frame[i+3]>0;
  for(int j=0;j<3;j++){min=std::min(min,unsigned(frame[i+j]));max=std::max(max,unsigned(frame[i+j]));
  if(reference.size()==frame.size()&&abs(int(frame[i+j])-int(reference[i+j]))>3)changed++;}
 }
 auto it=std::find_if(std::begin(contracts),std::end(contracts),[&](const Contract& c){return file.filename()==c.file;});
 std::string slots;
 for(int i=0;i<4;i++)slots+=visible(("channel"+std::to_string(i)+"_group").c_str())?'1':'0';
 // Filters expose optional audio routing even for shaders that do not
 // require it; the timeline clock still indicates required audio input.
 const bool audioVisible=it!=std::end(contracts)&&(!source||it->audio);
 bool inputs=it!=std::end(contracts)&&source==it->source&&
     visible("audio_source")==audioVisible&&visible("enable_sound")==audioVisible&&
     visible("timeline_music_clock")==it->audio&&
     visible("sight_tracking_channel")==it->sight&&slots==it->slots;
 bool fallback=it!=std::end(contracts)&&(!it->absentPass||frame==reference)&&(!it->absentTransparent||opaque==0);
 bool defaults=true;
 if(file.filename()=="template.effect"){
   auto*cfg=obs_source_get_settings(effect);
   defaults=obs_data_get_double(cfg,"param_speed")>0.0&&obs_data_get_double(cfg,"param_decay")>0.0;
   obs_data_release(cfg);
 }
 bool behavior=true;
 if(file.filename().string().find(".astral_")!=std::string::npos&&state=="succeeded"){
   auto wait=[&](obs_source_t*src){Frame f;for(int i=0;i<12;i++){drainUI();f=capture(src);std::this_thread::sleep_for(20ms);}return f;};
   auto next=wait(source?effect:base);
   behavior=frame.size()==W*H*4&&next.size()==frame.size()&&pixels>W*H/10&&max>min+20;
   size_t animated=0;
   if(behavior)for(size_t i=0;i<frame.size();i+=4)if(abs(int(next[i])-int(frame[i]))>2||abs(int(next[i+1])-int(frame[i+1]))>2||abs(int(next[i+2])-int(frame[i+2]))>2)animated++;
   behavior&=animated>W*H/100;
   if(source)behavior&=opaque==W*H;
   else{
     auto update=[&](double mix){auto*d=obs_source_get_settings(effect);obs_data_set_double(d,"param_effect_mix",mix);obs_source_update(effect,d);obs_data_release(d);};
     behavior&=changed>W*H/20;
     update(0);behavior&=wait(base)==reference;
     auto*d=obs_data_create();obs_data_set_bool(d,"premul_fixture",true);
     auto*alpha=obs_source_create("hs_audit_input","Astral alpha",d,nullptr);obs_data_release(d);obs_source_inc_showing(alpha);
     auto dry=capture(alpha);obs_source_filter_remove(base,effect);obs_source_filter_add(alpha,effect);obs_set_output_source(0,alpha);
     auto bypass=wait(alpha);update(1);auto wet=wait(alpha);
     behavior&=dry.size()==W*H*4&&bypass.size()==dry.size()&&wet.size()==dry.size();
     if(behavior)for(size_t i=0;i<dry.size();i+=4){for(int c=0;c<4;c++)behavior&=abs(int(bypass[i+c])-int(dry[i+c]))<=1;behavior&=wet[i+3]==dry[i+3];}
     obs_source_filter_remove(alpha,effect);obs_set_output_source(0,base);obs_source_dec_showing(alpha);obs_source_remove(alpha);obs_source_release(alpha);obs_source_filter_add(base,effect);
   }
   std::cout<<"SHIPPED_ASTRAL "<<file.filename().string()<<" animated="<<animated<<" PASS="<<behavior<<std::endl;
 }

 if((file.filename().string().find(".shapes_")!=std::string::npos||file.filename().string().find(".cloudlab_")!=std::string::npos||file.filename().string().find(".matstudy_")!=std::string::npos||file.filename().string().find(".bx3d_")!=std::string::npos||file.filename().string().find(".bxvid_")!=std::string::npos||file.filename().string().find(".xmas_")!=std::string::npos||file.filename().string().find(".ig_")!=std::string::npos||file.filename().string().find(".rp_")!=std::string::npos||file.filename().string().find(".av4_")!=std::string::npos||file.filename().string().find(".triptych_")!=std::string::npos||file.filename().string().find(".so_")!=std::string::npos)&&state=="succeeded") {
   const bool isCloud=file.filename().string().find(".cloudlab_")!=std::string::npos;
   const bool isMat=file.filename().string().find(".matstudy_")!=std::string::npos;
   const bool isBx3d=file.filename().string().find(".bx3d_")!=std::string::npos;
   const bool isBxVid=file.filename().string().find(".bxvid_")!=std::string::npos;
   const bool isXmas=file.filename().string().find(".xmas_")!=std::string::npos;
   auto find=[](auto&& self,obs_properties_t* root,const std::string& key)->obs_property_t*{
     if(!root)return nullptr;
     for(auto*p=obs_properties_first(root);p;obs_property_next(&p)){
       if(key==obs_property_name(p))return p;
       if(obs_property_get_type(p)==OBS_PROPERTY_GROUP)
         if(auto*child=self(self,obs_property_group_content(p),key))return child;
     }
     return nullptr;
   };
   std::ifstream text(file);std::string line;std::regex control(R"(^uniform float ([A-Za-z_][A-Za-z_0-9]*);.*@default )");
   int expected=0,found=0;
   while(std::getline(text,line)){std::smatch m;if(std::regex_search(line,m,control)){
     ++expected;auto*p=find(find,props,"param_"+m[1].str());
     if(p&&obs_property_visible(p))++found;
   }}
   auto wait=[&](obs_source_t*src,int samples=12){Frame f;for(int i=0;i<samples;i++){drainUI();f=capture(src);std::this_thread::sleep_for(20ms);}return f;};
   const bool sparseMagma=file.filename()=="source.triptych_magma_cauldrons.effect";
   const bool slowIndigo=file.filename()=="source.triptych_indigo_advection.effect";
   // Magma is intentionally a sparse wake, while both sources evolve slowly at their defaults.
   behavior=expected>=5&&found==expected&&frame.size()==W*H*4&&pixels>W*H/(sparseMagma?24:10)&&max>min+20;
   size_t animated=0;
   if(source){
     auto next=wait(effect,(sparseMagma||slowIndigo)?60:12);
     behavior&=next.size()==frame.size()&&opaque==W*H;
     if(behavior)for(size_t i=0;i<frame.size();i+=4)if(abs(int(next[i])-int(frame[i]))>2||abs(int(next[i+1])-int(frame[i+1]))>2||abs(int(next[i+2])-int(frame[i+2]))>2)animated++;
     behavior&=animated>W*H/100;
   }else{
     auto update=[&](double mix){auto*d=obs_source_get_settings(effect);obs_data_set_double(d,"param_effect_mix",mix);obs_source_update(effect,d);obs_data_release(d);};
     behavior&=changed>W*H/20;
     if(file.filename()=="filter.xmas_hearth_halation.effect"){
       // A stationary lens and stationary input must not stochastically
       // flicker as the host time advances.
       auto stableA=wait(base),stableB=wait(base);
       const bool stable=stableA.size()==W*H*4&&stableB==stableA;
       behavior&=stable;
       std::cout<<"SHIPPED_HALATION_STATIONARY stable="<<stable<<" PASS="<<stable<<std::endl;
     }
     update(0);const bool dry_match=wait(base)==reference;behavior&=dry_match;
     if(isXmas)std::cout<<"SHIPPED_XMAS_DRY "<<file.filename().string()<<" PASS="<<dry_match<<std::endl;
     auto*d=obs_data_create();obs_data_set_bool(d,"premul_fixture",true);
     auto*alpha=obs_source_create("hs_audit_input",isCloud?"Cloud alpha":"Shapes alpha",d,nullptr);obs_data_release(d);obs_source_inc_showing(alpha);
     auto dry=capture(alpha);obs_source_filter_remove(base,effect);obs_source_filter_add(alpha,effect);obs_set_output_source(0,alpha);
     auto bypass=wait(alpha);update(1);auto wet=wait(alpha);
     const bool valid= dry.size()==W*H*4&&bypass.size()==dry.size()&&wet.size()==dry.size();
     size_t alpha_dry_bad=0,alpha_wet_bad=0;
     if(valid)for(size_t i=0;i<dry.size();i+=4){
       for(int c=0;c<4;c++)alpha_dry_bad+=abs(int(bypass[i+c])-int(dry[i+c]))>1;
       alpha_wet_bad+=wet[i+3]!=dry[i+3];
     }
     behavior&=valid&&alpha_dry_bad==0&&alpha_wet_bad==0;
     if(isXmas)std::cout<<"SHIPPED_XMAS_ALPHA "<<file.filename().string()<<" dry_bad="<<alpha_dry_bad<<" wet_bad="<<alpha_wet_bad<<" valid="<<valid<<std::endl;
     obs_source_filter_remove(alpha,effect);obs_set_output_source(0,base);obs_source_dec_showing(alpha);obs_source_remove(alpha);obs_source_release(alpha);obs_source_filter_add(base,effect);
   }
   std::cout<<(isCloud?"SHIPPED_CLOUD ":(isMat?"SHIPPED_MATSTUDY ":(isBx3d?"SHIPPED_BX3D ":(isBxVid?"SHIPPED_BXVID ":(isXmas?"SHIPPED_XMAS ":"SHIPPED_SHAPES ")))))<<file.filename().string()<<" controls="<<found<<"/"<<expected<<" animated="<<animated<<" PASS="<<behavior<<std::endl;
 }

 if(file.filename().string().rfind("source.aurelia_",0)==0){
   auto find=[](auto&& self,obs_properties_t* root,const std::string& key)->obs_property_t*{
     if(!root)return nullptr;
     for(auto*p=obs_properties_first(root);p;obs_property_next(&p)){
       if(key==obs_property_name(p))return p;
       if(obs_property_get_type(p)==OBS_PROPERTY_GROUP)
         if(auto*child=self(self,obs_property_group_content(p),key))return child;
     }
     return nullptr;
   };
   std::ifstream text(file);std::string line;std::regex control(R"(^uniform (float3|float) ([A-Za-z_][A-Za-z_0-9]*);.*@default )");
   size_t expected=0,found=0;
   while(std::getline(text,line)){
     std::smatch m;if(!std::regex_search(line,m,control))continue;
     expected++;auto*p=find(find,props,"param_"+m[2].str());
     if(p&&obs_property_visible(p)&&obs_property_get_type(p)==(m[1]=="float3"?OBS_PROPERTY_COLOR:OBS_PROPERTY_FLOAT))found++;
   }
   behavior=expected>=10&&found==expected&&opaque==W*H&&max>min;
   std::cout<<"AURELIA_NATIVE_CONTROLS "<<file.filename().string()<<" "<<found<<"/"<<expected<<" PASS="<<behavior<<"\n";
 }
 if(file.filename()=="source.diffusion_pigment.effect"&&state=="succeeded"){
   auto set=[&](const char* key,double value){auto*d=obs_source_get_settings(effect);obs_data_set_double(d,key,value);obs_source_update(effect,d);obs_data_release(d);};
   auto wait=[&](int n){Frame f;for(int i=0;i<n;i++){drainUI();f=capture(effect);std::this_thread::sleep_for(20ms);}return f;};
   auto a=wait(8),b=wait(8);
   bool moving=!a.empty()&&a.size()==b.size()&&a!=b;
   set("param_hold",1);auto held=wait(5),held2=wait(8);
   bool hold=!held.empty()&&held==held2;
   set("param_injection",0);auto still=wait(4);
   bool hold_retains=still==held;
   set("param_hold",0);set("param_flow",0);set("param_diffusion",0);set("param_retention",.75);
   auto decayed=wait(25);
   auto energy=[](const Frame& f){double e=0;for(size_t i=0;i+3<f.size();i+=4)e+=f[i]+f[i+1]+f[i+2];return e;};
   bool decay=energy(held)>1000&&energy(decayed)<energy(held)*.5;
   set("param_clear",1);auto empty=wait(5);
   bool clear=empty.size()==W*H*4&&energy(empty)==0;
   set("param_clear",0);auto noSeed=wait(6);bool quiet=empty==noSeed;
   set("param_injection",1);auto newPigment=wait(15);bool reseed=energy(newPigment)>1000;
   set("param_flow",1);set("param_diffusion",.08);set("param_retention",.98);
   bool alpha=true;for(size_t i=3;i<newPigment.size();i+=4)alpha&=newPigment[i]==255;
   behavior=moving&&hold&&hold_retains&&decay&&clear&&quiet&&reseed&&alpha;
   std::cout<<"DIFFUSION_PIGMENT moving="<<moving<<" hold="<<hold<<" retained="<<hold_retains<<" decay="<<decay<<" clear="<<clear<<" quiet="<<quiet<<" reseed="<<reseed<<" alpha="<<alpha<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="filter.diffusion_contours.effect"&&state=="succeeded"){
   auto set=[&](const char* key,double value){auto*d=obs_source_get_settings(effect);obs_data_set_double(d,key,value);obs_source_update(effect,d);obs_data_release(d);};
   auto wait=[&](obs_source_t*src){Frame f;for(int i=0;i<10;i++){drainUI();f=capture(src);std::this_thread::sleep_for(20ms);}return f;};
   set("param_line_strength",0);auto plain=wait(base);
   set("param_line_strength",1);auto lined=wait(base);
   set("param_line_count",3);auto low=wait(base);set("param_line_count",16);auto high=wait(base);
   set("param_line_width",.03);auto thin=wait(base);set("param_line_width",.3);auto thick=wait(base);
   set("param_line_hue",.1);auto warm=wait(base);set("param_line_hue",.65);auto cool=wait(base);
   bool responses=!plain.empty()&&plain!=lined&&low!=high&&thin!=thick&&warm!=cool;
   auto*d=obs_data_create();obs_data_set_bool(d,"solid_fixture",true);
   auto*solid=obs_source_create("hs_audit_input","Contour constant",d,nullptr);obs_data_release(d);obs_source_inc_showing(solid);auto dry=capture(solid);
   obs_source_filter_remove(base,effect);obs_source_filter_add(solid,effect);obs_set_output_source(0,solid);
   auto wet=wait(solid);bool constant=wet.size()==dry.size()&&!dry.empty();
   for(size_t i=0;constant&&i<dry.size();i++)constant&=std::abs(int(wet[i])-int(dry[i]))<=1;
   obs_source_filter_remove(solid,effect);obs_set_output_source(0,base);obs_source_dec_showing(solid);obs_source_remove(solid);obs_source_release(solid);obs_source_filter_add(base,effect);
   behavior=responses&&constant;
   std::cout<<"DIFFUSION_CONTOURS responses="<<responses<<" constant="<<constant<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="filter.diffusion_paint.effect"&&state=="succeeded"){
   auto update=[&](double diagnostic,double edge,double anchor,double mix){
     auto*d=obs_source_get_settings(effect);
     obs_data_set_double(d,"param_diagnostics",diagnostic);
     obs_data_set_double(d,"param_edge_threshold",edge);
     obs_data_set_double(d,"param_anchor_spacing",anchor);
     obs_data_set_double(d,"param_effect_mix",mix);
     obs_source_update(effect,d);obs_data_release(d);
   };
   auto wait=[&](obs_source_t*src){Frame f;for(int i=0;i<12;i++){drainUI();f=capture(src);std::this_thread::sleep_for(20ms);}return f;};
   update(1,.35,8,1);auto mask=wait(base);
   update(2,.35,8,1);auto solved=wait(base);
   update(3,.35,8,1);auto guide=wait(base);
   bool valid=mask.size()==W*H*4&&solved.size()==mask.size()&&guide.size()==mask.size();
   size_t fixed=0,free=0,violations=0,changed_free=0;
   // Diagnostics explicitly sample texel centers, including odd extents.
   constexpr unsigned gw=(W+3)/4,gh=(H+3)/4;
   if(valid)for(unsigned gy=0;gy<gh;gy++)for(unsigned gx=0;gx<gw;gx++){
     unsigned x=std::min(W-1,(2*gx+1)*W/(2*gw)),y=std::min(H-1,(2*gy+1)*H/(2*gh));
     auto i=4*(y*W+x);
     if(mask[i]>250){
       fixed++;
       bool same=true;
       for(int c=0;c<3;c++)same&=std::abs(int(solved[i+c])-int(guide[i+c]))<=1;
       if(!same&&violations<5)std::cout<<"DIFFUSION_MISMATCH x="<<x<<" y="<<y<<" guide="<<int(guide[i])<<","<<int(guide[i+1])<<","<<int(guide[i+2])<<" solved="<<int(solved[i])<<","<<int(solved[i+1])<<","<<int(solved[i+2])<<std::endl;
       violations+=!same;
     }else{free++;bool diff=false;for(int c=0;c<3;c++)diff|=std::abs(int(solved[i+c])-int(guide[i+c]))>5;changed_free+=diff;}
   }
   update(1,.02,8,1);auto dense=wait(base);
   auto count=[](const Frame& f){size_t n=0;for(size_t i=0;i+3<f.size();i+=4)n+=f[i]>250;return n;};
   bool threshold=count(dense)>count(mask);
   update(1,.35,4,1);auto anchors=wait(base);
   bool anchorResponse=count(anchors)>count(mask);
   auto set=[&](const char* key,double value){auto*d=obs_source_get_settings(effect);obs_data_set_double(d,key,value);obs_source_update(effect,d);obs_data_release(d);};
   update(2,.35,8,1);set("param_relaxation",0);auto zero=wait(base);
   set("param_relaxation",1);auto relaxed=wait(base);
   bool relaxResponse=zero.size()==relaxed.size()&&zero!=relaxed;
   set("param_relaxation",.85);set("param_edge_stop",0);auto noStop=wait(base);
   set("param_edge_stop",16);auto withStop=wait(base);
   bool guideResponse=noStop.size()==withStop.size()&&noStop!=withStop;
   set("param_edge_stop",5);update(0,.12,8,1);
   set("param_edge_detail",0);auto plain=wait(base);
   set("param_edge_detail",1);auto detail=wait(base);
   bool detailResponse=plain.size()==detail.size()&&plain!=detail;
   set("param_edge_detail",.65);
   std::cout<<"DIFFUSION_CONTROLS anchors="<<anchorResponse<<" relaxation="<<relaxResponse<<" guide="<<guideResponse<<" detail="<<detailResponse<<std::endl;
   auto*d=obs_data_create();obs_data_set_bool(d,"solid_fixture",true);
   auto*solid=obs_source_create("hs_audit_input","Diffusion constant",d,nullptr);obs_data_release(d);obs_source_inc_showing(solid);
   auto solidDry=capture(solid);obs_source_filter_remove(base,effect);obs_source_filter_add(solid,effect);obs_set_output_source(0,solid);
   update(0,.35,8,1);auto solidWet=wait(solid);
   bool constant=solidWet.size()==solidDry.size()&&!solidDry.empty();
   for(size_t i=0;constant&&i<solidDry.size();i++)constant&=std::abs(int(solidWet[i])-int(solidDry[i]))<=1;
   obs_source_filter_remove(solid,effect);obs_set_output_source(0,base);obs_source_dec_showing(solid);obs_source_remove(solid);obs_source_release(solid);obs_source_filter_add(base,effect);
   update(0,.12,8,1);
   behavior=valid&&fixed>0&&free>0&&violations==0&&changed_free>0&&threshold&&constant&&anchorResponse&&relaxResponse&&guideResponse&&detailResponse;
   std::cout<<"DIFFUSION_PAINT fixed="<<fixed<<" free="<<free<<" violations="<<violations<<" changed_free="<<changed_free<<" threshold="<<threshold<<" constant="<<constant<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="filter.simulation_fluid.effect"&&state=="succeeded"){
   auto update=[&](double mix,double diagnostics,double pressure,double injection){
     auto*d=obs_source_get_settings(effect);
     obs_data_set_double(d,"param_effect_mix",mix);
     obs_data_set_double(d,"param_diagnostics",diagnostics);
     obs_data_set_double(d,"param_pressure_strength",pressure);
     obs_data_set_double(d,"param_injection",injection);
     obs_source_update(effect,d);obs_data_release(d);
   };
   auto wait=[&](int count){Frame f;for(int i=0;i<count;i++){drainUI();f=capture(base);std::this_thread::sleep_for(20ms);}return f;};
   auto a=wait(15),b=wait(15);
   bool moving=a.size()==W*H*4&&b.size()==a.size()&&a!=b&&changed>W*H/20;
   update(1,1,1,1);auto projected=wait(25);
   auto divergence=[](const Frame& f){
     double pre=0,post=0;
     for(size_t i=0;i+3<f.size();i+=4){pre+=f[i];post+=f[i+1];}
     return std::make_pair(pre,post);
   };
   auto [before,after]=divergence(projected);
   bool reduced=before>W*H*.05&&after<before*.9;
   update(1,1,0,1);auto no_project=wait(25);
   auto [raw_pre,raw_post]=divergence(no_project);
   bool unprojected=raw_pre>W*H*.05&&std::abs(raw_pre-raw_post)<raw_pre*.05;
   auto*vcfg=obs_source_get_settings(effect);
   obs_data_set_double(vcfg,"param_viscosity",.12);obs_source_update(effect,vcfg);obs_data_release(vcfg);
   update(1,1,1,1);auto viscous=wait(25);
   auto [visc_pre,visc_post]=divergence(viscous);
   bool viscosity_ok=viscous.size()==W*H*4&&visc_pre>W*H*.05&&visc_post<visc_pre*.9;
   std::cout<<"SIMULATION_FLUID_VISCOSITY pre="<<visc_pre<<" post="<<visc_post<<" PASS="<<viscosity_ok<<std::endl;
   update(0,0,1,1);bool dry=wait(8)==reference;
   bool controls=true;
   for(auto key:{"param_force","param_buoyancy","param_video_force","param_velocity_retention","param_viscosity","param_pressure_strength","param_audio_response","param_injection","param_dye_retention","param_hue","param_video_pigment","param_effect_mix","param_diagnostics"}){
     auto find=[](auto&& self,obs_properties_t* root,const char* name)->bool{
       if(!root)return false;for(auto*p=obs_properties_first(root);p;obs_property_next(&p)){
         if(std::string(obs_property_name(p))==name)return true;
         if(obs_property_get_type(p)==OBS_PROPERTY_GROUP&&self(self,obs_property_group_content(p),name))return true;
       }return false;
     };
     controls&=find(find,props,key);
   }
   auto*d=obs_data_create();obs_data_set_bool(d,"premul_fixture",true);
   auto*alpha=obs_source_create("hs_audit_input","Fluid alpha fixture",d,nullptr);obs_data_release(d);
   obs_source_inc_showing(alpha);auto alpha_ref=capture(alpha);
   obs_source_filter_remove(base,effect);obs_source_filter_add(alpha,effect);obs_set_output_source(0,alpha);
   auto wait_alpha=[&](){Frame f;for(int i=0;i<15;i++){drainUI();f=capture(alpha);std::this_thread::sleep_for(20ms);}return f;};
   update(1,0,1,1);auto alpha_wet=wait_alpha();
   bool alpha_ok=alpha_wet.size()==alpha_ref.size()&&!alpha_ref.empty();
   for(size_t i=3;alpha_ok&&i<alpha_ref.size();i+=4)alpha_ok&=alpha_wet[i]==alpha_ref[i];
   update(0,0,1,1);bool alpha_dry=wait_alpha()==alpha_ref;
   obs_source_filter_remove(alpha,effect);obs_set_output_source(0,base);
   obs_source_dec_showing(alpha);obs_source_remove(alpha);obs_source_release(alpha);obs_source_filter_add(base,effect);
   behavior=moving&&reduced&&unprojected&&dry&&controls&&alpha_ok&&alpha_dry&&viscosity_ok;
   std::cout<<"SIMULATION_FLUID_ALPHA alpha="<<alpha_ok<<" dry="<<alpha_dry<<std::endl;
   std::cout<<"SIMULATION_FLUID moving="<<moving<<" pre="<<before<<" post="<<after<<" ratio="<<after/std::max(1.,before)<<" no_projection="<<unprojected<<" dry="<<dry<<" controls="<<controls<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="filter.layered_material_sphere.effect")
   behavior=opaque==W*H&&changed>0;
 if(file.filename()=="source.artwork_atmosphere.effect")
   behavior=opaque==W*H&&pixels==W*H&&max>min&&changed>0;
 if(file.filename()=="filter.baked_etched_glass.effect"&&state=="succeeded"){
   auto counts=[&](){
     calldata_t args;calldata_init(&args);
     const bool ok=proc_handler_call(obs_source_get_proc_handler(effect),"hypershader_graph_bake_stats_v1",&args);
     std::array<long long,2> values{ok?calldata_int(&args,"baked_draws"):-1,ok?calldata_int(&args,"baked_hits"):-1};
     calldata_free(&args);return values;
   };
   auto apply=[&](double mix,double distortion,double highlight){
     auto*cfg=obs_source_get_settings(effect);
     obs_data_set_double(cfg,"param_effect_mix",mix);
     obs_data_set_double(cfg,"param_distortion",distortion);
     obs_data_set_double(cfg,"param_highlight",highlight);
     obs_data_set_double(cfg,"param_sweep_speed",0.0);
     obs_source_update(effect,cfg);obs_data_release(cfg);
     Frame out;for(int i=0;i<12;i++){drainUI();out=capture(base);std::this_thread::sleep_for(25ms);}
     return out;
   };
   auto initial=counts();
   auto neutral=apply(0,1,0),active=apply(1,1,0),lit=apply(1,1,1);
   auto final=counts();
   behavior=initial[0]==2&&final[0]==2&&final[1]>initial[1]&&
       neutral==reference&&active!=neutral&&lit!=active;
   std::cout<<"BAKED_GLASS bakes="<<final[0]<<" reuse_delta="<<final[1]-initial[1]
       <<" dry="<<(neutral==reference)<<" distortion="<<(active!=neutral)<<" lighting="<<(lit!=active)<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="playground.effect"&&state=="succeeded"){
   auto apply=[&](int bg,int distortion,int post,double strength){
     auto*cfg=obs_source_get_settings(effect);
     obs_data_set_int(cfg,"param_bg_mode",bg);
     obs_data_set_int(cfg,"param_bg_color",0xff996633);
     obs_data_set_int(cfg,"param_dist_mode",distortion);
     obs_data_set_double(cfg,"param_dist_strength",strength);
     obs_data_set_int(cfg,"param_filter_mode",post);
     obs_data_set_double(cfg,"param_filter_strength",strength);
     obs_source_update(effect,cfg);obs_data_release(cfg);
     Frame out;
     for(int i=0;i<12;i++){drainUI();out=capture(base);std::this_thread::sleep_for(25ms);}
     return out;
   };
   const auto solid=apply(3,0,0,1);
   const auto chromatic=apply(3,0,1,1);
   const auto clean=apply(0,0,0,0);
   const auto zeroPixelation=apply(0,2,0,0);
   const auto pixelated=apply(0,2,0,1);
   bool solidPreserved=!solid.empty()&&solid==chromatic;
   bool zeroBypass=!clean.empty()&&clean==zeroPixelation;
   bool active=!clean.empty()&&clean!=pixelated;
   behavior=solidPreserved&&zeroBypass&&active;
   std::cout<<"PLAYGROUND solid_chromatic="<<solidPreserved<<" zero_pixelate="<<zeroBypass<<" active_pixelate="<<active<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="filter.contour_glyphs.effect"&&state=="succeeded"){
   auto apply=[&](double amount,double structure){
     auto*cfg=obs_source_get_settings(effect);
     obs_data_set_double(cfg,"param_effect_mix",amount);
     obs_data_set_double(cfg,"param_structure",structure);
     obs_source_update(effect,cfg);obs_data_release(cfg);
     Frame out;
     for(int i=0;i<12;i++){drainUI();out=capture(base);std::this_thread::sleep_for(25ms);}
     return out;
   };
   auto neutral=apply(0,1),density=apply(1,0),spatial=apply(1,1);
   behavior=!neutral.empty()&&neutral==reference&&density!=spatial&&spatial!=reference&&opaque==W*H;
   std::cout<<"GLYPHS zero_bypass="<<(neutral==reference)<<" spatial_changes="<<(density!=spatial)<<" active="<<(spatial!=reference)<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="filter.boiling_ink.effect"&&state=="succeeded"){
   auto apply=[&](double amount,double paper){
     auto*cfg=obs_source_get_settings(effect);
     obs_data_set_double(cfg,"param_effect_mix",amount);
     obs_data_set_double(cfg,"param_wobble",0);
     obs_data_set_double(cfg,"param_grain",0);
     obs_data_set_double(cfg,"param_paper",paper);
     obs_source_update(effect,cfg);obs_data_release(cfg);
     Frame out;
     for(int i=0;i<12;i++){drainUI();out=capture(base);std::this_thread::sleep_for(25ms);}
     return out;
   };
   auto neutral=apply(0,1),plain=apply(1,0),warm=apply(1,1);
   behavior=!neutral.empty()&&neutral==reference&&plain==reference&&warm!=plain&&opaque==W*H;
   std::cout<<"BOILING_INK bypass="<<(neutral==reference)<<" neutral="<<(plain==reference)<<" paper="<<(warm!=plain)<<" PASS="<<behavior<<std::endl;
 }
 if((file.filename()=="filter.channel_shuffle.effect"||file.filename()=="filter.matte_monitor.effect")&&state=="succeeded"){
   const bool shuffle=file.filename()=="filter.channel_shuffle.effect";
   auto apply=[&](int mode,double amount){
     auto*cfg=obs_source_get_settings(effect);
     if(shuffle){
       obs_data_set_int(cfg,"param_red_channel",mode);
       obs_data_set_int(cfg,"param_green_channel",1);
       obs_data_set_int(cfg,"param_blue_channel",0);
     }else obs_data_set_int(cfg,"param_view_channel",mode);
     obs_data_set_double(cfg,"param_effect_mix",amount);
     obs_source_update(effect,cfg);obs_data_release(cfg);
     Frame out;
     for(int i=0;i<12;i++){drainUI();out=capture(base);std::this_thread::sleep_for(25ms);}
     return out;
   };
   auto bypass=apply(2,0), active=apply(2,1), constant=apply(shuffle?5:3,1);
   bool pixelsCorrect=active.size()==reference.size()&&constant.size()==reference.size()&&!reference.empty();
   for(size_t i=0;pixelsCorrect&&i+3<reference.size();i+=4){
     auto near=[](int a,int b){return abs(a-b)<=3;};
     pixelsCorrect=near(active[i],reference[i+2])&&near(active[i+1],shuffle?reference[i+1]:reference[i+2])&&
       near(active[i+2],shuffle?reference[i]:reference[i+2])&&active[i+3]==reference[i+3]&&
       near(constant[i],255)&&constant[i+3]==reference[i+3];
     if(!shuffle)pixelsCorrect=pixelsCorrect&&near(constant[i+1],255)&&near(constant[i+2],255);
   }
   behavior=bypass==reference&&pixelsCorrect&&active!=reference;
   std::cout<<"COMPOSITING "<<file.filename()<<" bypass="<<(bypass==reference)<<" pixels="<<pixelsCorrect<<" PASS="<<behavior<<std::endl;
 }
 if((file.filename()=="filter.pattern_studio.effect"||file.filename()=="filter.pattern_studio_living.effect")&&state=="succeeded"){
   auto* named=obs_source_properties(effect);
   bool inputLabels=named!=nullptr;
   for(int i=0;i<3;i++){
     auto*p=named?obs_properties_get(named,("channel"+std::to_string(i)+"_group").c_str()):nullptr;
     inputLabels&=p&&obs_property_visible(p)&&std::string(obs_property_description(p))==("Pattern "+std::string(1,char('A'+i))+" Texture");
   }
   if(named)obs_properties_destroy(named);
      auto*cfg=obs_data_create();obs_data_set_bool(cfg,"pattern_fixture",true);
   auto*subject=obs_source_create("hs_audit_input","Pattern subject",cfg,nullptr);obs_data_release(cfg);
   obs_source_inc_showing(subject);
   obs_source_filter_remove(base,effect);obs_set_output_source(0,subject);
   auto ref=capture(subject);obs_source_filter_add(subject,effect);
   auto apply=[&](double mix,bool b,int sourceMode,int debug){
     auto*opts=obs_source_get_settings(effect);
     obs_data_set_double(opts,"param_effect_mix",mix);
     obs_data_set_bool(opts,"param_b_enabled",b);
     obs_data_set_int(opts,"param_a_source",sourceMode);
     obs_data_set_int(opts,"param_b_source",0);
     obs_data_set_int(opts,"param_debug_view",debug);
     obs_data_set_double(opts,"param_a_shading",0);
     obs_data_set_double(opts,"param_b_shading",0);
     obs_data_set_int(opts,"param_a_tint",0xffffffff);
     obs_data_set_int(opts,"param_b_tint",0xffffffff);
     obs_data_set_int(opts,"param_a_blend",0);
     obs_data_set_int(opts,"param_b_blend",0);
     obs_source_update(effect,opts);obs_data_release(opts);
     Frame out;for(int i=0;i<12;i++){drainUI();out=capture(subject);std::this_thread::sleep_for(25ms);}return out;
   };
   auto dry=apply(0,false,0,0), active=apply(1,false,0,0), both=apply(1,true,0,0);
   cfg=obs_source_get_settings(effect);obs_data_set_bool(cfg,"param_c_enabled",true);
   obs_data_set_int(cfg,"param_c_source",0);obs_data_set_int(cfg,"param_c_tint",0xffffffff);
   obs_data_set_double(cfg,"param_c_shading",0);obs_source_update(effect,cfg);obs_data_release(cfg);
   auto three=apply(1,true,0,0);
   cfg=obs_source_get_settings(effect);obs_data_set_bool(cfg,"param_c_enabled",false);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto absent=apply(1,false,4,0), debug=apply(1,false,0,1);
   size_t red=(H/4*W+W/8)*4, green=(H/4*W+3*W/8)*4, gray=(H/4*W+7*W/8)*4;
   size_t partial=(3*H/4*W+W/8)*4;
   bool good=ref.size()==W*H*4&&active.size()==ref.size()&&both.size()==ref.size()&&debug.size()==ref.size();
   if(good){
     good&=active[red+1]>245&&active[red+2]>245&&active[green]==ref[green]&&active[gray]==ref[gray];
     good&=both[green]>245&&both[green+2]>245&&active[partial+1]>=124&&active[partial+1]<=132;
     good&=debug[red]>245&&debug[green]<5&&debug[gray]<5;
     for(size_t i=3;i<ref.size();i+=4)good&=active[i]==ref[i]&&both[i]==ref[i];
   }
   auto blue=(H/4*W+5*W/8)*4, feather=(H/16*W+W/8)*4, shaded=(3*H/16*W+W/8)*4;
   bool third=three.size()==ref.size()&&three[blue]>245&&three[blue+1]>245;
   bool soft=debug.size()==ref.size()&&debug[feather]>10&&debug[feather]<245&&debug[shaded]<5;
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"param_key_space",2);
   obs_data_set_double(cfg,"param_a_threshold",.2);obs_source_update(effect,cfg);obs_data_release(cfg);
   auto hsv=apply(1,false,0,1);
   bool hue=hsv.size()==ref.size()&&hsv[shaded]>245&&hsv[gray]<5;
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"param_key_space",0);
   obs_data_set_double(cfg,"param_a_threshold",.1);obs_source_update(effect,cfg);obs_data_release(cfg);
   cfg=obs_data_create();obs_data_set_bool(cfg,"alpha_fixture",true);
   auto*tex=obs_source_create("hs_audit_input","Pattern transparent texture",cfg,nullptr);obs_data_release(cfg);obs_source_inc_showing(tex);
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"channel0_type",2);
   obs_data_set_string(cfg,"channel0_source",obs_source_get_name(tex));
   obs_data_set_int(cfg,"param_a_fit",2);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto texture=apply(1,false,4,0);
   cfg=obs_source_get_settings(effect);obs_data_set_double(cfg,"param_a_scale",.1);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto halfTexture=apply(1,false,4,0);
   cfg=obs_source_get_settings(effect);obs_data_set_double(cfg,"param_a_scale",1);
   obs_data_set_double(cfg,"param_a_rotation",180);obs_source_update(effect,cfg);obs_data_release(cfg);
   auto opaqueTexture=apply(1,false,4,0);
   bool live=halfTexture.size()==ref.size()&&opaqueTexture.size()==ref.size()&&
     halfTexture[red]>=124&&halfTexture[red]<=132&&opaqueTexture[red]<5&&
     halfTexture[red+3]==255&&opaqueTexture[red+3]==255;
   // A transparent live texture must not erase source alpha.
   bool alpha=texture.size()==ref.size()&&texture[red]==ref[red]&&texture[red+3]==ref[red+3];
   if(alpha)for(size_t i=3;i<ref.size();i+=4)alpha&=texture[i]==ref[i];
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"channel0_type",0);obs_source_update(effect,cfg);obs_data_release(cfg);
   obs_source_dec_showing(tex);obs_source_remove(tex);obs_source_release(tex);
   // Exercise deterministic manual-time control through actual native properties.
   auto motionFrame=[&](double time,double orbit,double travel,double zoom,double spin,double scroll){
     auto*opts=obs_source_get_settings(effect);
     obs_data_set_int(opts,"param_motion_clock",1);
     obs_data_set_double(opts,"param_manual_time",time);
     obs_data_set_double(opts,"param_a_scale",6);
     obs_data_set_double(opts,"param_a_rotation",0);
     obs_data_set_double(opts,"param_a_orbit_radius",orbit);
     obs_data_set_double(opts,"param_a_orbit_rate",1);
     obs_data_set_double(opts,"param_a_travel_x",travel);
     obs_data_set_double(opts,"param_a_travel_rate",1);
     obs_data_set_double(opts,"param_a_zoom_amount",zoom);
     obs_data_set_double(opts,"param_a_zoom_rate",1);
     obs_data_set_double(opts,"param_a_spin",spin);
     obs_data_set_double(opts,"param_a_scroll_x",scroll);
     obs_source_update(effect,opts);obs_data_release(opts);
     return apply(1,false,1,0);
   };
   auto still=motionFrame(0,0,0,0,0,0), stillLater=motionFrame(.25,0,0,0,0,0);
   auto orbit=motionFrame(.25,.3,0,0,0,0), travel=motionFrame(.25,0,.8,0,0,0);
   auto zoom=motionFrame(.25,0,0,.5,0,0), spin=motionFrame(.25,0,0,0,.5,0);
   auto combined=motionFrame(.25,.3,.8,.5,.5,.5), repeat=motionFrame(.25,.3,.8,.5,.5,.5);
   auto scroll0=motionFrame(0,0,0,0,0,1), scroll1=motionFrame(1,0,0,0,0,1), scroll2=motionFrame(2,0,0,0,0,1);
   bool motion=still.size()==ref.size()&&still==stillLater&&orbit!=still&&travel!=still&&zoom!=still&&spin!=still&&combined!=orbit&&combined!=travel&&combined==repeat;
   bool parity=scroll0!=scroll1&&scroll0==scroll2;
   bool unchanged=patternOutsideAndAlphaUnchanged(ref,combined);
   behavior=inputLabels&&good&&third&&soft&&hue&&live&&dry==ref&&absent==ref&&alpha&&motion&&parity&&unchanged;
   std::cout<<"PATTERN_STUDIO input_labels="<<inputLabels<<std::endl;
   std::cout<<"PATTERN_STUDIO motion="<<motion<<" checker_period="<<parity<<" untouched="<<unchanged<<std::endl;
   std::cout<<"PATTERN_STUDIO selected="<<good<<" dry="<<(dry==ref)<<" absent="<<(absent==ref)<<" texture_alpha="<<alpha<<" third="<<third<<" feather="<<soft<<" hue="<<hue<<" live="<<live<<" PASS="<<behavior<<std::endl;
   if(file.filename()=="filter.pattern_studio_living.effect"){
     auto setLiving=[&](int a,int b,int c,double rateA,double rateB,double rateC,double mix){
       auto*opts=obs_source_get_settings(effect);
       obs_data_set_double(opts,"param_effect_mix",mix);
       obs_data_set_int(opts,"param_motion_clock",1);
       obs_data_set_double(opts,"param_manual_time",0);
       const int models[]={a,b,c};const double rates[]={rateA,rateB,rateC};
       const char* slots[]={"a","b","c"};
       for(int i=0;i<3;i++){
         std::string prefix=std::string("param_")+slots[i]+"_";
         obs_data_set_bool(opts,(prefix+"enabled").c_str(),models[i]>=0);
         obs_data_set_int(opts,(prefix+"source").c_str(),std::max(0,models[i]));
         obs_data_set_double(opts,(prefix+"living_rate").c_str(),rates[i]);
         obs_data_set_double(opts,(prefix+"living_audio").c_str(),0);
         obs_data_set_double(opts,(prefix+"scale").c_str(),1);
         obs_data_set_double(opts,(prefix+"shading").c_str(),0);
         obs_data_set_double(opts,(prefix+"scroll_x").c_str(),0);
         obs_data_set_int(opts,(prefix+"tint").c_str(),0xffffffff);
         obs_data_set_int(opts,(prefix+"accent").c_str(),0xff000000);
       }
       obs_source_update(effect,opts);obs_data_release(opts);
       Frame out;for(int i=0;i<15;i++){drainUI();out=capture(subject);std::this_thread::sleep_for(25ms);}return out;
     };
     auto sampleFrames=[&](int n){Frame out;for(int i=0;i<n;i++){drainUI();out=capture(subject);std::this_thread::sleep_for(25ms);}return out;};
     auto changedZone=[&](const Frame& x,const Frame& y,int zone){
       if(x.size()!=ref.size()||y.size()!=ref.size())return size_t(0);
       size_t n=0;
       for(size_t i=0;i<x.size();i+=4)if((i/4%W)*4/W==unsigned(zone))
         n+=abs(int(x[i])-int(y[i]))>4||abs(int(x[i+1])-int(y[i+1]))>4||abs(int(x[i+2])-int(y[i+2]))>4;
       return n;
     };
     auto untouched=[&](const Frame& x){
       if(x.size()!=ref.size())return false;
       for(size_t i=0;i<x.size();i+=4){
         if(x[i+3]!=ref[i+3])return false;
         if((i/4%W)*4/W==3)for(int c=0;c<4;c++)if(x[i+c]!=ref[i+c])return false;
       }
       return true;
     };
     auto initial=setLiving(5,8,9,1,1,1,1), evolved=sampleFrames(35);
     auto held=setLiving(5,6,9,0,1,0,1), later=sampleFrames(35);
     auto paused=setLiving(5,6,9,0,0,0,1), pausedLater=sampleFrames(12);
     auto cell=setLiving(6,6,9,1,0,0,1); cell=sampleFrames(30);
     auto maze=setLiving(7,6,9,1,0,0,1); maze=sampleFrames(30);
     auto dryLiving=setLiving(7,6,9,0,0,0,0);
     bool living=untouched(initial)&&untouched(evolved)&&untouched(later)&&
       changedZone(initial,evolved,0)>20&&changedZone(initial,evolved,1)>20&&changedZone(initial,evolved,2)>20&&
       changedZone(held,later,0)==0&&changedZone(held,later,1)>20&&changedZone(held,later,2)==0&&
       paused==pausedLater&&changedZone(cell,maze,0)>20&&changedZone(cell,maze,1)==0&&changedZone(cell,maze,2)==0&&dryLiving==ref;
     std::cout<<"PATTERN_STUDIO living="<<living<<" zones="<<changedZone(initial,evolved,0)<<","<<changedZone(initial,evolved,1)<<","<<changedZone(initial,evolved,2)
       <<" independent_pause="<<changedZone(held,later,0)<<","<<changedZone(held,later,1)<<","<<changedZone(held,later,2)
       <<" alternate="<<changedZone(cell,maze,0)<<" held="<<(paused==pausedLater)<<" untouched="<<untouched(evolved)<<" dry="<<(dryLiving==ref)<<std::endl;
     behavior&=living;
   }
   obs_source_filter_remove(subject,effect);obs_set_output_source(0,base);
   obs_source_dec_showing(subject);obs_source_remove(subject);obs_source_release(subject);obs_source_filter_add(base,effect);
 }
 if(file.filename()=="filter.spatial_studio.effect"&&state=="succeeded"){
   auto apply=[&](double mix,double opacity,double yaw,double x,int mode){
     auto*cfg=obs_source_get_settings(effect);
     obs_data_set_double(cfg,"param_effect_mix",mix);
     obs_data_set_double(cfg,"param_panel_opacity",opacity);
     obs_data_set_double(cfg,"param_camera_yaw",yaw);
     obs_data_set_double(cfg,"param_camera_x",x);
     obs_data_set_int(cfg,"param_environment_mode",mode);
     obs_source_update(effect,cfg);obs_data_release(cfg);
     Frame out;for(int i=0;i<12;i++){drainUI();out=capture(base);std::this_thread::sleep_for(25ms);}return out;
   };
   auto dry=apply(0,1,0,0,0), room=apply(1,0,0,0,0), full=apply(1,1,0,0,0);
   auto half=apply(1,.5,0,0,0), shifted=apply(1,1,0,.6,0), turned=apply(1,1,25,0,0);
   auto fallback=apply(1,1,0,0,1);
   bool pixels=room.size()==W*H*4&&full.size()==room.size()&&half.size()==room.size();
   if(pixels){
     size_t center=(H/2*W+W/2)*4, corner=(H/10*W+W/10)*4;
     bool intermediate=false;
     for(int c=0;c<3;c++){
       int lo=std::min(room[center+c],full[center+c]),hi=std::max(room[center+c],full[center+c]);
       pixels&=half[center+c]>=lo&&half[center+c]<=hi;
       intermediate|=hi-lo>12&&half[center+c]>lo&&half[center+c]<hi;
       pixels&=room[corner+c]==full[corner+c];
     }
     pixels&=intermediate&&room[center+3]==255&&half[center+3]==255&&full[center+3]==255;
   }
   // Real live texture routing, independent of the filtered source.
   auto*env=obs_source_create("hs_audit_input","Spatial panorama fixture",nullptr,nullptr);
   obs_source_inc_showing(env);
   auto*cfg=obs_source_get_settings(effect);
   obs_data_set_int(cfg,"channel0_type",2);
   obs_data_set_string(cfg,"channel0_source",obs_source_get_name(env));
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto pano=apply(1,0,0,0,1),panoTurn=apply(1,0,45,0,1);
   auto atlasFront=apply(1,0,0,0,2),atlasLeft=apply(1,0,90,0,2);
   const size_t atlasCenter=(H/2*W+W/2)*4;
   bool atlas=atlasFront.size()==room.size()&&atlasLeft.size()==room.size()&&atlasFront!=atlasLeft;
   if(atlas){
     atlas&=abs(int(atlasFront[atlasCenter])-42)<=5&&abs(int(atlasFront[atlasCenter+1])-64)<=5;
     atlas&=abs(int(atlasLeft[atlasCenter])-42)<=5&&abs(int(atlasLeft[atlasCenter+1])-191)<=5;
   }
   auto atlasFace=[&](double yaw,double pitch,int red,int green){
     auto*opts=obs_source_get_settings(effect);obs_data_set_double(opts,"param_camera_pitch",pitch);
     obs_source_update(effect,opts);obs_data_release(opts);
     auto frame=apply(1,0,yaw,0,2);
     return frame.size()==room.size()&&abs(int(frame[atlasCenter])-red)<=7&&abs(int(frame[atlasCenter+1])-green)<=7;
   };
   atlas&=atlasFace(-90,0,127,64)&&atlasFace(180,0,212,64)&&
     atlasFace(0,89,127,191)&&atlasFace(0,-89,212,191);
   cfg=obs_source_get_settings(effect);obs_data_set_double(cfg,"param_camera_pitch",0);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   cfg=obs_source_get_settings(effect);
   obs_data_set_int(cfg,"channel0_type",0);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto disconnected=apply(1,0,0,0,1);
   atlas&=apply(1,0,0,0,2)==room;
   obs_source_dec_showing(env);obs_source_remove(env);obs_source_release(env);
   bool panorama=pano.size()==room.size()&&pano!=room&&panoTurn!=pano&&disconnected==room;
   // Reflection reuses the panel intersection. Look toward the reflected panel.
   cfg=obs_source_get_settings(effect);
   obs_data_set_double(cfg,"param_camera_pitch",-50);
   obs_data_set_double(cfg,"param_floor_reflection",0);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto matteFloor=apply(1,1,0,0,0);
   cfg=obs_source_get_settings(effect);
   obs_data_set_double(cfg,"param_floor_reflection",1);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto reflectiveFloor=apply(1,1,0,0,0);
   bool reflection=matteFloor.size()==room.size()&&reflectiveFloor!=matteFloor;
   cfg=obs_source_get_settings(effect);
   obs_data_set_double(cfg,"param_camera_pitch",0);
   obs_data_set_double(cfg,"param_floor_reflection",0);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   apply(1,1,0,0,0);
   // Transparent, half-alpha, opaque black bands in a real filtered source.
   obs_source_filter_remove(base,effect);
   cfg=obs_data_create();obs_data_set_bool(cfg,"alpha_fixture",true);
   auto*alpha=obs_source_create("hs_audit_input","Spatial alpha",cfg,nullptr);obs_data_release(cfg);
   obs_source_inc_showing(alpha);obs_set_output_source(0,alpha);obs_source_filter_add(alpha,effect);
   Frame alphaFrame;for(int i=0;i<20;i++){drainUI();alphaFrame=capture(alpha);std::this_thread::sleep_for(25ms);}
   bool transparent=alphaFrame.size()==room.size();
   if(transparent){
     auto l=(H/2*W+W*36/100)*4,m=(H/2*W+W/2)*4,r=(H/2*W+W*64/100)*4;
     for(int c=0;c<3;c++)transparent&=abs(int(alphaFrame[l+c])-int(room[l+c]))<=2&&alphaFrame[m+c]<room[m+c]&&alphaFrame[r+c]<=2;
     transparent&=alphaFrame[l+3]==255&&alphaFrame[m+3]==255&&alphaFrame[r+3]==255;
   }
   obs_source_filter_remove(alpha,effect);obs_set_output_source(0,base);
   obs_source_dec_showing(alpha);obs_source_remove(alpha);obs_source_release(alpha);obs_source_filter_add(base,effect);
   cfg=obs_data_create();obs_data_set_bool(cfg,"solid_fixture",true);
   auto*layer=obs_source_create("hs_audit_input","Spatial second panel",cfg,nullptr);obs_data_release(cfg);
   obs_source_inc_showing(layer);
   auto layerFrame=[&](bool enabled,double z,double opacity){
     auto*opts=obs_source_get_settings(effect);
     obs_data_set_int(opts,"channel1_type",2);
     obs_data_set_string(opts,"channel1_source",obs_source_get_name(layer));
     obs_data_set_bool(opts,"param_second_enabled",enabled);
     obs_data_set_double(opts,"param_second_z",z);
     obs_data_set_double(opts,"param_second_opacity",opacity);
     obs_data_set_double(opts,"param_second_x",0);
     obs_data_set_double(opts,"param_second_height",1.6);
     obs_source_update(effect,opts);obs_data_release(opts);
     return apply(1,1,0,0,0);
   };
   auto off=layerFrame(false,-2,1),front=layerFrame(true,-2,1),behind=layerFrame(true,-4,1),blend=layerFrame(true,-2,.5);
   const size_t center=(H/2*W+W/2)*4;
   bool order=front.size()==full.size()&&behind.size()==full.size()&&blend.size()==full.size()&&full.size()==W*H*4;
   if(order){
     for(int c=0;c<3;c++)order&=abs(int(behind[center+c])-int(full[center+c]))<=2&&
       blend[center+c]>=std::min(front[center+c],full[center+c])&&blend[center+c]<=std::max(front[center+c],full[center+c]);
     order&=front[center]>200&&front[center+1]<40&&front[center+2]>65&&front[center+2]<115;
   }
   // Crossing planes must change ordering across a single frame.
   cfg=obs_source_get_settings(effect);obs_data_set_double(cfg,"param_second_yaw",45);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto crossing=layerFrame(true,-3,1);
   const size_t left=(H/2*W+W*46/100)*4,right=(H/2*W+W*54/100)*4;
   bool crossOrder=crossing.size()==full.size();
   if(crossOrder){
     crossOrder&=crossing[left]>200&&crossing[left+1]<40;
     for(int c=0;c<3;c++)crossOrder&=abs(int(crossing[right+c])-int(full[right+c]))<=3;
   }
   cfg=obs_data_create();obs_data_set_bool(cfg,"premul_fixture",true);
   auto*alphaLayer=obs_source_create("hs_audit_input","Spatial premultiplied panel",cfg,nullptr);obs_data_release(cfg);
   obs_source_inc_showing(alphaLayer);
   cfg=obs_source_get_settings(effect);
   obs_data_set_string(cfg,"channel1_source",obs_source_get_name(alphaLayer));
   obs_data_set_double(cfg,"param_second_yaw",0);
   obs_data_set_double(cfg,"param_second_z",-2);
   obs_data_set_int(cfg,"param_second_alpha_mode",0);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto premul=apply(1,1,0,0,0);
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"param_second_alpha_mode",1);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto straight=apply(1,1,0,0,0);
   bool alphaConvention=premul.size()==blend.size()&&straight.size()==blend.size()&&blend.size()==W*H*4;
   if(alphaConvention){
     for(int c=0;c<3;c++)alphaConvention&=abs(int(premul[center+c])-int(blend[center+c]))<=4;
     alphaConvention&=premul[center]>straight[center]+20;
   }
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"channel1_type",0);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto noLayer=apply(1,1,0,0,0);
   obs_source_dec_showing(alphaLayer);obs_source_remove(alphaLayer);obs_source_release(alphaLayer);
   obs_source_dec_showing(layer);obs_source_remove(layer);obs_source_release(layer);
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"param_camera_mode",1);
   obs_data_set_double(cfg,"param_orbit_distance",3);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto orbit0=apply(1,1,0,0,0),orbit40=apply(1,1,40,0,0);
   bool orbit=orbit0==full&&orbit40.size()==full.size()&&orbit40!=turned&&orbit40!=orbit0;
   if(orbit)for(int c=0;c<2;c++)orbit&=abs(int(orbit40[center+c])-int(full[center+c]))<=5;
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"param_camera_mode",0);
   obs_data_set_bool(cfg,"param_second_enabled",false);obs_source_update(effect,cfg);obs_data_release(cfg);
   auto curvedFrame=[&](double degrees,double yaw){
     auto*opts=obs_source_get_settings(effect);
     obs_data_set_double(opts,"param_panel_curve",degrees);
     obs_source_update(effect,opts);obs_data_release(opts);
     return apply(1,1,yaw,0,0);
   };
   auto flat=curvedFrame(0,0),curved=curvedFrame(120,0),curvedSide=curvedFrame(120,35),restored=curvedFrame(0,0);
   bool curve=flat==full&&restored==flat&&curved.size()==full.size()&&curved!=flat&&curvedSide!=curved;
   if(curve)for(int c=0;c<2;c++)curve&=abs(int(curved[center+c])-int(full[center+c]))<=4;
   std::cout<<"SPATIAL_STUDIO atlas="<<atlas<<" curve="<<curve<<" crossing="<<crossOrder<<" second_alpha="<<alphaConvention<<std::endl;
   auto setFloat=[&](const char*key,double value){
     auto*opts=obs_source_get_settings(effect);obs_data_set_double(opts,key,value);
     obs_source_update(effect,opts);obs_data_release(opts);
   };
   // All four overlapping sources, with distinct colors and half opacity.
   // Test every depth permutation against an independent CPU source-over oracle.
   std::array<obs_source_t*,3> extra{};
   const std::array<std::array<int,3>,3> colors{{{{230,20,90}},{{20,220,70}},{{50,70,240}}}};
   const char* prefixes[]={"second","third","fourth"};
   for(int j=0;j<3;j++){
     auto* opts=obs_data_create();
     obs_data_set_int(opts,"spatial_color",j+1);
     extra[j]=obs_source_create("hs_audit_input",("Spatial layer "+std::to_string(j+2)).c_str(),opts,nullptr);
     obs_data_release(opts);obs_source_inc_showing(extra[j]);
   }
   auto configure=[&](std::array<int,4> order,bool enabled=true){
     auto* opts=obs_source_get_settings(effect);
     obs_data_set_double(opts,"param_panel_z",-2.0-order[0]*0.5);
     for(int j=0;j<3;j++){
       std::string pre="param_"+std::string(prefixes[j])+"_";
       std::string ch="channel"+std::to_string(j+1)+"_";
       obs_data_set_int(opts,(ch+"type").c_str(),enabled?2:0);
       obs_data_set_string(opts,(ch+"source").c_str(),obs_source_get_name(extra[j]));
       obs_data_set_bool(opts,(pre+"enabled").c_str(),enabled);
       obs_data_set_double(opts,(pre+"x").c_str(),0);
       obs_data_set_double(opts,(pre+"y").c_str(),0);
       obs_data_set_double(opts,(pre+"z").c_str(),-2.0-order[j+1]*0.5);
       obs_data_set_double(opts,(pre+"height").c_str(),1.6);
       obs_data_set_double(opts,(pre+"yaw").c_str(),0);
       obs_data_set_double(opts,(pre+"opacity").c_str(),0.5);
       obs_data_set_int(opts,(pre+"alpha_mode").c_str(),0);
     }
     obs_source_update(effect,opts);obs_data_release(opts);
   };
   // Obtain the primary center pixel at each distance, independently.
   std::array<Frame,4> primary{};
   for(int k=0;k<4;k++){configure({k,0,1,2},false);primary[k]=apply(1,1,0,0,0);}
   std::array<int,4> permutation{{0,1,2,3}};
   bool fourLayers=true;int permutations=0;
   do{
     configure(permutation);
     auto actual=apply(1,.5,0,0,0);
     if(actual.size()!=room.size()||primary[permutation[0]].size()!=room.size()){fourLayers=false;break;}
     for(int c=0;c<3;c++){
       double expected=room[center+c];
       for(int depth=3;depth>=0;depth--)for(int j=0;j<4;j++)if(permutation[j]==depth){
         double source=j==0?primary[permutation[0]][center+c]:colors[j-1][c];
         expected=expected*.5+source*.5;
       }
       fourLayers&=std::abs(actual[center+c]-expected)<=4;
     }
     fourLayers&=actual[center+3]==255;
     permutations++;
   }while(std::next_permutation(permutation.begin(),permutation.end()));
   configure({0,0,0,0});
   auto tied=apply(1,.5,0,0,0);
   bool ties=tied.size()==room.size()&&primary[0].size()==room.size();
   if(ties)for(int c=0;c<3;c++){
     double expected=room[center+c];
     for(int j=3;j>=0;j--)expected=.5*expected+.5*(j==0?primary[0][center+c]:colors[j-1][c]);
     ties&=std::abs(tied[center+c]-expected)<=4;
   }
   // Losing channel 3 must be identical to explicitly disabling its panel.
   auto* opts=obs_source_get_settings(effect);
   obs_data_set_bool(opts,"param_fourth_enabled",false);
   obs_source_update(effect,opts);obs_data_release(opts);
   auto fourthOff=apply(1,.5,0,0,0);
   opts=obs_source_get_settings(effect);obs_data_set_bool(opts,"param_fourth_enabled",true);
   obs_data_set_int(opts,"channel3_type",0);obs_source_update(effect,opts);obs_data_release(opts);
   bool loss=apply(1,.5,0,0,0)==fourthOff;
   // Isolate the fourth panel to verify its participation in the room.
   configure({2,0,1,3});
   opts=obs_source_get_settings(effect);
   obs_data_set_bool(opts,"param_second_enabled",false);
   obs_data_set_bool(opts,"param_third_enabled",false);
   obs_data_set_double(opts,"param_fourth_z",-3);
   obs_data_set_double(opts,"param_fourth_opacity",1);
   obs_data_set_double(opts,"param_camera_pitch",-50);
   obs_source_update(effect,opts);obs_data_release(opts);
   auto fourthMatte=apply(1,0,0,0,0);
   setFloat("param_floor_reflection",1);
   auto fourthMirror=apply(1,0,0,0,0);
   setFloat("param_floor_reflection",0);
   setFloat("param_camera_pitch",0);
   auto fourthPlain=apply(1,0,0,0,0);
   setFloat("param_shadow_strength",1);
   auto fourthShadow=apply(1,0,0,0,0);
   setFloat("param_shadow_strength",0);
   bool fourthEffects=fourthMatte.size()==room.size()&&fourthMirror.size()==room.size()&&
       fourthPlain.size()==room.size()&&fourthShadow.size()==room.size()&&fourthMatte!=fourthMirror&&fourthPlain!=fourthShadow;
   fourLayers&=ties&&loss&&fourthEffects;
   std::cout<<"SPATIAL_STUDIO equal_depth="<<ties<<" fourth_loss="<<loss<<" fourth_room_effects="<<fourthEffects<<std::endl;
   configure({2,0,1,3},false);
   auto resetLayers=apply(1,1,0,0,0);
   fourLayers&=resetLayers==full;
   for(auto*src:extra){obs_source_dec_showing(src);obs_source_remove(src);obs_source_release(src);}
   std::cout<<"SPATIAL_STUDIO four_layers="<<fourLayers<<" permutations="<<permutations<<std::endl;
   setFloat("param_shadow_strength",1);
   auto shadow=apply(1,1,0,0,0),noCaster=apply(1,0,0,0,0);
   bool shadows=shadow.size()==full.size()&&noCaster==room;
   size_t darkened=0;
   if(shadows)for(size_t i=0;i<full.size();i+=4)
     if(full[i]==room[i]&&full[i+1]==room[i+1]&&full[i+2]==room[i+2]&&shadow[i]+5<full[i])darkened++;
   shadows&=darkened>20;
   setFloat("param_shadow_strength",0);
   setFloat("param_environment_spill",1);
   auto spill=apply(1,1,0,0,0);
   bool lighting=spill.size()==full.size()&&spill!=full&&apply(1,0,0,0,0)==room;
   setFloat("param_environment_spill",0);
   setFloat("param_depth_relight",1);
   bool noDepth=apply(1,1,0,0,0)==full;
   setFloat("param_depth_relight",0);
   // Use a genuine partially transparent black input, not synthetic shader uniforms.
   cfg=obs_data_create();obs_data_set_bool(cfg,"alpha_fixture",true);
   auto*window=obs_source_create("hs_audit_input","Spatial window",cfg,nullptr);obs_data_release(cfg);
   obs_source_inc_showing(window);
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"channel0_type",2);
   obs_data_set_string(cfg,"channel0_source",obs_source_get_name(window));
   obs_data_set_bool(cfg,"param_environment_transparent",true);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   auto windowOnly=apply(1,0,0,0,1),windowPanel=apply(1,1,0,0,1);
   bool windows=windowOnly.size()==full.size()&&windowPanel.size()==full.size();
   if(windows)windows&=windowOnly[center+3]>100&&windowOnly[center+3]<155&&windowPanel[center+3]==255;
   cfg=obs_source_get_settings(effect);obs_data_set_int(cfg,"channel0_type",0);
   obs_data_set_bool(cfg,"param_environment_transparent",false);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   obs_source_dec_showing(window);obs_source_remove(window);obs_source_release(window);
   auto*pcm=obs_source_create("hs_audit_pcm","Spatial test tone",nullptr,nullptr);
   obs_source_inc_showing(pcm);obs_set_output_source(1,pcm);
   cfg=obs_source_get_settings(effect);
   obs_data_set_string(cfg,"audio_source",obs_source_get_name(pcm));
   obs_data_set_bool(cfg,"enable_sound",true);
   obs_data_set_int(cfg,"input_mode",0);
   obs_data_set_double(cfg,"param_music_fov",30);
   obs_source_update(effect,cfg);obs_data_release(cfg);
   apply(1,1,0,0,0);
   double phase=0;
   auto pcmFrame=[&](bool tone,int frames){
     Frame out;
     for(int k=0;k<frames;k++){
       std::array<float,1024> l{},r{};
       for(size_t j=0;j<l.size();j++){
         l[j]=r[j]=tone?0.8f*std::sin(phase):0.0f;phase+=6.283185307179586*94.0/48000.0;
         if(phase>6.283185307179586)phase-=6.283185307179586;
       }
       obs_source_audio data{};data.frames=l.size();data.samples_per_sec=48000;data.speakers=SPEAKERS_STEREO;
       data.format=AUDIO_FORMAT_FLOAT_PLANAR;data.timestamp=os_gettime_ns();
       data.data[0]=(const uint8_t*)l.data();data.data[1]=(const uint8_t*)r.data();
       obs_source_output_audio(pcm,&data);drainUI();out=capture(base);std::this_thread::sleep_for(24ms);
     }
     return out;
   };
   auto silent=pcmFrame(false,25),loud=pcmFrame(true,65);
   setFloat("param_music_fov",0);
   auto disabled=pcmFrame(true,20);
   bool music=silent==full&&loud.size()==full.size()&&loud!=silent&&disabled==full;
   cfg=obs_source_get_settings(effect);obs_data_set_string(cfg,"audio_source","");
   obs_source_update(effect,cfg);obs_data_release(cfg);
   obs_set_output_source(1,nullptr);obs_source_dec_showing(pcm);obs_source_remove(pcm);obs_source_release(pcm);
   std::cout<<"SPATIAL_STUDIO shadows="<<shadows<<" darkened="<<darkened<<" spill="<<lighting<<" no_depth="<<noDepth<<" windows="<<windows<<" music="<<music<<std::endl;
   behavior=pixels&&dry==reference&&room!=full&&shifted!=full&&turned!=full&&fallback==full&&panorama&&reflection&&transparent&&order&&off==full&&noLayer==full&&orbit&&atlas&&curve&&crossOrder&&alphaConvention&&shadows&&lighting&&noDepth&&windows&&music&&fourLayers;
   std::cout<<"SPATIAL_STUDIO layer_order="<<order<<" missing_layer="<<(noLayer==full)<<" orbit="<<orbit<<std::endl;
   std::cout<<"SPATIAL_STUDIO panorama="<<panorama<<" reflection="<<reflection<<" source_alpha="<<transparent<<std::endl;
   std::cout<<"SPATIAL_STUDIO dry="<<(dry==reference)<<" alpha="<<pixels<<" translation="<<(shifted!=full)<<" yaw="<<(turned!=full)<<" fallback="<<(fallback==full)<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="filter.matte_monitor.effect"&&state=="succeeded"){
   obs_source_filter_remove(base,effect);
   auto*cfg=obs_data_create();obs_data_set_bool(cfg,"alpha_fixture",true);
   auto*alpha=obs_source_create("hs_audit_input","Audit alpha",cfg,nullptr);obs_data_release(cfg);
   obs_source_inc_showing(alpha);obs_set_output_source(0,alpha);
   auto alphaRef=capture(alpha);
   obs_source_filter_add(alpha,effect);
   auto apply=[&](int mode,double mix){
     auto*cfg=obs_source_get_settings(effect);
     obs_data_set_int(cfg,"param_view_channel",3);obs_data_set_int(cfg,"param_output_mode",mode);
     obs_data_set_double(cfg,"param_effect_mix",mix);
     obs_source_update(effect,cfg);obs_data_release(cfg);
     Frame out;for(int i=0;i<12;i++){drainUI();out=capture(alpha);std::this_thread::sleep_for(25ms);}return out;
   };
   auto preserved=apply(0,1), diagnostic=apply(1,1), bypass=apply(1,0);
   bool pixels=diagnostic.size()==alphaRef.size()&&preserved.size()==alphaRef.size()&&alphaRef.size()==W*H*4;
   if(pixels){
     for(unsigned x:{W/6,W/2,5*W/6}){
       size_t i=(H/2*W+x)*4;
       const int a=alphaRef[i+3];
       pixels&=preserved[i+3]==a&&diagnostic[i+3]==255;
       for(int c=0;c<3;c++)pixels&=abs(int(diagnostic[i+c])-a)<=3;
       std::cout<<"MATTE_ALPHA x="<<x<<" ref="<<a<<" diag="<<int(diagnostic[i])<<","<<int(diagnostic[i+3])<<std::endl;
     }
     pixels&=alphaRef[(H/2*W+W/6)*4+3]==0&&alphaRef[(H/2*W+W/2)*4+3]>0&&alphaRef[(H/2*W+W/2)*4+3]<255;
   }
   behavior&=pixels&&bypass==alphaRef;
   std::cout<<"MATTE_ALPHA bypass="<<(bypass==alphaRef)<<" pixels="<<pixels<<" PASS="<<behavior<<std::endl;
   obs_source_filter_remove(alpha,effect);obs_set_output_source(0,base);
   obs_source_dec_showing(alpha);obs_source_remove(alpha);obs_source_release(alpha);
   obs_source_filter_add(base,effect);
 }
 if((file.filename()=="filter.hue_correct.effect"||file.filename()=="filter.despill.effect"||file.filename()=="filter.corner_pin.effect")&&state=="succeeded"){
   const auto name=file.filename().string();
   auto apply=[&](double mix,int mode){
     auto*cfg=obs_source_get_settings(effect);
     obs_data_set_double(cfg,"param_effect_mix",mix);
     if(name=="filter.hue_correct.effect"){
       obs_data_set_double(cfg,"param_hue_center",120);
       obs_data_set_double(cfg,"param_hue_width",30);
       obs_data_set_double(cfg,"param_hue_feather",10);
       obs_data_set_double(cfg,"param_saturation",mode==1?0:1);
       obs_data_set_double(cfg,"param_hue_shift",mode==2?120:0);
     }else if(name=="filter.despill.effect"){
       obs_data_set_int(cfg,"param_screen_color",mode==2?1:0);
       obs_data_set_double(cfg,"param_strength",mode==0?0:1);
     }else{
       obs_data_set_double(cfg,"param_tl_x",mode==0?0:0.25);
       obs_data_set_double(cfg,"param_tr_x",mode==0?1:mode==2?0.25:0.75);
       obs_data_set_double(cfg,"param_bl_x",mode==0||mode==3?0:0.25);
       obs_data_set_double(cfg,"param_br_x",mode==0||mode==3?1:mode==2?0.25:0.75);
     }
     obs_source_update(effect,cfg);obs_data_release(cfg);
     Frame out;for(int i=0;i<12;i++){drainUI();out=capture(base);std::this_thread::sleep_for(25ms);}return out;
   };
   auto neutral=apply(1,0),bypass=apply(0,1),active=apply(1,1);
   bool pixels=active.size()==reference.size()&&reference.size()==W*H*4;
   size_t selected=0,untouched=0;
   if(pixels&&name=="filter.corner_pin.effect"){
     auto outside=(H/2*W+W/8)*4,inside=(H/2*W+3*W/8)*4,src=(H/2*W+W/4)*4;
     pixels=active[outside+3]==0&&active[inside+3]==255&&abs(int(active[inside])-int(reference[src]))<=4&&apply(1,2)==reference;
     auto perspective=apply(1,3);
     // For this trapezoid, (u,v)=(.25,.5) maps to (1/3,1/3), not the affine midpoint.
     size_t dst=(H/3*W+W/3)*4, expected=(H/2*W+W/4)*4;
     pixels&=perspective.size()==reference.size();
     if(perspective.size()==reference.size())
       pixels&=perspective[dst+3]==255&&abs(int(perspective[dst])-int(reference[expected]))<=5&&abs(int(perspective[dst+1])-int(reference[expected+1]))<=5;
     // Independent closed-form inverse for top half-width trapezoid:
     // u=(2*x+0.5*y-0.5)/(1+y), v=2*y/(1+y).
     // Compare a grid well away from source borders and checker edges.
     size_t tested=0;
     if(perspective.size()==reference.size()){
       for(unsigned y=4;y<H-4;y+=4)for(unsigned x=4;x<W-4;x+=4){
         const double dx=(x+.5)/W,dy=(y+.5)/H;
         const double u=(2*dx+.5*dy-.5)/(1+dy),v=2*dy/(1+dy);
         const size_t i=(y*W+x)*4;
         if(u<-.02||u>1.02){
           pixels&=perspective[i+3]==0;tested++;
         }else if(u>.02&&u<.98&&v>.02&&v<.98){
           const int red=int(255*(u*W-.5)/(W-1)+.5);
           const int green=int(255*(v*H-.5)/(H-1)+.5);
           pixels&=perspective[i+3]==255&&abs(int(perspective[i])-red)<=4&&abs(int(perspective[i+1])-green)<=4;tested++;
         }
       }
     }
     pixels&=tested>500&&apply(1,0)==reference&&apply(1,3)==perspective;
     std::cout<<"CORNER_PERSPECTIVE grid="<<tested<<" PASS="<<pixels<<std::endl;
   }else if(pixels){
     for(size_t i=0;i+3<reference.size();i+=4){
       int r=reference[i],g=reference[i+1],b=reference[i+2];
       pixels&=active[i+3]==reference[i+3];
       if(name=="filter.despill.effect"){
         pixels&=abs(int(active[i+1])-std::min(g,std::max(r,b)))<=3&&abs(int(active[i])-r)<=3&&abs(int(active[i+2])-b)<=3;
       }else if(g>r+100&&g>b+100&&abs(r-b)<12){
         selected++;pixels&=abs(int(active[i])-int(active[i+1]))<=3&&abs(int(active[i+2])-int(active[i+1]))<=3;
       }else if(r>g+100&&r>b+100){
         untouched++;for(int c=0;c<3;c++)pixels&=abs(int(active[i+c])-int(reference[i+c]))<=3;
       }
     }
     if(name=="filter.hue_correct.effect"){
       pixels&=selected>10&&untouched>10;
       auto rotated=apply(1,2);pixels&=rotated.size()==reference.size();
       if(rotated.size()==reference.size()){
         for(size_t i=0;i+3<reference.size();i+=4){
           int r=reference[i],g=reference[i+1],b=reference[i+2];
           if(g>r+100&&g>b+100&&abs(r-b)<12){
             pixels&=abs(int(rotated[i])-b)<=3&&abs(int(rotated[i+1])-r)<=3&&abs(int(rotated[i+2])-g)<=3;
           }
         }
       }
     }else{
       auto blue=apply(1,2);pixels&=blue.size()==reference.size();
       if(blue.size()==reference.size()){
         for(size_t i=0;i+3<reference.size();i+=4){
           int r=reference[i],g=reference[i+1],b=reference[i+2];
           pixels&=abs(int(blue[i+2])-std::min(b,std::max(r,g)))<=3&&abs(int(blue[i])-r)<=3&&abs(int(blue[i+1])-g)<=3&&blue[i+3]==reference[i+3];
         }
       }
     }
   }
   behavior=neutral==reference&&bypass==reference&&pixels&&active!=reference;
   std::cout<<"COMPOSITE_NEXT "<<name<<" neutral="<<(neutral==reference)<<" bypass="<<(bypass==reference)<<" pixels="<<pixels<<" selected="<<selected<<" untouched="<<untouched<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="source.noise_atelier.effect"&&state=="succeeded"){
   auto apply=[&](int mode,double z,double w,double warp,int octaves,double seed=7.0){
     auto*cfg=obs_source_get_settings(effect);
     obs_data_set_int(cfg,"param_noise_mode",mode);
     obs_data_set_double(cfg,"param_slice_z",z);
     obs_data_set_double(cfg,"param_slice_w",w);
     obs_data_set_double(cfg,"param_warp",warp);
     obs_data_set_double(cfg,"param_speed",0);
     obs_data_set_int(cfg,"param_octaves",octaves);
     obs_data_set_double(cfg,"param_seed_offset",seed);
     obs_data_set_int(cfg,"param_palette_mode",0);
     obs_source_update(effect,cfg);obs_data_release(cfg);
     Frame out;for(int i=0;i<12;i++){drainUI();out=capture(effect);std::this_thread::sleep_for(25ms);}return out;
   };
   auto a=apply(0,.25,.25,0,3),z=apply(0,1.25,.25,0,3),w=apply(0,.25,1.25,0,3);
   auto ridged=apply(1,.25,.25,0,3),cell=apply(2,.25,.25,0,3),warped=apply(0,.25,.25,.8,3);
   auto detail=apply(0,.25,.25,0,1),again=apply(0,.25,.25,0,3);
   auto d3=apply(3,.25,.25,0,3),d3z=apply(3,1.25,.25,0,3),d3w=apply(3,.25,1.25,0,3);
   auto seed=apply(0,.25,.25,0,3,13),left=apply(0,.999,.25,0,3),right=apply(0,1.001,.25,0,3);
   double seam=0;
   if(left.size()==right.size()&&!left.empty()){
     for(size_t i=0;i<left.size();i+=4)seam+=abs(int(left[i])-int(right[i]));
     seam/=left.size()/4;
   }else seam=255;
   auto good=[](const Frame& f){
     if(f.size()!=W*H*4)return false;
     unsigned lo=255,hi=0;for(size_t i=0;i<f.size();i+=4){
       if(f[i+3]!=255||abs(int(f[i])-int(f[i+1]))>1||abs(int(f[i])-int(f[i+2]))>1)return false;
       lo=std::min(lo,unsigned(f[i]));hi=std::max(hi,unsigned(f[i]));
     }return hi-lo>25;
   };
   behavior=good(a)&&good(z)&&good(w)&&good(ridged)&&good(cell)&&good(warped)&&good(detail)&&a!=z&&a!=w&&a!=ridged&&a!=cell&&a!=warped&&a!=detail&&a==again&&good(d3)&&good(d3z)&&d3!=d3z&&d3==d3w&&good(seed)&&a!=seed&&seam<3;
   std::cout<<"NOISE_ATELIER z="<<(a!=z)<<" w="<<(a!=w)<<" ridged="<<(a!=ridged)<<" cellular="<<(a!=cell)<<" warp="<<(a!=warped)<<" octaves="<<(a!=detail)<<" repeat="<<(a==again)<<" 3d_z="<<(d3!=d3z)<<" 3d_w_invariant="<<(d3==d3w)<<" seed="<<(a!=seed)<<" seam="<<seam<<" PASS="<<behavior<<std::endl;
 }
 if((file.filename().string().find(".diffusion_")!=std::string::npos||file.filename().string().find(".numo_")!=std::string::npos||file.filename()=="filter.palette_vote.effect"||file.filename().string().find(".taiko_")!=std::string::npos||file.filename().string().find(".foundry_")!=std::string::npos||file.filename().string().find(".lookdev_")!=std::string::npos||file.filename().string().find(".stratos_")!=std::string::npos||file.filename().string().find(".latent_")!=std::string::npos||file.filename().string().find(".cel_")!=std::string::npos)&&state=="succeeded"){
   auto find=[](auto&& self,obs_properties_t* root,const std::string& key)->obs_property_t*{
     if(!root)return nullptr;
     for(auto*p=obs_properties_first(root);p;obs_property_next(&p)){
       if(key==obs_property_name(p))return p;
       if(obs_property_get_type(p)==OBS_PROPERTY_GROUP)
         if(auto*child=self(self,obs_property_group_content(p),key))return child;
     }
     return nullptr;
   };
   std::ifstream text(file);std::string line;std::regex control(R"(^uniform float ([A-Za-z_][A-Za-z_0-9]*);.*@default )");
   int expected=0,found=0;
   while(std::getline(text,line)){std::smatch m;if(std::regex_search(line,m,control)){
     ++expected;if(find(find,props,"param_"+m[1].str()))++found;
   }}
   behavior&=expected>=(file.filename().string().find(".foundry_")!=std::string::npos?4:5)&&found==expected&&max>min&&opaque==W*H;
   if(file.filename()=="source.lookdev_splat_bokeh.effect"){
     auto* shape=find(find,props,"param_aperture_shape");
     behavior&=shape&&obs_property_visible(shape)&&obs_property_get_type(shape)==OBS_PROPERTY_LIST;
   }
   if(!source){
     if(file.filename()!="filter.lookdev_kinetic_bloom.effect"&&file.filename()!="filter.cel_residual.effect")behavior&=changed>W*H/20;
     auto updateMix=[&](double value){auto*d=obs_source_get_settings(effect);obs_data_set_double(d,"param_effect_mix",value);obs_source_update(effect,d);obs_data_release(d);};
     auto wait=[&](obs_source_t* src){Frame f;for(int i=0;i<12;i++){drainUI();f=capture(src);std::this_thread::sleep_for(20ms);}return f;};
     if(file.filename()=="filter.lookdev_kinetic_bloom.effect"){
       // The ordinary ramp is below the gradient gate. Test a hard edge
       // independently and require untouched regions far from the edge.
       bool gate=frame==reference;
       auto*d=obs_data_create();obs_data_set_bool(d,"lookdev_edge_fixture",true);
       auto*edge=obs_source_create("hs_audit_input","Lookdev hard edge",d,nullptr);obs_data_release(d);
       obs_source_inc_showing(edge);auto dry=capture(edge);
       obs_source_filter_remove(base,effect);obs_source_filter_add(edge,effect);obs_set_output_source(0,edge);
       auto wet=wait(edge);
       bool valid=wet.size()==dry.size()&&dry.size()==W*H*4;
       size_t edge_changes=0,far_changes=0;
       if(valid)for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
         const auto i=(y*W+x)*4;
         if(!std::equal(wet.begin()+i,wet.begin()+i+4,dry.begin()+i)){
           if(std::abs(int(x)-int(W/2))>10)++far_changes;
           else ++edge_changes;
         }
       }
       updateMix(0);bool dry_ok=wait(edge)==dry;updateMix(1);
       obs_source_filter_remove(edge,effect);obs_set_output_source(0,base);
       obs_source_dec_showing(edge);obs_source_remove(edge);obs_source_release(edge);
       obs_source_filter_add(base,effect);
       bool ok=gate&&valid&&edge_changes>0&&far_changes==0&&dry_ok;
       behavior&=ok;
       std::cout<<"LOOKDEV_KINETIC quiet="<<gate<<" edge_changed="<<edge_changes<<" far_changed="<<far_changes<<" dry="<<dry_ok<<" PASS="<<ok<<std::endl;
     }
     if(file.filename()=="filter.cel_residual.effect"){
       // A bounded residual must not be forced to modify an already
       // sharp ramp/checkerboard. Exercise partially blurred contours.
       auto*d=obs_data_create();obs_data_set_bool(d,"cel_soft_edges",true);
       auto*edge=obs_source_create("hs_audit_input","Cel soft edge fixture",d,nullptr);obs_data_release(d);
       obs_source_inc_showing(edge);auto dry=capture(edge);
       obs_source_filter_remove(base,effect);obs_source_filter_add(edge,effect);obs_set_output_source(0,edge);
       auto wet=wait(edge);
       size_t sharpened=0,overshoot=0;bool valid=wet.size()==dry.size()&&dry.size()==W*H*4;
       for(unsigned y=0;valid&&y<H;y++)for(unsigned x=0;x<W;x++){
        auto i=(y*W+x)*4;int v=wet[i],c=dry[i];
        int left=dry[(y*W+(x?x-1:0))*4],right=dry[(y*W+std::min(x+1,W-1))*4];
        overshoot+=v<std::min({left,c,right})-1||v>std::max({left,c,right})+1;
        sharpened+=std::abs(v-c)>2;
       }
       updateMix(0);bool dry_ok=wait(edge)==dry;updateMix(1);
       obs_source_filter_remove(edge,effect);obs_set_output_source(0,base);
       obs_source_dec_showing(edge);obs_source_remove(edge);obs_source_release(edge);
       obs_source_filter_add(base,effect);
       bool ok=valid&&sharpened>W*H/20&&overshoot==0&&dry_ok;
       behavior&=ok;
       std::cout<<"CEL_SOFT_EDGE changed="<<sharpened<<" overshoot="<<overshoot<<" dry="<<dry_ok<<" PASS="<<ok<<std::endl;
     }
     if(file.filename()=="filter.foundry_harmonizer.effect"){
       auto*d=obs_source_get_settings(effect);obs_data_set_double(d,"param_max_deviation",.02);obs_source_update(effect,d);obs_data_release(d);
       auto bounded=wait(base);bool budget=bounded.size()==reference.size()&&!reference.empty();
       for(size_t i=0;budget&&i<reference.size();i+=4){
         double sum=0;for(int c=0;c<3;c++){double v=(double(bounded[i+c])-reference[i+c])/255.;sum+=v*v;}
         budget&=std::sqrt(sum)<=.02+2./255.;
       }
       behavior&=budget;
       std::cout<<"FOUNDRY_BUDGET PASS="<<budget<<std::endl;
     }
     updateMix(0);behavior&=wait(base)==reference;
     updateMix(1);
     auto*d=obs_data_create();obs_data_set_bool(d,"premul_fixture",true);
     auto*alpha=obs_source_create("hs_audit_input","Taiko alpha",d,nullptr);obs_data_release(d);
     obs_source_inc_showing(alpha);auto dry=capture(alpha);
     obs_source_filter_remove(base,effect);obs_source_filter_add(alpha,effect);obs_set_output_source(0,alpha);
     auto wet=wait(alpha);
     bool alpha_ok=wet.size()==dry.size()&&!dry.empty();
     for(size_t i=3;alpha_ok&&i<dry.size();i+=4)alpha_ok&=wet[i]==dry[i];
     updateMix(0);bool alpha_dry=wait(alpha)==dry;
     behavior&=alpha_ok&&alpha_dry;
     obs_source_filter_remove(alpha,effect);obs_set_output_source(0,base);
     obs_source_dec_showing(alpha);obs_source_remove(alpha);obs_source_release(alpha);
     obs_source_filter_add(base,effect);
     std::cout<< "COLLECTION_FILTER "<<file.filename().string()<<" alpha="<<alpha_ok<<" alpha_dry="<<alpha_dry<<std::endl;
   }
   std::cout<< "COLLECTION_CONTROLS "<<file.filename().string()<<" "<<found<<"/"<<expected<<" PASS="<<behavior<<std::endl;
 }
 if(file.filename()=="filter.anime4k_restore.effect"||file.filename()=="filter.anime4k_soft.effect"){
  behavior=state=="succeeded"&&animeReference(reference,frame,file.filename()=="filter.anime4k_restore.effect"?anime_restore:anime_soft);
  auto update=[&](double mix){auto*d=obs_source_get_settings(effect);obs_data_set_double(d,"param_effect_mix",mix);obs_source_update(effect,d);obs_data_release(d);};
  auto wait=[&](obs_source_t*src){Frame f;for(int i=0;i<12;i++){drainUI();f=capture(src);std::this_thread::sleep_for(20ms);}return f;};
  update(0);bool bypass=wait(base)==reference;update(1);
  auto*d=obs_data_create();obs_data_set_bool(d,"premul_fixture",true);
  auto*alpha=obs_source_create("hs_audit_input","Anime4K alpha",d,nullptr);obs_data_release(d);obs_source_inc_showing(alpha);
  auto dry=capture(alpha);obs_source_filter_remove(base,effect);obs_source_filter_add(alpha,effect);obs_set_output_source(0,alpha);
  bool transparent=wait(alpha)==dry&&!dry.empty();
  obs_source_filter_remove(alpha,effect);obs_set_output_source(0,base);obs_source_dec_showing(alpha);obs_source_remove(alpha);obs_source_release(alpha);obs_source_filter_add(base,effect);
  behavior&=bypass&&transparent;
  std::cout<<"ANIME4K_BYPASS dry="<<bypass<<" translucent="<<transparent<<" PASS="<<behavior<<std::endl;
 }
 // Capture verified native output for the three optical catalog entries.
 // The optional stills never substitute for the regular contract checks.
 if(const char* directory=std::getenv("HS_OPTICAL_PREVIEW_DIR");
    directory&&state=="succeeded"&&argc==4&&
    (file.filename()=="optical_halation.effect"||file.filename()=="source.lookdev_splat_bokeh.effect"||
     file.filename()=="filter.xmas_hearth_halation.effect")){
  Frame preview=frame;
  if(!source){
   auto*d=obs_data_create();obs_data_set_bool(d,"optical_preview_fixture",true);
   auto*lights=obs_source_create("hs_audit_input","Optical preview fixture",d,nullptr);
   obs_data_release(d);
   preview.clear();
   if(lights){
    obs_source_inc_showing(lights);obs_source_filter_remove(base,effect);
    obs_source_filter_add(lights,effect);obs_set_output_source(0,lights);
    auto*params=obs_source_get_settings(effect);
    if(file.filename()=="optical_halation.effect"){
     obs_data_set_double(params,"param_diffraction_strength",1.2);
     obs_data_set_double(params,"param_diffraction_length",20.);
     obs_data_set_double(params,"param_bloom_intensity",1.4);
    }else{
     obs_data_set_double(params,"param_effect_mix",1.);
     obs_data_set_double(params,"param_bloom_strength",1.3);
    }
    obs_source_update(effect,params);obs_data_release(params);
    for(int i=0;i<12;i++){drainUI();preview=capture(lights);std::this_thread::sleep_for(20ms);}
    obs_source_filter_remove(lights,effect);obs_set_output_source(0,base);
    obs_source_dec_showing(lights);obs_source_remove(lights);obs_source_release(lights);
    obs_source_filter_add(base,effect);
   }
  }
  bool saved=preview.size()==W*H*4;
  if(saved){
   // Encoding/output stays outside the graphics lock.
   std::ofstream out(fs::path(directory)/(file.stem().string()+".ppm"),std::ios::binary);
   out<<"P6\n"<<W<<" "<<H<<"\n255\n";
   for(size_t i=0;i<preview.size();i+=4)out.write(reinterpret_cast<const char*>(preview.data()+i),3);
   out.close();saved=bool(out);
  }
  behavior&=saved;
  std::cout<<"SHIPPED_OPTICAL_PREVIEW "<<file.filename().string()<<" PASS="<<saved<<std::endl;
 }
 bool ok=state=="succeeded"&&frame.size()==W*H*4&&inputs&&fallback&&defaults&&behavior;
 std::replace(detail.begin(),detail.end(),'\n',' ');
 std::ostringstream record;
 record<<"SHIPPED "<<file.filename().string()<<" role="<<(source?"source":"filter")<<" compile="<<state
 <<" audio="<<visible("audio_source")<<" sight="<<visible("sight_tracking_channel")
 <<" textures="<<visible("channel0_group")<<visible("channel1_group")<<visible("channel2_group")<<visible("channel3_group")
 <<" inputs="<<inputs<<" fallback="<<fallback<<" defaults="<<defaults<<" pixels="<<pixels<<" alpha="<<opaque<<" range="<<min<<":"<<max<<" changed="<<changed<<" PASS="<<ok<<" "<<detail<<'\n';
 // Emit one record under the stdio stream lock, not several interleavable insertions.
 const auto row=record.str();
 std::fwrite(row.data(),1,row.size(),stdout); std::fflush(stdout);
 all&=ok;obs_properties_destroy(props);obs_set_output_source(0,nullptr);
 if(source)obs_source_dec_showing(effect);else obs_source_filter_remove(base,effect);
 obs_source_remove(effect);obs_source_release(effect);drainUI();obs_wait_for_destroy_queue();
 }
 obs_source_dec_showing(base);obs_source_remove(base);obs_source_release(base);drainUI();obs_wait_for_destroy_queue();obs_shutdown();
 std::cout<<"SHIPPED_TOTAL "<<files.size()<<" PASS="<<all<<std::endl;return all?0:1;
}
