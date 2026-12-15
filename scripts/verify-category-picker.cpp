// Native libobs category picker integration, including saved selection.
#include <obs.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <iostream>
#include <string>
#include <set>
#include <filesystem>
#include "shader/shader_display_name.h"
#include "shader/shader_categories.h"
using namespace std;
static bool check(bool ok,const string&name) {
 if(!ok)cerr<<"FAIL "<<name<<"\n";
 return ok;
}
static bool countPicker(obs_properties_t*p, obs_data_t*settings,
                        const char*category,size_t expected){
 auto* picker=obs_properties_get(p,"preset");
 const size_t n=picker?obs_property_list_item_count(picker):0;
 bool pass=n==expected+2 &&
      string(obs_data_get_string(settings,"shader_category"))==category;
 if(n>=2){
   pass &= obs_property_list_item_int(picker,0)==-1;
   pass &= string(obs_property_list_item_name(picker,n-1))=="Custom File...";
 }
 set<long long> ids;
 for(size_t i=1;i+1<n;i++)
   pass &= ids.insert(obs_property_list_item_int(picker,i)).second;
 cout<<"CATEGORY_PICKER "<<category<<" effects="<<(n>=2?n-2:0)
     <<" expected="<<expected<<" PASS="<<pass<<"\n";
 return check(pass,category);
}
static bool tesseraPicker(obs_properties_t*props,obs_data_t*settings){
 bool good=true;
 auto*category=props?obs_properties_get(props,"shader_category"):nullptr;
 auto*preset=props?obs_properties_get(props,"preset"):nullptr;
 if(!category||!preset)return false;
     bool tessera=false;
     for(size_t i=0;i<obs_property_list_item_count(category);i++)
       tessera |= string(obs_property_list_item_name(category,i))=="Tessera";
     good &=check(tessera,"Tessera collection category");
     obs_data_set_string(settings,"shader_category","collection:tessera");
     good &=check(obs_property_modified(category,settings),"Tessera category callback");
     set<string> expected={"Depth Dolly","Parallax Orbit","Spatial Puppet","Chromatic Geometry",
       "Depth Fracture","Depth Stipple","Spatial Dissolve","Tracking Ink","Surface Memory","Geometry Trails",
       "Point Cloud","Subject Choreography","Perspective Morph","Temporal Sculpture"};
     long long dolly=0;
     for(size_t i=1;i+1<obs_property_list_item_count(preset);i++){
       string label=obs_property_list_item_name(preset,i);
       if(label=="Depth Dolly")dolly=obs_property_list_item_int(preset,i);
       expected.erase(label);
     }
     good &=check(expected.empty()&&dolly!=0,"All fourteen Tessera presets visible");
     obs_data_set_int(settings,"preset",dolly);
     good &=check(obs_property_modified(preset,settings),"Select Depth Dolly");
     good &=check(string(obs_data_get_string(settings,"shader_file")).find("tessera/filter.tessera_depth_dolly.effect")!=string::npos,
       "Tessera selection resolves exact file");
     cout<<"CATEGORY_PICKER_TESSERA all="<<expected.empty()<<" selected="<<(dolly!=0)<<"\n";

 cout<<"CATEGORY_TESSERA_NATIVE PASS="<<good<<"\n";
 return good;
}
struct CatalogCounts{
 size_t all=0,source=0,filter=0,transition=0,shabon=0,rikiya=0,inputs=0;
};
static CatalogCounts countActualShaders(const std::filesystem::path&data) {
 namespace fs=std::filesystem;
 CatalogCounts counts;
 const auto root=data/"shaders";
 auto visit=[&](const fs::path&dir,const string&relative) {
   if(!fs::exists(dir))return;
   for(const auto&ent:fs::directory_iterator(dir)) {
     if(!ent.is_regular_file() || ent.is_symlink() ||
        ent.path().extension()!=".effect")continue;
     string path=relative.empty()?ent.path().filename().string():
         relative+"/"+ent.path().filename().string();
     char label[512];
     if(!hs_shader_display_label_from_file(label,sizeof(label),path.c_str(),
                                            ent.path().c_str()))continue;
     string name(label);
     counts.all++;
     {
       if(name.rfind("Source / ",0)==0)counts.source++;
       if(name.rfind("Filter / ",0)==0)counts.filter++;
       if(name.rfind("Transition / ",0)==0)counts.transition++;
     }
     if(relative=="root/shabon")counts.shabon++;
     if(relative=="root/rikiya")counts.rikiya++;
   }
 };
 visit(root,"");
 visit(root/"root","root");
 for(const auto&dir:fs::directory_iterator(root/"root"))
   if(dir.is_directory()&&!dir.is_symlink())
     visit(dir.path(),"root/"+dir.path().filename().string());
 return counts;
}
int main(int argc,char**argv) {
 const bool tesseraOnly=argc==4&&string(argv[3])=="--tessera";
 const bool inputsOnly=argc==4&&string(argv[3])=="--inputs";
 if(argc!=3&&!tesseraOnly&&!inputsOnly)return 2;
 if(!obs_startup("en-US",nullptr,nullptr))return 3;
 obs_video_info v{};
 v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
 v.base_width=240;v.base_height=136;v.output_width=240;v.output_height=136;
 v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS){obs_shutdown();return 4;}
 obs_module_t*module=nullptr;
 if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||
    !obs_init_module(module)){obs_shutdown();return 5;}
 if(tesseraOnly){
   auto*source=obs_source_create("hypershader_filter","Tessera picker",nullptr,nullptr);
   auto*settings=source?obs_source_get_settings(source):nullptr;
   auto*props=source?obs_source_properties(source):nullptr;
   bool good=settings&&tesseraPicker(props,settings);
   if(props)obs_properties_destroy(props);
   if(settings)obs_data_release(settings);
   if(source)obs_source_release(source);
   obs_shutdown();
   cout<<"CATEGORY_NATIVE_INTEGRATION PASS="<<good<<"\n";
   return good?0:1;
 }
 if(inputsOnly){
   bool good=true;
   const auto counts=countActualShaders(argv[2]);
   for(const char*kind:{"hypershader_filter","hypershader_source","hypershader_transition"}){
     auto*source=obs_source_create(kind,kind,nullptr,nullptr);
     auto*settings=source?obs_source_get_settings(source):nullptr;
     auto*props=source?obs_source_properties(source):nullptr;
     auto*category=props?obs_properties_get(props,"shader_category"):nullptr;
     auto*plugins=props?obs_properties_get(props,"shader_plugin_filter"):nullptr;
     auto*preset=props?obs_properties_get(props,"preset"):nullptr;
     if(!category||!plugins||!preset||!settings){good=false;continue;}
     const string role=string(kind)=="hypershader_filter"?"filter":string(kind)=="hypershader_source"?"source":"transition";
     const char*target=role=="filter"?"Depth Dolly":role=="source"?"Audio Spectrum Orbit":"Texture Mask";
     const char*pathPart=role=="filter"?"filter.tessera_depth_dolly.effect":role=="source"?"source.audio_spectrum_orbit.effect":"transition.tfx_texture_mask.effect";
     size_t total=role=="filter"?counts.filter:role=="source"?counts.source:counts.transition;
     size_t sight=role=="filter"?31:0,timeline=role=="filter"?1:0;
     auto contains=[&](const string&text){long long id=0;for(size_t i=1;i+1<obs_property_list_item_count(preset);i++)if(string(obs_property_list_item_name(preset,i)).find(text)!=string::npos)id=obs_property_list_item_int(preset,i);return id;};
     auto apply=[&](const char*filter,size_t n){obs_data_set_string(settings,"shader_plugin_filter",filter);return check(obs_property_modified(plugins,settings),"Dependency callback")&&countPicker(props,settings,role.c_str(),n);};
     auto id=contains(target);good&=check(id!=0,"Shader remains in original role");
     good&=countPicker(props,settings,role.c_str(),total);
     good&=apply("sight",sight);good&=check((contains(target)!=0)==(role=="filter"),"Role and Sight intersect");
     good&=apply("timeline",timeline);good&=check((contains("Crowd Glow")!=0)==(role=="filter"),"Role and Timeline intersect");
     good&=apply("none",total-sight-timeline);
     good&=check((contains(target)!=0)==(role!="filter"),"Native audio and texture remain no-plugin");
     good&=apply("all",total);
     if(id){
       obs_data_set_int(settings,"preset",id);
       good&=check(obs_property_modified(preset,settings),"Select original role effect");
       string path=obs_data_get_string(settings,"shader_file");
       good&=check(path.find(pathPart)!=string::npos,"Correct saved shader path");
       obs_data_set_string(settings,"shader_plugin_filter",role=="filter"?"none":"sight");
       good&=check(obs_property_modified(plugins,settings),"Browse excluding selected effect");
       good&=check(path==obs_data_get_string(settings,"shader_file")&&contains(target)==id,"Current shader preserved");
     }
     obs_properties_destroy(props);obs_data_release(settings);obs_source_release(source);
   }
   obs_shutdown();cout<<"CATEGORY_NATIVE_INTEGRATION PASS="<<good<<"\n";return good?0:1;
 }
 bool good=true;
 const auto count=countActualShaders(argv[2]);
 good &=check(count.all==count.source+count.filter+count.transition,
             "All installed shader files classified");
 // The curated public source intentionally excludes these legacy imports.
 // Retain the original real-import coverage whenever either is present.
 const bool legacyImports=count.shabon!=0||count.rikiya!=0;
 if(legacyImports)
   good &=check(count.shabon>=20 && count.rikiya>=50,
               "Real Shabon/Rikiya installations are scanned");
 else
   cout<<"CATEGORY_PICKER legacy_imports=absent (curated catalog)\n";
 for(const char*kind:{"hypershader_filter","hypershader_source","hypershader_transition"}){
   auto*source=obs_source_create(kind,kind,nullptr,nullptr);
   if(!source){cerr<<"FAILED_CREATE "<<kind<<"\n";good=false;continue;}
   cerr<<"CREATED_SOURCE "<<kind<<"\n";
   auto*settings=obs_source_get_settings(source);
   auto*props=obs_source_properties(source);
   auto*category=props?obs_properties_get(props,"shader_category"):nullptr;
   auto*preset=props?obs_properties_get(props,"preset"):nullptr;
   cerr<<"PROPERTIES "<<kind<<" "<<props<<" "<<category<<" "<<preset<<"\n";
   good &=check(category&&preset,"Native linked controls");
   if(!category||!preset){
     if(props)obs_properties_destroy(props);
     obs_data_release(settings);obs_source_release(source);continue;
   }
   bool hasShabon=false;
   for(size_t i=0;i<obs_property_list_item_count(category);i++)
     if(string(obs_property_list_item_name(category,i))=="Shabon FX")hasShabon=true;
   good &=check(hasShabon==(count.shabon!=0),"Shabon collection presence matches assets");
   if(string(kind)=="hypershader_source")
      good &=countPicker(props,settings,"source",count.source);
   else if(string(kind)=="hypershader_filter")
      good &=countPicker(props,settings,"filter",count.filter);
   else good &=countPicker(props,settings,"transition",count.transition);
   if(string(kind)=="hypershader_filter"){
     if(legacyImports){
       obs_data_set_string(settings,"shader_category","collection:shabon");
       good &=check(obs_property_modified(category,settings),"Shabon category callback");
       good &=countPicker(props,settings,"collection:shabon",count.shabon);
       long long auroraId=0;
       for(size_t i=1;i+1<obs_property_list_item_count(preset);i++)
         if(string(obs_property_list_item_name(preset,i))=="Aurora Waves")
           auroraId=obs_property_list_item_int(preset,i);
       good &=check(auroraId < -103,"Stable Shabon preset ID");
       obs_data_set_int(settings,"preset",auroraId);
       good &=check(obs_property_modified(preset,settings),"Selecting Aurora Waves");
       const string path=obs_data_get_string(settings,"shader_file");
       good &=check(path.find("source.shabon_aurora_waves.effect")!=string::npos,
                   "Correct path after filtered choice");
       obs_data_set_string(settings,"shader_category","collection:rikiya");
       good &=check(obs_property_modified(category,settings),"Rikiya category callback");
       good &=check(path==obs_data_get_string(settings,"shader_file"),
                   "Browsing must not silently replace selected effect");
       bool pinned=false;
       for(size_t i=1;i+1<obs_property_list_item_count(preset);i++)
         if(obs_property_list_item_int(preset,i)==auroraId)pinned=true;
       good &=check(pinned,"Current effect remains in list");
       good &=check(obs_property_list_item_count(preset)==count.rikiya+3,
                   "Rikiya effects + current + choose + custom");
       obs_data_set_string(settings,"shader_category","collection:shabon");
       good &=check(obs_property_modified(category,settings),"Return to Shabon");
       good &=countPicker(props,settings,"collection:shabon",count.shabon);
       obs_source_update(source,settings);
       auto*reopened=obs_source_properties(source);
       auto*back=reopened?obs_properties_get(reopened,"preset"):nullptr;
       good &=check(back && obs_property_list_item_count(back)==26,
                   "Selected collection on scene reopen");
       if(reopened)obs_properties_destroy(reopened);
     }
     obs_data_set_string(settings,"shader_category","all");
     good &=check(obs_property_modified(category,settings),"All category callback");
     good &=countPicker(props,settings,"all",count.all);
     good &=tesseraPicker(props,settings);

   }
   if(props)obs_properties_destroy(props);
   obs_data_release(settings);
   obs_source_release(source);
 }
 obs_shutdown();
 cout<<"CATEGORY_NATIVE_INTEGRATION PASS="<<good<<"\n";
 return good?0:1;
}
