#include <QApplication>
#include <obs-module.h>
#include <obs-nix-platform.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <util/platform.h>
#include <X11/Xlib.h>
#include <array>
#include <thread>
#include <chrono>
#include <iostream>
#include <cmath>
#include <mutex>
#include <vector>
#include "http_fixture.hpp"
#include "interop/artwork_palette_v1.h"
using namespace std::chrono_literals;
static std::mutex guard;
static std::vector<std::pair<obs_task_t,void*>> tasks;
static void queue(obs_task_t task,void*arg,bool wait){if(wait)std::abort();std::lock_guard lock(guard);tasks.emplace_back(task,arg);}
static void drain(){std::vector<std::pair<obs_task_t,void*>> q;{std::lock_guard lock(guard);q.swap(tasks);}for(auto&t:q)t.first(t.second);QApplication::processEvents();}
static std::array<int,4> pixel(obs_source_t*s){
 std::array<int,4> value{};obs_enter_graphics();auto*t=gs_texrender_create(GS_RGBA,GS_ZS_NONE);auto*stage=gs_stagesurface_create(128,128,GS_RGBA);
 if(gs_texrender_begin(t,128,128)){vec4 clear{};gs_clear(GS_CLEAR_COLOR,&clear,0,0);gs_projection_push();gs_matrix_push();gs_matrix_identity();gs_ortho(0,128,0,128,-100,100);obs_source_video_render(s);gs_matrix_pop();gs_projection_pop();gs_texrender_end(t);
 gs_stage_texture(stage,gs_texrender_get_texture(t));uint8_t*p=nullptr;uint32_t pitch=0;if(gs_stagesurface_map(stage,&p,&pitch)){for(int i=0;i<4;i++)value[i]=p[64*pitch+64*4+i];gs_stagesurface_unmap(stage);}}
 gs_stagesurface_destroy(stage);gs_texrender_destroy(t);obs_leave_graphics();return value;
}
int main(int argc,char**argv){
 if(argc!=5)return 2;XInitThreads();QApplication app(argc,argv);obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
 if(!obs_startup("en-US",nullptr,nullptr))return 3;obs_set_ui_task_handler(queue);
 obs_audio_info a{};a.samples_per_sec=48000;a.speakers=SPEAKERS_STEREO;if(!obs_reset_audio(&a))return 4;
 obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;v.base_width=v.output_width=128;v.base_height=v.output_height=128;v.output_format=VIDEO_FORMAT_RGBA;v.scale_type=OBS_SCALE_DISABLE;
 if(obs_reset_video(&v)!=OBS_VIDEO_SUCCESS)return 5;
 obs_module_t *pmod=nullptr,*hmod=nullptr;if(obs_open_module(&pmod,argv[3],argv[4])!=MODULE_SUCCESS||!obs_init_module(pmod))return 6;
 if(obs_open_module(&hmod,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(hmod))return 7;
 jkps_test::HttpFixture http(jkps_test::example,jkps_test::artwork_png());
 auto*d=obs_data_create();obs_data_set_int(d,"tosu_port",http.port);obs_data_set_bool(d,"tosu",true);obs_data_set_string(d,"beatmap_artwork_mode","image");
 auto*provider=obs_source_create("jkps.key-overlay","Artwork provider",d,nullptr);obs_data_release(d);if(!provider)return 8;obs_source_inc_showing(provider);
 d=obs_data_create();obs_data_set_string(d,"shader_file","shaders/tests/artwork_palette_probe.effect");obs_data_set_int(d,"source_width",128);obs_data_set_int(d,"source_height",128);
 auto*shader=obs_source_create("hypershader_source","Artwork shader",d,nullptr);obs_data_release(d);if(!shader)return 9;obs_source_inc_showing(shader);
 bool ok=true;auto check=[&](const char*n,bool b){std::cout<<"PALETTE_CHECK "<<n<<"="<<b<<std::endl;ok&=b;};
 auto until=[&](auto f){for(int i=0;i<150;++i){drain();if(f())return true;std::this_thread::sleep_for(20ms);}return false;};
 auto fallback=[&]{auto p=pixel(shader);return p[0]<5&&p[1]>120&&p[2]<5;};
 auto reader=reinterpret_cast<synapse_artwork_palette_reader_v1>(os_dlsym(obs_get_module_lib(pmod),"jkps_artwork_palette_v1"));
 const std::string uuid=obs_source_get_uuid(provider);
 auto live=[&]{synapse_artwork_palette_v1 palette{};if(!reader||!reader(uuid.c_str(),&palette,sizeof(palette)))return false;
  auto p=pixel(shader);auto c=palette.colors[SYNAPSE_ARTWORK_ACCENT];
  return std::abs(p[0]-int(c&255))<=2&&std::abs(p[1]-int((c>>8)&255))<=2&&std::abs(p[2]-int((c>>16)&255))<=2;};
 check("unbound_fallback",until(fallback));
 auto*props=obs_source_properties(shader);auto*choice=obs_properties_get(props,"artwork_palette_source");bool listed=false;
 if(choice)for(size_t i=0;i<obs_property_list_item_count(choice);++i)listed|=std::string(obs_property_list_item_string(choice,i))==obs_source_get_uuid(provider);
 check("native_uuid_picker",listed);obs_properties_destroy(props);
 d=obs_source_get_settings(shader);obs_data_set_string(d,"artwork_palette_source",obs_source_get_uuid(provider));obs_source_update(shader,d);obs_data_release(d);
 check("provider_pixels",until(live));auto rgb=pixel(shader);std::cout<<"PALETTE_PIXELS "<<rgb[0]<<","<<rgb[1]<<","<<rgb[2]<<std::endl;
 check("single_artwork_fetch",http.art_requests==1);
 obs_source_set_name(provider,"Renamed artwork provider");check("rename",until(live));
 d=obs_source_get_settings(provider);obs_data_set_string(d,"beatmap_artwork_mode","off");obs_source_update(provider,d);obs_data_release(d);
 check("disabled_fallback",until(fallback));
 d=obs_source_get_settings(provider);obs_data_set_string(d,"beatmap_artwork_mode","image");obs_source_update(provider,d);obs_data_release(d);check("recover",until(live));
 obs_source_dec_showing(provider);check("hidden_fallback",until(fallback));
 obs_source_inc_showing(provider);check("visible_recover",until(live));
 auto* presetSettings=obs_data_create();
 obs_data_set_string(presetSettings,"shader_file","shaders/root/source.artwork_atmosphere.effect");
 obs_data_set_int(presetSettings,"source_width",128);obs_data_set_int(presetSettings,"source_height",128);obs_data_set_double(presetSettings,"param_drift",0);
 auto*atmosphere=obs_source_create("hypershader_source","Artwork Atmosphere",presetSettings,nullptr);obs_data_release(presetSettings);
 check("preset_created",atmosphere!=nullptr);
 if(atmosphere){
  obs_source_inc_showing(atmosphere);
  check("preset_compiled",until([&]{auto p=pixel(atmosphere);return p[3]>250&&p[2]>70;}));
  auto base=pixel(atmosphere);
  auto*settings=obs_source_get_settings(atmosphere);obs_data_set_string(settings,"artwork_palette_source",uuid.c_str());obs_source_update(atmosphere,settings);obs_data_release(settings);
  check("preset_uses_palette",until([&]{auto p=pixel(atmosphere);return p[3]>250&&p[0]>base[0]+15;}));
  obs_source_dec_showing(atmosphere);obs_source_remove(atmosphere);obs_source_release(atmosphere);
 }
 obs_source_remove(provider);obs_source_dec_showing(provider);obs_source_release(provider);check("removed_fallback",until(fallback));
 obs_source_dec_showing(shader);obs_source_remove(shader);obs_source_release(shader);drain();obs_wait_for_destroy_queue();drain();obs_shutdown();return ok?0:1;
}
