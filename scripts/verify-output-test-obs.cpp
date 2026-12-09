// Actual libobs properties and callbacks. Only selects the caller's test sink.
#include <obs.h>
#include <chrono>
#include <thread>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>
using namespace std::chrono_literals;
static std::mutex mu;
static std::vector<std::pair<obs_task_t,void*>> tasks;
static void queue(obs_task_t fn,void* arg,bool wait){
    if(wait)std::abort();
    std::lock_guard<std::mutex> g(mu);tasks.emplace_back(fn,arg);
}
static void drain(){
    std::vector<std::pair<obs_task_t,void*>> t;
    {std::lock_guard<std::mutex> g(mu);t.swap(tasks);}
    for(auto& x:t)x.first(x.second);
}
int main(int argc,char** argv){
    if(argc!=4||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_set_ui_task_handler(queue);
    obs_video_info video{};
    video.graphics_module="libobs-opengl";video.fps_num=30;video.fps_den=1;
    video.base_width=64;video.base_height=64;video.output_width=64;video.output_height=64;
    video.output_format=VIDEO_FORMAT_RGBA;video.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&video)!=OBS_VIDEO_SUCCESS)return 3;
    obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 3;
    obs_module_t* module=nullptr;
    if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 4;
    auto* source=obs_source_create("hypershader_source","Output test",nullptr,nullptr);
    if(!source)return 5;
    auto* props=obs_source_properties(source);
    auto* group=obs_properties_get(props,"output_test_group");
    if(!group){fprintf(stderr,"OUTPUT_TEST_MISSING_UI\n");return 6;}
    auto* p=obs_property_group_content(group);
    auto* device=obs_properties_get(p,"output_test_device");
    auto* refresh=obs_properties_get(p,"output_test_refresh");
    auto* play=obs_properties_get(p,"output_test_play");
    auto* stop=obs_properties_get(p,"output_test_stop");
    if(!device||!refresh||!play||!stop)return 7;
    auto select=[&](const char* id){
        auto* cfg=obs_source_get_settings(source);
        obs_data_set_string(cfg,"output_test_device",id);obs_source_update(source,cfg);obs_data_release(cfg);
    };
    auto wait=[&](int ms){for(int i=0;i<ms/20;++i){drain();std::this_thread::sleep_for(20ms);}};
    select("");obs_property_button_clicked(play,source);wait(100);
    select("hs-output-test-missing-device");
    obs_property_button_clicked(refresh,source);
    bool unavailable=false;
    for(size_t i=0;i<obs_property_list_item_count(device);++i)
        if(std::string(obs_property_list_item_string(device,i))=="hs-output-test-missing-device")
            unavailable=obs_property_list_item_disabled(device,i);
    if(!unavailable)return 9;
    obs_property_button_clicked(play,source);wait(500);

    obs_property_button_clicked(refresh,source);
    bool found=false;for(size_t i=0;i<obs_property_list_item_count(device);++i)if(std::string(obs_property_list_item_string(device,i))==argv[3])found=true;
    if(!found)return 8;
    select(argv[3]);obs_property_button_clicked(play,source);wait(1450);
    obs_property_button_clicked(play,source);wait(320);
    obs_property_button_clicked(stop,source);wait(100);
    obs_property_button_clicked(play,source);wait(1450);
    // Destroy immediately after starting: cancellation before worker startup.
    obs_property_button_clicked(play,source);
    obs_properties_destroy(props);
    obs_source_remove(source);obs_source_release(source);drain();obs_wait_for_destroy_queue();drain();
    obs_shutdown();
    puts("OUTPUT_TEST_PROPERTIES_PASS");
    return 0;
}
