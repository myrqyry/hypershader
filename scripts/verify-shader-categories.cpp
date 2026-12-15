#include "shader/shader_categories.h"
#include <string>
#include <iostream>
static int fails=0;
static void check(bool ok,const char*name) {
 if(!ok){std::cerr<<"FAIL "<<name<<"\n";fails++;}
}
int main(){
 char category[160];
 check(hs_shader_category_for("root/shabon/source.shabon_aurora_waves.effect","Source / Shabon / Aurora Waves",false,category,sizeof(category)) &&
       std::string(category)=="collection:shabon","Shabon collection");
 check(hs_shader_category_for("root/rikiya/rikiya_202401.effect","Filter / Rikiya / 202401",false,category,sizeof(category)) &&
       std::string(category)=="collection:rikiya","Rikiya collection");
 check(hs_shader_category_for("root/plasma.effect","Source / Plasma",false,category,sizeof(category)) &&
       std::string(category)=="source","Source role");
 check(hs_shader_category_for("root/pframe_drift.effect","Filter / P-Frame Drift",false,category,sizeof(category)) &&
       std::string(category)=="filter","Filter role");
 check(hs_shader_category_for("/user/presets/my.effect","Filter / My",true,category,sizeof(category)) &&
       std::string(category)=="user","User preset");
 check(hs_shader_category_matches("source","root/shabon/source.shabon_aurora_waves.effect","Source / Shabon / Aurora Waves",false),"Shabon also in Source");
 check(hs_shader_category_matches("collection:shabon","root/shabon/source.shabon_aurora_waves.effect","Source / Shabon / Aurora Waves",false),"Shabon collection matches");
 check(!hs_shader_category_matches("collection:rikiya","root/shabon/source.shabon_aurora_waves.effect","Source / Shabon / Aurora Waves",false),"No collection crossover");
 check(!hs_shader_category_matches("filter","root/shabon/source.shabon_aurora_waves.effect","Source / Shabon / Aurora Waves",false),"Role separates source");
 check(hs_shader_category_matches("all","root/shabon/source.shabon_aurora_waves.effect","Source / Shabon / Aurora Waves",false),"All includes all");
 check(hs_shader_category_matches("user","/user/presets/test.effect","Filter / Test",true),"User presets group");
 check(!hs_shader_category_matches("user","root/pframe_drift.effect","Filter / P-Frame Drift",false),"User excludes built-in");
 check(hs_shader_category_display_name("collection:shabon",category,sizeof(category)) &&
       std::string(category)=="Shabon FX","Shabon display name");
 check(hs_shader_category_display_name("collection:rikiya",category,sizeof(category)) &&
       std::string(category)=="Rikiya","Rikiya display name");
 check(hs_shader_category_display_name("collection:my_fx",category,sizeof(category)) &&
       std::string(category)=="My Fx","Generic collection");
 check(hs_shader_category_item_label("collection:shabon","Source / Shabon / Aurora Waves",category,sizeof(category)) &&
       std::string(category)=="Aurora Waves","Collection strips prefix");
 check(hs_shader_category_item_label("filter","Filter / Rikiya / 202401",category,sizeof(category)) &&
       std::string(category)=="Rikiya / 202401","Role strips prefix");
 check(hs_shader_category_item_label("all","Source / Plasma",category,sizeof(category)) &&
       std::string(category)=="Source / Plasma","All retains role");
 check(hs_shader_category_for("root/tessera/filter.tessera_depth_dolly.effect","Filter / Tessera / Depth Dolly",false,category,sizeof(category)) &&
       std::string(category)=="collection:tessera","Tessera collection");
 check(hs_shader_category_display_name("collection:tessera",category,sizeof(category)) &&
       std::string(category)=="Tessera","Tessera display name");
 const char *depth="root/tessera/filter.tessera_depth_dolly.effect";
 const char *depthLabel="Filter / Tessera / Depth Dolly";
 check(hs_shader_category_matches("filter",depth,depthLabel,false),"Depth stays a filter");
 check(hs_shader_category_matches("collection:tessera",depth,depthLabel,false),"Collection retained");
 check(hs_shader_category_matches("all",depth,depthLabel,false),"All retains depth");
 check(hs_shader_category_matches("source","root/source.audio_spectrum_orbit.effect","Source / Audio Spectrum Orbit",false),"Audio stays a source");
 check(hs_shader_category_matches("transition","root/transitionfx/transition.tfx_texture_mask.effect","Transition / Texture Mask",false),"Mask stays a transition");
 check(!hs_shader_category_matches("requires-inputs",depth,depthLabel,false),"Old category removed");
 check(hs_shader_plugin_flags(depth)==HS_SHADER_PLUGIN_SIGHT,"Depth requires Sight");
 check(hs_shader_plugin_flags("root/filter.crowd_glow.effect")==HS_SHADER_PLUGIN_TIMELINE,"Crowd requires Timeline");
 check(hs_shader_plugin_flags("root/beauty-studio/filter.bright_eyes.effect")==0,"Native face inference is not external plugin");
 check(hs_shader_plugin_flags("root/filter.temporal_ghosts.effect")==0,"Optional Sight isolation not required");
 check(hs_shader_plugin_flags("root/source.audio_spectrum_orbit.effect")==0,"Native audio is not external plugin");
 check(hs_shader_plugin_flags("root/transitionfx/transition.tfx_texture_mask.effect")==0,"Texture is not external plugin");
 check(hs_shader_plugin_flags("root/source.artwork_atmosphere.effect")==0,"Optional artwork palette not required");
 check(hs_shader_plugin_matches("sight",HS_SHADER_PLUGIN_SIGHT|HS_SHADER_PLUGIN_TIMELINE),"Combined flags");
 check(!hs_shader_plugin_matches("none",HS_SHADER_PLUGIN_SIGHT),"No plugins excludes required");
 check(!hs_shader_plugin_matches("timeline",HS_SHADER_PLUGIN_SIGHT),"Plugin filters distinct");
 check(hs_shader_plugin_matches("all",HS_SHADER_PLUGIN_SIGHT),"All retains required");
 std::cout<<"CATEGORY_NAMING_UNIT PASS="<<(fails==0)<<" checks=36\n";
 return fails?1:0;
}
