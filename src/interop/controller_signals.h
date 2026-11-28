#ifndef HS_CONTROLLER_SIGNALS_H
#define HS_CONTROLLER_SIGNALS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HS_DRIVER_MIDI_CC 9
#define HS_DRIVER_MIDI_NOTE 10
#define HS_DRIVER_OSC 11
bool hs_controller_publish(int driver,unsigned channel,unsigned number,float value,uint64_t now_ms);
bool hs_controller_read(int driver,unsigned channel,unsigned number,int age_ms,uint64_t now_ms,float *out);
void hs_controller_clear(int driver);
bool hs_osc_decode(const unsigned char *data,size_t size,unsigned *slot,float *value);
#ifdef __cplusplus
}
#endif
#endif
