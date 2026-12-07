#pragma once
#include "artwork_palette_v1.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct hs_artwork_driver hs_artwork_driver;
hs_artwork_driver *hs_artwork_driver_create(void);
void hs_artwork_driver_destroy(hs_artwork_driver *);
void hs_artwork_driver_configure(hs_artwork_driver *,const char *uuid);
bool hs_artwork_driver_snapshot(hs_artwork_driver *,synapse_artwork_palette_v1 *);
#ifdef __cplusplus
}
#endif
