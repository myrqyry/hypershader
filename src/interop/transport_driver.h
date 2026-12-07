#pragma once
#include "musical-transport-v1.h"
#include "music-intent-v1.h"
#include "audio/music_timing.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct hs_transport_driver hs_transport_driver;
hs_transport_driver *hs_transport_driver_create(void);
void hs_transport_driver_destroy(hs_transport_driver *);
void hs_transport_driver_configure(hs_transport_driver *, bool enabled);
void hs_transport_driver_configure_modes(hs_transport_driver *, bool follow_clock, bool intent_routes);
/* Snapshot semantic lanes even when the separate clock override is off. */
bool hs_transport_driver_sample(hs_transport_driver *, float music[HS_MUSIC_FIELDS], float *beat_pulse, float intent[SYNAPSE_MUSIC_INTENT_FIELDS], bool *intent_present);
/* Nonblocking cached override. Unavailable: leave the local audio values intact. */
bool hs_transport_driver_apply(hs_transport_driver *, float music[HS_MUSIC_FIELDS]);
bool hs_transport_driver_apply_with_intent(hs_transport_driver *, float music[HS_MUSIC_FIELDS], float *beat_pulse);
#ifdef HS_TRANSPORT_DRIVER_TEST
hs_transport_driver *hs_transport_driver_create_for_test(mqr_musical_transport_v1_fn);
#endif
#ifdef __cplusplus
}
#endif
