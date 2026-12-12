#include <obs.h>
#include <obs-module.h>
#include <cstdio>
int main(int argc,char **argv)
{
    if(argc!=3||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_module_t *module=nullptr;
    if(obs_open_module(&module,argv[1],argv[2])!=MODULE_SUCCESS||!obs_init_module(module))return 2;
    auto *props=obs_get_source_properties("hypershader_filter");
    auto *group=props?obs_properties_get(props,"global_overrides_group"):nullptr;
    auto *button=group?obs_properties_get(obs_property_group_content(group),"reset_time"):nullptr;
    if(!button)return 2;
    const bool refresh=obs_property_button_clicked(button,nullptr);
    obs_properties_destroy(props);
    obs_shutdown();
    if(refresh)return 1;
    puts("RESET_TIME_NULL_INSTANCE_PASS");
    return 0;
}
