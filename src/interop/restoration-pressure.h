#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct hs_restoration_pressure hs_restoration_pressure;
struct obs_source;
bool hs_restoration_seek_render(hs_restoration_pressure *driver,struct obs_source *parent);
// Control lane only. Reports cached parent hint, not actual effect enable state.
void hs_restoration_seek_status(hs_restoration_pressure *driver,bool *available,bool *active);
hs_restoration_pressure *hs_restoration_pressure_create(void);
void hs_restoration_pressure_destroy(hs_restoration_pressure *driver);
// Only the selected adaptive restoration effect requests this worker;
// manual quality tiers ignore its receipt.
void hs_restoration_pressure_start(hs_restoration_pressure *driver);
bool hs_restoration_pressure_render(hs_restoration_pressure *driver);
// Render lane: one atomic receipt, no OBS calls, waiting or allocations.
bool hs_restoration_pressure_available(const hs_restoration_pressure *driver);
bool hs_restoration_pressure_limited(const hs_restoration_pressure *driver);
#ifdef __cplusplus
}
#endif
