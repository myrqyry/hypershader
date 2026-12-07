#include <obs-module.h>
#include <cstdint>
OBS_DECLARE_MODULE()
static int32_t rgb=-1;
bool obs_module_load(void){return true;}
MODULE_EXPORT int32_t aftermarket_program_color_v1(void){return rgb;}
MODULE_EXPORT void fixture_program_color(int32_t value){rgb=value;}
